// Phase 5 CPU diagnostic map fixture for both Open World terrain generators.
// Builds the selected Classic fBM / Fibonacci Curves surface, constructs the
// shared EnvironmentalField (with optional geological formation), bakes the
// terrain-derived HydrologyField and writes the 13 hydrology debug maps as PPM
// images plus a JSON summary (durations, counts, memory, lake/river extents).
//
// Build/run: scripts/generate_hydrology_maps.sh [classic|fibonacci]
//            [hydrology resolution] [image size]

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"

namespace {

float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

std::uint32_t mixHash(std::uint32_t value) {
    value ^= value >> 16u;
    value *= 0x7feb352du;
    value ^= value >> 15u;
    value *= 0x846ca68bu;
    value ^= value >> 16u;
    return value;
}

std::array<std::uint8_t, 3> heat(float value) {
    const float t = clamp01(value);
    const auto r = static_cast<std::uint8_t>(
        clamp01(1.6f * t - 0.25f) * 255.0f);
    const auto g = static_cast<std::uint8_t>(
        clamp01(1.4f * (1.0f - std::fabs(2.0f * t - 1.0f))) * 255.0f);
    const auto b = static_cast<std::uint8_t>(
        clamp01(1.4f * (1.0f - t) - 0.25f) * 255.0f);
    return {r, g, b};
}

void writePpm(const std::string& path, int width, int height,
              const std::vector<std::uint8_t>& rgb) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << width << " " << height << "\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()),
              static_cast<std::streamsize>(rgb.size()));
}

void drawLine(std::vector<std::uint8_t>& rgb, int size, const glm::vec3& mn,
              const glm::vec3& mx, const glm::vec2& a, const glm::vec2& b,
              const std::array<std::uint8_t, 3>& color, int thickness = 1) {
    auto toPixel = [&](const glm::vec2& p) {
        const float tx = (p.x - mn.x) / std::max(mx.x - mn.x, 1.0e-3f);
        const float tz = (p.y - mn.z) / std::max(mx.z - mn.z, 1.0e-3f);
        return glm::ivec2(
            std::clamp(static_cast<int>(tx * static_cast<float>(size)), 0,
                       size - 1),
            std::clamp(static_cast<int>(tz * static_cast<float>(size)), 0,
                       size - 1));
    };
    const glm::ivec2 p0 = toPixel(a);
    const glm::ivec2 p1 = toPixel(b);
    const int dx = p1.x - p0.x;
    const int dy = p1.y - p0.y;
    const int steps = std::max(std::abs(dx), std::abs(dy));
    for (int step = 0; step <= steps; ++step) {
        const float t = steps > 0
                            ? static_cast<float>(step) /
                                  static_cast<float>(steps)
                            : 0.0f;
        const int cx = static_cast<int>(std::lround(
            static_cast<float>(p0.x) + static_cast<float>(dx) * t));
        const int cy = static_cast<int>(std::lround(
            static_cast<float>(p0.y) + static_cast<float>(dy) * t));
        for (int oy = -thickness + 1; oy < thickness; ++oy) {
            for (int ox = -thickness + 1; ox < thickness; ++ox) {
                const int x = cx + ox;
                const int y = cy + oy;
                if (x < 0 || y < 0 || x >= size || y >= size) continue;
                const std::size_t index =
                    (static_cast<std::size_t>(y) *
                         static_cast<std::size_t>(size) +
                     static_cast<std::size_t>(x)) *
                    3u;
                rgb[index + 0u] = color[0];
                rgb[index + 1u] = color[1];
                rgb[index + 2u] = color[2];
            }
        }
    }
}

std::array<std::uint8_t, 3> packRgb(std::uint8_t r, std::uint8_t g,
                                    std::uint8_t b) {
    return {r, g, b};
}

} // namespace

