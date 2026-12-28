// Phase 3 CPU diagnostic vegetation map fixture for both Open World terrain
// generators. Writes PPM maps for environmental suitability, vegetation
// density, geological influence, moisture influence, profile suitability,
// deterministic final placement distribution/preview, an actual sampler tile,
// and 512 m chunk ownership/boundaries, plus a summary.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"
#include "src/world/vegetation/VegetationSpatialSampler.hpp"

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

void writePpm(const std::string& path, int width, int height,
              const std::vector<std::uint8_t>& rgb) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << width << " " << height << "\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()),
              static_cast<std::streamsize>(rgb.size()));
}

void writePixel(std::vector<std::uint8_t>& rgb, std::size_t index,
                std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    rgb[index * 3u + 0u] = r;
    rgb[index * 3u + 1u] = g;
    rgb[index * 3u + 2u] = b;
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

std::array<std::uint8_t, 3> chunkColor(float x, float z) {
    constexpr float kChunk = 512.0f;
    const int bx = static_cast<int>(std::floor(x / kChunk));
    const int bz = static_cast<int>(std::floor(z / kChunk));
    const std::uint32_t h = mixHash(
        static_cast<std::uint32_t>(bx) * 73856093u ^
        static_cast<std::uint32_t>(bz) * 19349663u ^ 0x51ed270bu);
    return {static_cast<std::uint8_t>(48u + (h & 0x7fu)),
            static_cast<std::uint8_t>(48u + ((h >> 8u) & 0x7fu)),
            static_cast<std::uint8_t>(48u + ((h >> 16u) & 0x7fu))};
}

} // namespace

