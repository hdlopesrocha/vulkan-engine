// Phase 1 environmental field diagnostic map generator (CPU-only test fixture).
// Writes PPM maps for elevation, slope, curvature, geological class and
// static moisture plus a summary for one Open World terrain generator.
//
// Build/run: scripts/generate_environment_field_maps.sh [classic|fibonacci]

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/environment/SoilClass.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/scenes/components/OpenWorldTerrain.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"

namespace {

float clamp01(float value) {
    return std::clamp(value, 0.0f, 1.0f);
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

std::array<std::uint8_t, 3> geologyColor(GeologicalClass value) {
    switch (value) {
        case GeologicalClass::ExposedRock: return {112, 108, 104};
        case GeologicalClass::Sedimentary: return {191, 148, 96};
        case GeologicalClass::Soil: return {88, 145, 69};
        case GeologicalClass::Sand: return {231, 207, 134};
        case GeologicalClass::Gravel: return {156, 156, 164};
        case GeologicalClass::AlluvialDeposit: return {74, 154, 188};
        case GeologicalClass::Count:
        case GeologicalClass::Unknown:
        default: return {0, 0, 0};
    }
}

} // namespace

int main(int argc, char** argv) {
    std::string algorithm = "classic";
    std::string outputDirectory;
    int size = 512;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--algorithm" && i + 1 < argc) algorithm = argv[++i];
        else if (arg == "--output" && i + 1 < argc) outputDirectory = argv[++i];
        else if (arg == "--size" && i + 1 < argc) size = std::atoi(argv[++i]);
    }
    if (outputDirectory.empty()) {
        std::cerr << "usage: environment_field_debug_maps --output DIR "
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

    std::shared_ptr<HeightFunction> height;
    if (fibonacci) {
        height = std::make_shared<FibonacciTerrainSurface>(
            defaults.fibonacci, mapBox,
            defaults.fibonacci.columnSamplingResolution);
    } else {
        height = std::make_shared<OpenWorldSurface>(
            defaults.classicFbm, mapBox, OpenWorldTerrainConfig::kTileSize);
    }
    EnvironmentFieldConfig config;
    config.enabled = true;
    config.seed = 0x5F1B0A21u;
    config.sampleStepMeters = OpenWorldTerrainConfig::kTileSize;
    config.sanitize();
    auto field = OpenWorldTerrain::createEnvironmentField(
        config, height, mapBox, waterLevel);
    if (!field || !field->valid()) {
        std::cerr << "failed to create environmental field\n";
        return 1;
    }

    const int width = size;
    const int heightPixels = size;
    const std::size_t count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(heightPixels);
    std::vector<std::uint8_t> elevationRgb(count * 3u);
    std::vector<std::uint8_t> slopeRgb(count * 3u);
    std::vector<std::uint8_t> curvatureRgb(count * 3u);
    std::vector<std::uint8_t> geologyRgb(count * 3u);
    std::vector<std::uint8_t> moistureRgb(count * 3u);
    std::vector<std::uint8_t> soilRgb(count * 3u);
    std::vector<EnvironmentFieldSample> samples(count);

    const float minX = mapBox.getMin().x;
    const float maxX = mapBox.getMax().x;
    const float minZ = mapBox.getMin().z;
    const float maxZ = mapBox.getMax().z;
    auto start = std::chrono::steady_clock::now();
    float minElevation = 1.0e30f;
    float maxElevation = -1.0e30f;
    float maxSlope = 0.0f;
    float maxCurvature = 0.0f;
    std::array<std::uint32_t, 7> geologicalCounts{};
    std::array<std::uint32_t, 6> soilCounts{};
    std::size_t failures = 0;
    for (int row = 0; row < heightPixels; ++row) {
        const float z = minZ + (maxZ - minZ) *
            (static_cast<float>(row) + 0.5f) / static_cast<float>(heightPixels);
        for (int col = 0; col < width; ++col) {
            const float x = minX + (maxX - minX) *
                (static_cast<float>(col) + 0.5f) / static_cast<float>(width);
            EnvironmentFieldSample& sample =
                samples[static_cast<std::size_t>(row) *
                            static_cast<std::size_t>(width) +
                        static_cast<std::size_t>(col)];
            if (!field->sample(x, z, sample)) {
                ++failures;
                continue;
            }
            minElevation = std::min(minElevation, sample.elevationMeters);
            maxElevation = std::max(maxElevation, sample.elevationMeters);
            maxSlope = std::max(maxSlope, sample.slope);
            maxCurvature = std::max(maxCurvature,
                                    std::fabs(sample.curvaturePerMeter));
            const auto geoIndex = static_cast<std::size_t>(sample.geologicalClass);
            if (geoIndex < geologicalCounts.size())
                ++geologicalCounts[geoIndex];
            const auto soilIndex = static_cast<std::size_t>(sample.soilClass);
            if (soilIndex < soilCounts.size()) ++soilCounts[soilIndex];
        }
    }
    const auto elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start).count();
    if (!(maxElevation > minElevation)) maxElevation = minElevation + 1.0f;
    if (maxSlope <= 1.0e-6f) maxSlope = 1.0f;
    const float curvatureRange =
        std::max(maxCurvature, config.curvatureReferencePerMeter * 2.0f);