int main(int argc, char** argv) {
    std::string algorithm = "classic";
    std::string outputDirectory;
    float resolution = 64.0f;
    int size = 384;
    bool formation = true;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--algorithm" && i + 1 < argc) {
            algorithm = argv[++i];
        } else if (arg == "--output" && i + 1 < argc) {
            outputDirectory = argv[++i];
        } else if (arg == "--resolution" && i + 1 < argc) {
            resolution = std::stof(argv[++i]);
        } else if (arg == "--size" && i + 1 < argc) {
            size = std::atoi(argv[++i]);
        } else if (arg == "--no-formation") {
            formation = false;
        }
    }
    if (outputDirectory.empty()) {
        std::cerr << "usage: hydrology_debug_maps --output DIR "
                     "[--algorithm classic|fibonacci] [--resolution M] "
                     "[--size N] [--no-formation]\n";
        return 2;
    }
    size = std::clamp(size, 64, 1024);
    std::filesystem::create_directories(outputDirectory);

    const bool fibonacci =
        algorithm == "fibonacci" || algorithm == "fibonacci-curves";
    const OpenWorldTerrainSettings defaults;
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    const float waterLevel =
        fibonacci ? defaults.fibonacci.waterLevel
                  : defaults.classicFbm.waterLevel;

    const auto baseStart = std::chrono::steady_clock::now();
    std::shared_ptr<HeightFunction> baseHeight;
    if (fibonacci) {
        baseHeight = std::make_shared<FibonacciTerrainSurface>(
            OpenWorldTerrainConfig::fibonacciParameters(), mapBox,
            OpenWorldTerrainConfig::kTileSize);
    } else {
        baseHeight = std::make_shared<OpenWorldSurface>(
            OpenWorldTerrainConfig::terrainParameters(), mapBox,
            OpenWorldTerrainConfig::kTileSize);
    }
    const double baseMs = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - baseStart)
                              .count();
    std::shared_ptr<const HeightFunction> baseConst = baseHeight;

    EnvironmentFieldConfig fieldConfig;
    fieldConfig.enabled = true;
    fieldConfig.seed = 0x5F1B0A21u;
    fieldConfig.sampleStepMeters = OpenWorldTerrainConfig::kTileSize;
    fieldConfig.cacheCapacity = 8192u;
    fieldConfig.formation.enabled = formation;
    if (formation) fieldConfig.formation.refinementLevel = 1;
    fieldConfig.sanitize();
    const auto envStart = std::chrono::steady_clock::now();
    auto envField = std::make_shared<EnvironmentalField>(
        baseConst, mapBox, fieldConfig, waterLevel);
    const double envMs = std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() - envStart)
                             .count();
    if (!envField->valid()) {
        std::cerr << "environmental field unavailable\n";
        return 1;
    }

    HydrologyConfig hydroConfig;
    hydroConfig.enabled = true;
    hydroConfig.seed = 0x48594452u;
    hydroConfig.resolutionMeters = resolution;
    hydroConfig.flowAlgorithm = HydrologyFlowAlgorithm::D8;
    hydroConfig.depressionMode = HydrologyDepressionMode::PreserveBasins;
    hydroConfig.minChannelContributingAreaMeters2 = 300000.0f;
    hydroConfig.headwaterThreshold = 0.35f;
    hydroConfig.riverWidthScale = 1.0f;
    hydroConfig.riverWidthGrowth = 0.5f;
    hydroConfig.lakeSensitivity = 0.5f;
    hydroConfig.wetlandSensitivity = 0.5f;
    hydroConfig.moistureInfluenceDistance = 200.0f;
    hydroConfig.geologicalInfluenceStrength = 0.6f;
    hydroConfig.erosionInfluenceStrength = 0.5f;
    hydroConfig.sanitize();
    const auto hydroStart = std::chrono::steady_clock::now();
    HydrologyField hydro(baseConst, envField.get(), mapBox, waterLevel,
                         hydroConfig);
    const double hydroMs = std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now() - hydroStart)
                               .count();
    if (!hydro.valid()) {
        std::cerr << "hydrology field unavailable\n";
        return 1;
    }
    envField->attachHydrologyField(
        std::make_shared<HydrologyField>(baseConst, envField.get(), mapBox,
                                         waterLevel, hydroConfig));

    const glm::vec3 mn = mapBox.getMin();
    const glm::vec3 mx = mapBox.getMax();
    const float width = mx.x - mn.x;
    const float depth = mx.z - mn.z;
    const float cellStep = hydro.cellStepMeters();
    const float maxWidth =
        std::max(hydroConfig.maxRiverWidthMeters, 1.0f);
    const float mapHeight = std::max(mx.y - mn.y, 1.0f);
    const std::array<std::array<std::uint8_t, 3>, 9> flowColors = {{
        {236, 196, 96}, {220, 156, 76}, {200, 110, 72}, {176, 96, 132},
        {106, 126, 210}, {80, 170, 190}, {86, 196, 132}, {160, 210, 96},
        {32, 36, 48},
    }};

    const std::array<const char*, 13> names = {
        "elevation",
        "flow_direction",
        "flow_accumulation",
        "drainage_basins",
        "watershed_boundaries",
        "channel_initiation",
        "river_lake_network",
        "river_width",
        "lake_depressions",
        "wetland_suitability",
        "moisture_influence",
        "flood_susceptibility",
        "geological_drainage_influence",
    };
    std::array<std::vector<std::uint8_t>, 13> images;
    for (std::vector<std::uint8_t>& image : images) {
        image.assign(static_cast<std::size_t>(size) *
                         static_cast<std::size_t>(size) * 3u,
                     0u);
    }
    std::array<std::uint64_t, 13> nonzeroPixels{};
    std::uint64_t channelPixels = 0;
    std::uint64_t lakePixels = 0;
    std::uint64_t boundaryPixels = 0;
    double elevationSum = 0.0;
    double maxAccumSample = 0.0;
    double maxWidthSample = 0.0;

    const auto pixelStart = std::chrono::steady_clock::now();
    for (int row = 0; row < size; ++row) {
        const float z = mn.z +
                        (static_cast<float>(row) + 0.5f) * depth /
                            static_cast<float>(size);
        for (int col = 0; col < size; ++col) {
            const float x = mn.x +
                            (static_cast<float>(col) + 0.5f) * width /
                                static_cast<float>(size);
            const std::size_t pixel =
                static_cast<std::size_t>(row) *
                    static_cast<std::size_t>(size) +
                static_cast<std::size_t>(col);
            const std::size_t base = pixel * 3u;
            HydrologySample s;
            const bool ok = hydro.sample(x, z, s) && s.valid;
            std::array<std::array<std::uint8_t, 3>, 13> colors;
            for (auto& c : colors) c = {18, 20, 24};
            if (ok) {
                elevationSum += s.elevationMeters;
                maxAccumSample =
                    std::max(maxAccumSample,
                             static_cast<double>(s.flowAccumulation));
                maxWidthSample =
                    std::max(maxWidthSample,
                             static_cast<double>(s.riverWidthMeters));
                colors[0] = heat(std::clamp(
                    (s.elevationMeters - mn.y) / mapHeight, 0.0f, 1.0f));
                colors[1] = flowColors[std::clamp(
                    static_cast<int>(s.flowDirection), 0, 8)];
                colors[2] = heat(s.relativeFlowStrength);
                const std::uint32_t hash = mixHash(
                    s.drainageBasinId ^ (s.watershedId * 2654435761u));
                colors[3] =
                    s.watershedId == 0u
                        ? packRgb(18, 20, 24)
                        : packRgb(
                              static_cast<std::uint8_t>(48u + (hash & 0xbfu)),
                              static_cast<std::uint8_t>(
                                  48u + ((hash >> 8u) & 0xbfu)),
                              static_cast<std::uint8_t>(
                                  48u + ((hash >> 16u) & 0xbfu)));
                HydrologySample east, south;
                hydro.sample(x + cellStep, z, east);
                hydro.sample(x, z + cellStep, south);
                const bool boundary =
                    (east.valid && east.watershedId != s.watershedId) ||
                    (south.valid && south.watershedId != s.watershedId);
                colors[4] = boundary ? packRgb(250, 226, 120)
                                     : packRgb(28, 32, 38);
                if (boundary) ++boundaryPixels;
                colors[5] = heat(s.channelInitiationPotential);
                if (s.lake) {
                    colors[6] = packRgb(44, 132, 214);
                    ++lakePixels;
                } else if (s.channelMember) {
                    colors[6] = packRgb(96, 220, 244);
                    ++channelPixels;
                } else {
                    colors[6] = heat(std::clamp(
                        (s.elevationMeters - mn.y) / mapHeight * 0.35f, 0.0f,
                        1.0f));
                }
                colors[7] =
                    s.channelMember
                        ? heat(std::clamp(s.riverWidthMeters / maxWidth, 0.0f,
                                          1.0f))
                        : packRgb(22, 26, 30);
                if (s.lake)
                    colors[8] = packRgb(40, 118, 204);
                else if (s.closedBasin)
                    colors[8] = packRgb(118, 64, 148);
                else
                    colors[8] = packRgb(28, 34, 38);
                colors[9] = heat(s.wetlandSuitability);
                colors[10] = heat(s.hydrologyMoisture);
                colors[11] = heat(s.floodSusceptibility);
                colors[12] = heat(s.runoffPotential);
            }
            for (std::size_t m = 0; m < 13; ++m) {
                if (colors[m][0] != 18 || colors[m][1] != 20 ||
                    colors[m][2] != 24) {
                    ++nonzeroPixels[m];
                }
                images[m][base + 0u] = colors[m][0];
                images[m][base + 1u] = colors[m][1];
                images[m][base + 2u] = colors[m][2];
            }
        }
    }

    // Explicit river centerlines and lake shorelines over the sampled maps.
    for (const HydrologyRiverSegment& segment : hydro.rivers()) {
        if (segment.points.size() < 2u) continue;
        for (std::size_t k = 1; k < segment.points.size(); ++k) {
            drawLine(images[6], size, mn, mx,
                     segment.points[k - 1].position,
                     segment.points[k].position, {124, 232, 255}, 2);
            const auto widthColor = heat(std::clamp(
                segment.points[k].width / maxWidth, 0.0f, 1.0f));
            drawLine(images[7], size, mn, mx,
                     segment.points[k - 1].position,
                     segment.points[k].position, widthColor, 2);
        }
    }
    for (const HydrologyLake& lake : hydro.lakes()) {
        if (lake.shoreline.size() < 2u) continue;
        for (std::size_t k = 0; k < lake.shoreline.size(); ++k) {
            drawLine(images[8], size, mn, mx, lake.shoreline[k],
                     lake.shoreline[(k + 1u) % lake.shoreline.size()],
                     {186, 232, 255}, 2);
        }
    }
    const double pixelMs = std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now() - pixelStart)
                               .count();

    for (std::size_t m = 0; m < 13; ++m) {
        writePpm(outputDirectory + "/" + names[m] + ".ppm", size, size,
                 images[m]);
    }

    std::size_t maxShoreline = 0u;
    double maxLakeArea = 0.0;
    double maxLakeDepth = 0.0;
    std::uint64_t shorelinePoints = 0u;
    for (const HydrologyLake& lake : hydro.lakes()) {
        maxShoreline = std::max(maxShoreline, lake.shoreline.size());
        maxLakeArea = std::max(maxLakeArea,
                               static_cast<double>(lake.areaSquareMeters));
        maxLakeDepth = std::max(maxLakeDepth,
                                static_cast<double>(lake.maxDepthMeters));
        shorelinePoints += lake.shoreline.size();
    }
    std::ostringstream json;
    json << std::fixed << std::setprecision(4);
    json << "{\n"
         << "  \"algorithm\": \"" << (fibonacci ? "fibonacci" : "classic")
         << "\",\n"
         << "  \"resolution_m\": " << resolution << ",\n"
         << "  \"map_size_px\": " << size << ",\n"
         << "  \"formation_enabled\": " << (formation ? "true" : "false")
         << ",\n"
         << "  \"cells\": " << hydro.cellCount() << ",\n"
         << "  \"grid\": [" << hydro.gridWidth() << ", "
         << hydro.gridHeight() << "],\n"
         << "  \"channel_cells\": " << hydro.channelCellCount() << ",\n"
         << "  \"river_segments\": " << hydro.rivers().size() << ",\n"
         << "  \"lakes\": " << hydro.lakes().size() << ",\n"
         << "  \"closed_basin_cells\": " << hydro.closedBasinCellCount()
         << ",\n"
         << "  \"ocean_cells\": " << hydro.oceanCellCount() << ",\n"
         << "  \"memory_bytes\": " << hydro.memoryBytes() << ",\n"
         << "  \"surface_ms\": " << baseMs << ",\n"
         << "  \"environment_field_ms\": " << envMs << ",\n"
         << "  \"hydrology_ms\": " << hydroMs << ",\n"
         << "  \"debug_pixels_ms\": " << pixelMs << ",\n"
         << "  \"mean_elevation_m\": "
         << (elevationSum / static_cast<double>(size) /
             static_cast<double>(size))
         << ",\n"
         << "  \"max_flow_accumulation_m2\": " << maxAccumSample << ",\n"
         << "  \"max_river_width_m\": " << maxWidthSample << ",\n"
         << "  \"max_lake_area_m2\": " << maxLakeArea << ",\n"
         << "  \"max_lake_depth_m\": " << maxLakeDepth << ",\n"
         << "  \"max_lake_shoreline_points\": " << maxShoreline << ",\n"
         << "  \"total_lake_shoreline_points\": " << shorelinePoints << ",\n"
         << "  \"channel_pixels\": " << channelPixels << ",\n"
         << "  \"lake_pixels\": " << lakePixels << ",\n"
         << "  \"watershed_boundary_pixels\": " << boundaryPixels << ",\n"
         << "  \"maps\": [\n";
    for (std::size_t m = 0; m < 13; ++m) {
        json << "    {\"name\": \"" << names[m]
             << "\", \"file\": \"" << names[m] << ".ppm\""
             << ", \"nonzero_pixels\": " << nonzeroPixels[m] << "}"
             << (m + 1 < 13 ? "," : "") << "\n";
    }
    json << "  ]\n}\n";
    std::ofstream out(outputDirectory + "/summary.json");
    out << json.str();
    std::cout << json.str();
    return 0;
}