int main(int argc, char** argv) {
    std::string algorithm = "classic";
    std::string outputDirectory;
    int size = 512;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--algorithm" && i + 1 < argc) algorithm = argv[++i];
        else if (arg == "--output" && i + 1 < argc)
            outputDirectory = argv[++i];
        else if (arg == "--size" && i + 1 < argc)
            size = std::atoi(argv[++i]);
    }
    if (outputDirectory.empty()) {
        std::cerr << "usage: vegetation_density_debug_maps --output DIR "
                     "[--algorithm classic|fibonacci] [--size N]\n";
        return 2;
    }
    if (size < 32 || size > 1024) size = 512;
    std::filesystem::create_directories(outputDirectory);

    const OpenWorldTerrainSettings defaults;
    const bool fibonacci = (algorithm == "fibonacci" ||
                            algorithm == "fibonacci-curves");
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    const float waterLevel = fibonacci
        ? defaults.fibonacci.waterLevel
        : defaults.classicFbm.waterLevel;

    const auto start = std::chrono::steady_clock::now();
    std::shared_ptr<HeightFunction> height;
    if (fibonacci) {
        height = std::make_shared<FibonacciTerrainSurface>(
            defaults.fibonacci, mapBox,
            defaults.fibonacci.columnSamplingResolution);
    } else {
        height = std::make_shared<OpenWorldSurface>(
            defaults.classicFbm, mapBox, OpenWorldTerrainConfig::kTileSize);
    }
    const double terrainMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start).count();

    EnvironmentFieldConfig environmentConfig;
    environmentConfig.enabled = true;
    environmentConfig.seed = 0x5F1B0A21u;
    environmentConfig.sampleStepMeters = OpenWorldTerrainConfig::kTileSize;
    environmentConfig.formation.enabled = true;
    environmentConfig.formation.refinementLevel = 2;
    environmentConfig.cacheCapacity = 8192u;
    environmentConfig.sanitize();
    const auto fieldStart = std::chrono::steady_clock::now();
    const auto environmentField = std::make_shared<EnvironmentalField>(
        height, mapBox, environmentConfig, waterLevel);
    const double environmentMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - fieldStart).count();
    if (!environmentField->valid()) {
        std::cerr << "failed to create environmental field\n";
        return 1;
    }

    VegetationDensityConfig densityConfig;
    densityConfig.enabled = true;
    densityConfig.seed = 0x5EEDBEEFu;
    densityConfig.clustering = 0.55f;
    densityConfig.forestPatchScaleMeters = 256.0f;
    densityConfig.sanitize();
    const auto densityStart = std::chrono::steady_clock::now();
    const auto densityField = std::make_shared<VegetationDensityField>(
        environmentField, densityConfig, defaultVegetationProfiles());
    const double densityMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - densityStart).count();
    if (!densityField->valid()) {
        std::cerr << "failed to create vegetation density field\n";
        return 1;
    }

    const std::size_t grassProfile =
        vegetationProfileIndexById("grass_meadow");
    const std::size_t pineProfile = vegetationProfileIndexById("pine");
    const std::size_t rockProfile = vegetationProfileIndexById("rock_lichen");

    const std::size_t count = static_cast<std::size_t>(size) *
                              static_cast<std::size_t>(size);
    std::vector<std::uint8_t> environmental(count * 3u, 0u);
    std::vector<std::uint8_t> densityRgb(count * 3u, 0u);
    std::vector<std::uint8_t> geological(count * 3u, 0u);
    std::vector<std::uint8_t> moisture(count * 3u, 0u);
    std::vector<std::uint8_t> profileSuitability(count * 3u, 0u);
    std::vector<std::uint8_t> placementPreview(count * 3u, 0u);
    std::vector<std::uint8_t> chunkOwnership(count * 3u, 0u);

    const float minX = mapBox.getMin().x;
    const float maxX = mapBox.getMax().x;
    const float minZ = mapBox.getMin().z;
    const float maxZ = mapBox.getMax().z;

    std::array<float, 8> densitySumByProfile{};
    std::array<std::uint32_t, 8> dominantByProfile{};
    std::size_t failures = 0;
    float maxGrassDensity = 0.0f;
    float maxPineDensity = 0.0f;
    float maxRockDensity = 0.0f;
    const auto mapStart = std::chrono::steady_clock::now();
    for (int row = 0; row < size; ++row) {
        const float z = minZ + (maxZ - minZ) *
            (static_cast<float>(row) + 0.5f) / static_cast<float>(size);
        for (int col = 0; col < size; ++col) {
            const float x = minX + (maxX - minX) *
                (static_cast<float>(col) + 0.5f) /
                static_cast<float>(size);
            const std::size_t index =
                static_cast<std::size_t>(row) * static_cast<std::size_t>(size) +
                static_cast<std::size_t>(col);
            VegetationDensitySample sample;
            if (!densityField->sampleProfile(x, z, grassProfile, sample)) {
                ++failures;
                continue;
            }
            const auto envRgb = heat(sample.environmentalSuitability);
            writePixel(environmental, index, envRgb[0], envRgb[1], envRgb[2]);
            const auto densRgb = heat(sample.density);
            writePixel(densityRgb, index, densRgb[0], densRgb[1], densRgb[2]);
            const auto geoSuit = sample.geologicalSuitability;
            const auto geoRgb = heat(geoSuit);
            writePixel(geological, index, geoRgb[0], geoRgb[1], geoRgb[2]);
            const auto moistRgb = heat(sample.moistureSuitability);
            writePixel(moisture, index, moistRgb[0], moistRgb[1], moistRgb[2]);
            const auto profRgb = heat(
                sample.environmentalSuitability * sample.geologicalSuitability);
            writePixel(profileSuitability, index, profRgb[0], profRgb[1],
                       profRgb[2]);
            const std::uint32_t hash = mixHash(
                static_cast<std::uint32_t>(col) * 73856093u ^
                static_cast<std::uint32_t>(row) * 19349663u ^
                densityConfig.seed ^ static_cast<std::uint32_t>(grassProfile) *
                                          0x9e3779b9u);
            const float threshold =
                static_cast<float>(hash & 0x00ffffffu) / 16777216.0f;
            if (sample.enabled && threshold < clamp01(sample.density)) {
                writePixel(placementPreview, index, 232, 242, 178);
            } else {
                writePixel(placementPreview, index, 24, 32, 28);
            }
            const auto chunkRgb = chunkColor(x, z);
            writePixel(chunkOwnership, index, chunkRgb[0], chunkRgb[1],
                       chunkRgb[2]);
            maxGrassDensity = std::max(maxGrassDensity, sample.density);
            densitySumByProfile[grassProfile] += sample.density;
            ++dominantByProfile[grassProfile];
        }
    }
    const double mapMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - mapStart).count();

    // Coarse scan for tree/rock profile maxima and the densest pine tile for
    // the actual deterministic sampler visualization.
    glm::vec2 bestPineTileCenter(0.0f);
    for (int iz = 0; iz < 64; ++iz) {
        const float z = minZ + (maxZ - minZ) * (iz + 0.5f) / 64.0f;
        for (int ix = 0; ix < 64; ++ix) {
            const float x = minX + (maxX - minX) * (ix + 0.5f) / 64.0f;
            VegetationDensitySample pineSample;
            if (densityField->sampleProfile(x, z, pineProfile, pineSample)) {
                if (pineSample.density > maxPineDensity) {
                    maxPineDensity = pineSample.density;
                    bestPineTileCenter = glm::vec2(x, z);
                }
            }
            VegetationDensitySample rockSample;
            if (densityField->sampleProfile(x, z, rockProfile, rockSample)) {
                maxRockDensity = std::max(maxRockDensity, rockSample.density);
            }
        }
    }

    // Actual deterministic sampler tile (512 m centered on the densest pine
    // coarse cell) showing real world-cell placement + spacing/clearings.
    const glm::vec2 tileMin(
        std::clamp(bestPineTileCenter.x - 256.0f, minX, maxX - 512.0f),
        std::clamp(bestPineTileCenter.y - 256.0f, minZ, maxZ - 512.0f));
    const glm::vec2 tileMax = tileMin + glm::vec2(512.0f, 512.0f);
    const auto tileStart = std::chrono::steady_clock::now();
    const auto placementPoints = VegetationSpatialSampler::generateRegion(
        *densityField, pineProfile, tileMin, tileMax);
    const double tileMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - tileStart).count();
    std::vector<std::uint8_t> placementTile(count * 3u, 0u);
    for (std::size_t i = 0; i < count; ++i) {
        placementTile[i * 3u + 0u] = 20;
        placementTile[i * 3u + 1u] = 24;
        placementTile[i * 3u + 2u] = 28;
    }
    // Tile is drawn in its own 512x512 image mapped to the tile bounds.
    const int tileSize = std::min(size, 512);
    std::vector<std::uint8_t> tileRgb(
        static_cast<std::size_t>(tileSize) * tileSize * 3u, 0u);
    for (std::size_t i = 0; i < tileRgb.size(); i += 3u) {
        tileRgb[i] = 22;
        tileRgb[i + 1] = 28;
        tileRgb[i + 2] = 32;
    }
    for (const VegetationPlacementPoint& point : placementPoints) {
        const int col = static_cast<int>(
            (point.position.x - tileMin.x) / (tileMax.x - tileMin.x) *
            static_cast<float>(tileSize));
        const int row = static_cast<int>(
            (point.position.y - tileMin.y) / (tileMax.y - tileMin.y) *
            static_cast<float>(tileSize));
        if (col < 0 || row < 0 || col >= tileSize || row >= tileSize) continue;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int px = col + dx;
                const int py = row + dy;
                if (px < 0 || py < 0 || px >= tileSize || py >= tileSize)
                    continue;
                const std::size_t idx =
                    (static_cast<std::size_t>(py) * tileSize + px) * 3u;
                tileRgb[idx] = 196;
                tileRgb[idx + 1] = 238;
                tileRgb[idx + 2] = 170;
            }
        }
    }
    // 512 m ownership grid lines on the chunk map.
    for (int i = 0; i < size; ++i) {
        const float x = minX + (maxX - minX) * (i + 0.5f) / size;
        const float z = minZ + (maxZ - minZ) * (i + 0.5f) / size;
        const bool xBoundary = std::fabs(std::fmod(x + 8192.0f, 512.0f)) <
            (maxX - minX) / size;
        const bool zBoundary = std::fabs(std::fmod(z + 8192.0f, 512.0f)) <
            (maxZ - minZ) / size;
        if (xBoundary) {
            for (int r = 0; r < size; ++r) {
                const std::size_t idx =
                    (static_cast<std::size_t>(r) * size + i) * 3u;
                chunkOwnership[idx] = 210;
                chunkOwnership[idx + 1] = 215;
                chunkOwnership[idx + 2] = 220;
            }
        }
        if (zBoundary) {
            for (int c = 0; c < size; ++c) {
                const std::size_t idx =
                    (static_cast<std::size_t>(i) * size + c) * 3u;
                chunkOwnership[idx] = 210;
                chunkOwnership[idx + 1] = 215;
                chunkOwnership[idx + 2] = 220;
            }
        }
    }

    writePpm(outputDirectory + "/environmental_suitability.ppm", size, size,
             environmental);
    writePpm(outputDirectory + "/vegetation_density.ppm", size, size,
             densityRgb);
    writePpm(outputDirectory + "/geological_influence.ppm", size, size,
             geological);
    writePpm(outputDirectory + "/moisture_influence.ppm", size, size, moisture);
    writePpm(outputDirectory + "/profile_suitability.ppm", size, size,
             profileSuitability);
    writePpm(outputDirectory + "/placement_distribution.ppm", size, size,
             placementPreview);
    writePpm(outputDirectory + "/chunk_ownership_boundaries.ppm", size, size,
             chunkOwnership);
    writePpm(outputDirectory + "/placement_tile_pine.ppm", tileSize, tileSize,
             tileRgb);
    (void)placementTile;

    std::ostringstream summary;
    summary << std::fixed << std::setprecision(3)
            << "{\n"
            << "  \"algorithm\": \"" << (fibonacci ? "fibonacci" : "classic")
            << "\",\n"
            << "  \"size\": " << size << ",\n"
            << "  \"terrain_ms\": " << terrainMs << ",\n"
            << "  \"environment_ms\": " << environmentMs << ",\n"
            << "  \"density_field_ms\": " << densityMs << ",\n"
            << "  \"maps_ms\": " << mapMs << ",\n"
            << "  \"tile_sampler_ms\": " << tileMs << ",\n"
            << "  \"tile_points\": " << placementPoints.size() << ",\n"
            << "  \"tile_min_x\": " << tileMin.x << ",\n"
            << "  \"tile_min_z\": " << tileMin.y << ",\n"
            << "  \"tile_max_x\": " << tileMax.x << ",\n"
            << "  \"tile_max_z\": " << tileMax.y << ",\n"
            << "  \"failures\": " << failures << ",\n"
            << "  \"max_grass_density\": " << maxGrassDensity << ",\n"
            << "  \"max_pine_density\": " << maxPineDensity << ",\n"
            << "  \"max_rock_density\": " << maxRockDensity << ",\n"
            << "  \"mean_grass_density\": "
            << (size > 0 ? densitySumByProfile[grassProfile] /
                               static_cast<float>(size * size)
                         : 0.0f)
            << ",\n"
            << "  \"profile_count\": " << densityField->profileCount() << ",\n"
            << "  \"profiles\": [";
    for (std::size_t i = 0; i < densityField->profileCount(); ++i) {
        if (i > 0) summary << ", ";
        summary << "\"" << densityField->profileAt(i)->id << "\"";
    }
    summary << "]\n}\n";
    std::ofstream summaryFile(outputDirectory + "/summary.json");
    if (summaryFile) summaryFile << summary.str();
    std::cout << "[vegetation-density-maps] " << (fibonacci ? "fibonacci" : "classic")
              << ": terrain=" << terrainMs << " ms, environment="
              << environmentMs << " ms, density=" << densityMs
              << " ms, maps=" << mapMs << " ms, tile=" << tileMs
              << " ms, tile_points=" << placementPoints.size()
              << ", failures=" << failures
              << ", profiles=" << densityField->profileCount() << std::endl;
    return failures == 0 ? 0 : 1;
}