    for (std::size_t i = 0; i < count; ++i) {
        const EnvironmentFieldSample& s = samples[i];
        const float elev = clamp01(
            (s.elevationMeters - minElevation) / (maxElevation - minElevation));
        const auto elevByte = static_cast<std::uint8_t>(elev * 255.0f);
        writePixel(elevationRgb, i, elevByte, elevByte, elevByte);

        const float slopeNorm = clamp01(s.slope / 1.5f);
        const auto slopeByte = static_cast<std::uint8_t>(slopeNorm * 255.0f);
        writePixel(slopeRgb, i, slopeByte, slopeByte, slopeByte);

        const float curvatureNorm =
            std::clamp(s.curvaturePerMeter / curvatureRange, -1.0f, 1.0f);
        const auto ridge = static_cast<std::uint8_t>(
            clamp01(-curvatureNorm) * 230.0f);
        const auto valley = static_cast<std::uint8_t>(
            clamp01(curvatureNorm) * 230.0f);
        writePixel(curvatureRgb, i, ridge, 28u, valley);

        const auto geo = geologyColor(s.geologicalClass);
        writePixel(geologyRgb, i, geo[0], geo[1], geo[2]);

        writePixel(moistureRgb, i,
                   static_cast<std::uint8_t>(20.0f + 35.0f * s.moisture),
                   static_cast<std::uint8_t>(45.0f + 170.0f * s.moisture),
                   static_cast<std::uint8_t>(80.0f + 175.0f * s.moisture));

        std::array<std::uint8_t, 3> soilColor{24, 24, 24};
        switch (s.soilClass) {
            case SoilClass::Bedrock: soilColor = {92, 92, 92}; break;
            case SoilClass::ThinSoil: soilColor = {156, 132, 95}; break;
            case SoilClass::Sandy: soilColor = {226, 204, 137}; break;
            case SoilClass::Gravelly: soilColor = {164, 160, 160}; break;
            case SoilClass::Alluvial: soilColor = {82, 156, 186}; break;
            case SoilClass::Loam: soilColor = {117, 86, 56}; break;
            case SoilClass::Count:
            default: break;
        }
        writePixel(soilRgb, i, soilColor[0], soilColor[1], soilColor[2]);
    }

    writePpm(outputDirectory + "/elevation.ppm", width, heightPixels, elevationRgb);
    writePpm(outputDirectory + "/slope.ppm", width, heightPixels, slopeRgb);
    writePpm(outputDirectory + "/curvature.ppm", width, heightPixels, curvatureRgb);
    writePpm(outputDirectory + "/geological_class.ppm", width, heightPixels, geologyRgb);
    writePpm(outputDirectory + "/soil_class.ppm", width, heightPixels, soilRgb);
    writePpm(outputDirectory + "/moisture.ppm", width, heightPixels, moistureRgb);

    std::ostringstream summary;
    summary << std::fixed << std::setprecision(4);
    summary << "Environmental field diagnostic maps\n";
    summary << "algorithm=" << (fibonacci ? "fibonacci-curves" : "classic-fbm")
            << " generator=" << (fibonacci ? "FibonacciTerrainSurface"
                                            : "OpenWorldSurface")
            << " seed=" << config.seed
            << " sample_step_m=" << config.sampleStepMeters
            << " water_level_m=" << waterLevel
            << " image=" << width << "x" << heightPixels
            << " orientation=row0_zmin_col0_xmin\n";
    summary << "generation_ms=" << elapsedMs << " failures=" << failures << "\n";
    summary << "elevation_range_m=[" << minElevation << "," << maxElevation
            << "] max_slope=" << maxSlope
            << " max_abs_curvature_1pm=" << maxCurvature << "\n";
    summary << "geological_counts:";
    for (std::size_t i = 0; i <= static_cast<std::size_t>(
                                      GeologicalClass::AlluvialDeposit); ++i) {
        summary << " " << geologicalMaterialKey(static_cast<GeologicalClass>(i))
                << "=" << geologicalCounts[i];
    }
    summary << "\nsoil_counts:";
    for (std::size_t i = 0; i <= static_cast<std::size_t>(SoilClass::Loam); ++i) {
        summary << " " << soilMaterialKey(static_cast<SoilClass>(i))
                << "=" << soilCounts[i];
    }
    summary << "\nfield_memory_bytes=" << field->memoryBytes()
            << " sample_bytes=" << sizeof(EnvironmentFieldSample) << "\n";
    summary << "palette: elevation/slope greyscale; curvature red=ridge "
               "blue=valley; geology=";
    for (std::size_t i = 1; i <= static_cast<std::size_t>(
                                   GeologicalClass::AlluvialDeposit); ++i) {
        const auto color = geologyColor(static_cast<GeologicalClass>(i));
        summary << " " << geologicalMaterialKey(static_cast<GeologicalClass>(i))
                << "=rgb(" << static_cast<int>(color[0]) << ","
                << static_cast<int>(color[1]) << ","
                << static_cast<int>(color[2]) << ")";
    }
    summary << "\n";
    std::ofstream summaryFile(outputDirectory + "/summary.txt");
    summaryFile << summary.str();
    std::cout << summary.str();
    return failures == 0 ? 0 : 1;
}
