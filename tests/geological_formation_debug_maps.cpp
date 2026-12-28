// Phase 2 geological terrain formation diagnostic map fixture (CPU-only).
// Builds either the Classic fBM or Fibonacci Curves Open World surface, wraps
// it with the optional geological formation layer, and writes PPM maps plus a
// summary under the requested output directory.
//
// Build/run: scripts/generate_geological_formation_maps.sh [classic|fibonacci] [refinement]

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/GeologicalFormationClass.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/GeologicalTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"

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

void writeHeat(std::vector<std::uint8_t>& rgb, std::size_t index,
               float value) {
    const float t = clamp01(value);
    const auto r = static_cast<std::uint8_t>(
        std::clamp(1.6f * t - 0.25f, 0.0f, 1.0f) * 255.0f);
    const auto g = static_cast<std::uint8_t>(
        std::clamp(1.4f * (1.0f - std::fabs(2.0f * t - 1.0f)), 0.0f, 1.0f) *
        255.0f);
    const auto b = static_cast<std::uint8_t>(
        std::clamp(1.4f * (1.0f - t) - 0.25f, 0.0f, 1.0f) * 255.0f);
    writePixel(rgb, index, r, g, b);
}

std::array<std::uint8_t, 3> formationColor(
    GeologicalFormationClass value) {
    switch (value) {
        case GeologicalFormationClass::Lowland: return {92, 132, 88};
        case GeologicalFormationClass::Basin: return {64, 120, 164};
        case GeologicalFormationClass::MountainRange: return {150, 108, 82};
        case GeologicalFormationClass::RidgeBelt: return {198, 160, 108};
        case GeologicalFormationClass::Escarpment: return {206, 92, 64};
        case GeologicalFormationClass::Valley: return {62, 148, 124};
        case GeologicalFormationClass::StrataBench: return {170, 132, 176};
        case GeologicalFormationClass::Count:
        case GeologicalFormationClass::Unknown:
        default: return {24, 24, 24};
    }
}

std::array<std::uint8_t, 3> layerColor(std::uint8_t layerId) {
    const float hue = static_cast<float>(layerId & 15u) / 16.0f;
    const float s = 0.65f;
    const float v = 0.85f;
    const float sector = hue * 6.0f;
    const int i = static_cast<int>(std::floor(sector));
    const float f = sector - static_cast<float>(i);
    const float p = v * (1.0f - s);
    const float q = v * (1.0f - f * s);
    const float t = v * (1.0f - (1.0f - f) * s);
    float r = v, g = v, b = v;
    switch (i % 6) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
    return {static_cast<std::uint8_t>(r * 255.0f),
            static_cast<std::uint8_t>(g * 255.0f),
            static_cast<std::uint8_t>(b * 255.0f)};
}

std::array<std::uint8_t, 3> refinementColor(std::uint8_t band) {
    switch (band) {
        case 1: return {56, 82, 170};
        case 2: return {62, 148, 174};
        case 3: return {126, 176, 92};
        case 4: return {224, 148, 58};
        default: return {24, 24, 24};
    }
}

} // namespace

int main(int argc, char** argv) {
    std::string algorithm = "classic";
    std::string outputDirectory;
    int size = 512;
    int refinement = 4;
    int lodLimit = 4;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--algorithm" && i + 1 < argc) algorithm = argv[++i];
        else if (arg == "--output" && i + 1 < argc)
            outputDirectory = argv[++i];
        else if (arg == "--size" && i + 1 < argc) size = std::atoi(argv[++i]);
        else if (arg == "--refinement" && i + 1 < argc)
            refinement = std::atoi(argv[++i]);
        else if (arg == "--lod-limit" && i + 1 < argc)
            lodLimit = std::atoi(argv[++i]);
    }
    if (outputDirectory.empty()) {
        std::cerr << "usage: geological_formation_debug_maps --output DIR "
                     "[--algorithm classic|fibonacci] [--size N] "
                     "[--refinement 1..4] [--lod-limit 1..4]\n";
        return 2;
    }
    if (size < 32 || size > 1024) size = 512;
    std::filesystem::create_directories(outputDirectory);

    const bool fibonacci = algorithm == "fibonacci" ||
                           algorithm == "fibonacci-curves";
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    const float waterLevel = fibonacci
        ? OpenWorldTerrainConfig::fibonacciParameters().waterLevel
        : OpenWorldTerrainConfig::terrainParameters().waterLevel;

    auto baseStart = std::chrono::steady_clock::now();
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
    std::shared_ptr<const HeightFunction> baseHeightConst = baseHeight;
    std::shared_ptr<const SignedDistanceFunction> baseSdf = std::dynamic_pointer_cast<const SignedDistanceFunction>(baseHeight);
    if (!baseSdf) {
        std::cerr << "base terrain does not implement SignedDistanceFunction\n";
        return 1;
    }
    const double baseMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - baseStart).count();

    EnvironmentFieldConfig config;
    config.enabled = true;
    config.seed = 0x5F1B0A21u;
    config.sampleStepMeters = OpenWorldTerrainConfig::kTileSize;
    config.formation.enabled = true;
    config.formation.refinementLevel = refinement;
    config.formation.lodDetailLimit = lodLimit;
    config.sanitize();

    auto formationStart = std::chrono::steady_clock::now();
    auto surface = std::make_shared<GeologicalTerrainSurface>(
        baseHeightConst, baseSdf, mapBox, OpenWorldTerrainConfig::kTileSize,
        config);
    const double formationMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - formationStart).count();
    if (!surface->valid() || !surface->hasBakedGrid()) {
        std::cerr << "geological surface creation failed\n";
        return 1;
    }
    auto field = std::make_shared<EnvironmentalField>(
        std::shared_ptr<const HeightFunction>(surface), mapBox, config,
        waterLevel, surface->formation());
    if (!field->valid()) {
        std::cerr << "environmental field creation failed\n";
        return 1;
    }

    const int width = size;
    const int heightPixels = size;
    const std::size_t count =
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(heightPixels);
    std::vector<std::uint8_t> elevationBeforeRgb(count * 3u);
    std::vector<std::uint8_t> elevationRgb(count * 3u);
    std::vector<std::uint8_t> deltaRgb(count * 3u);
    std::vector<std::uint8_t> formationRgb(count * 3u);
    std::vector<std::uint8_t> regionalRgb(count * 3u);
    std::vector<std::uint8_t> ridgeRgb(count * 3u);
    std::vector<std::uint8_t> valleyRgb(count * 3u);
    std::vector<std::uint8_t> erosionRgb(count * 3u);
    std::vector<std::uint8_t> layerRgb(count * 3u);
    std::vector<std::uint8_t> bandRgb(count * 3u);

    const float minX = mapBox.getMin().x;
    const float maxX = mapBox.getMax().x;
    const float minZ = mapBox.getMin().z;
    const float maxZ = mapBox.getMax().z;
    std::vector<float> beforeHeights(count, 0.0f);
    std::vector<float> afterHeights(count, 0.0f);
    std::vector<float> deltas(count, 0.0f);
    std::array<std::uint32_t, 8> formationCounts{};
    std::array<std::uint32_t, 5> bandCounts{};
    std::array<std::uint32_t, 16> layerCounts{};
    std::size_t failures = 0;
    const EnvironmentProperty mapMask =
        EnvironmentProperty::Elevation |
        EnvironmentProperty::FormationClass |
        EnvironmentProperty::FormationStructure |
        EnvironmentProperty::GeologicalLayer |
        EnvironmentProperty::GeologicalOrientation |
        EnvironmentProperty::RefinementLevel;
    const auto sampleStart = std::chrono::steady_clock::now();
    for (int row = 0; row < heightPixels; ++row) {
        const float z = minZ + (maxZ - minZ) *
            (static_cast<float>(row) + 0.5f) /
            static_cast<float>(heightPixels);
        for (int col = 0; col < width; ++col) {
            const float x = minX + (maxX - minX) *
                (static_cast<float>(col) + 0.5f) /
                static_cast<float>(width);
            const std::size_t index =
                static_cast<std::size_t>(row) * static_cast<std::size_t>(width) +
                static_cast<std::size_t>(col);
            const float before = baseHeightConst->getHeightAt(x, z);
            EnvironmentFieldSample sample;
            if (!field->sample(x, z, mapMask, sample)) {
                ++failures;
                beforeHeights[index] = before;
                afterHeights[index] = before;
                continue;
            }
            const float after = sample.elevationMeters;
            beforeHeights[index] = before;
            afterHeights[index] = after;
            deltas[index] = after - before;
            const auto fi = static_cast<std::size_t>(
                sample.geologicalFormation.formation);
            if (fi < formationCounts.size()) ++formationCounts[fi];
            const auto bi = static_cast<std::size_t>(
                sample.geologicalFormation.refinementBand);
            if (bi < bandCounts.size()) ++bandCounts[bi];
            const auto li = static_cast<std::size_t>(
                sample.geologicalFormation.geologicalLayerId);
            if (li < layerCounts.size()) ++layerCounts[li];

            const auto fcol = formationColor(
                sample.geologicalFormation.formation);
            writePixel(formationRgb, index, fcol[0], fcol[1], fcol[2]);
            writeHeat(regionalRgb, index,
                      sample.geologicalFormation.regionalInfluence);
            writeHeat(ridgeRgb, index,
                      sample.geologicalFormation.ridgeInfluence);
            writeHeat(valleyRgb, index,
                      sample.geologicalFormation.valleyInfluence);
            writeHeat(erosionRgb, index,
                      sample.geologicalFormation.erosionInfluence);
            const auto lcol = layerColor(
                sample.geologicalFormation.geologicalLayerId);
            writePixel(layerRgb, index, lcol[0], lcol[1], lcol[2]);
            const auto bcol = refinementColor(
                sample.geologicalFormation.refinementBand);
            writePixel(bandRgb, index, bcol[0], bcol[1], bcol[2]);
        }
    }
    const double sampleMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - sampleStart).count();

    float minBefore = 1.0e30f, maxBefore = -1.0e30f;
    float minAfter = 1.0e30f, maxAfter = -1.0e30f;
    float minDelta = 1.0e30f, maxDelta = -1.0e30f;
    for (std::size_t i = 0; i < count; ++i) {
        minBefore = std::min(minBefore, beforeHeights[i]);
        maxBefore = std::max(maxBefore, beforeHeights[i]);
        minAfter = std::min(minAfter, afterHeights[i]);
        maxAfter = std::max(maxAfter, afterHeights[i]);
        minDelta = std::min(minDelta, deltas[i]);
        maxDelta = std::max(maxDelta, deltas[i]);
    }
    if (!(maxBefore > minBefore)) maxBefore = minBefore + 1.0f;
    if (!(maxAfter > minAfter)) maxAfter = minAfter + 1.0f;
    const float deltaExtent = std::max(
        std::max(std::fabs(minDelta), std::fabs(maxDelta)), 1.0f);
    for (std::size_t i = 0; i < count; ++i) {
        const auto b = static_cast<std::uint8_t>(
            clamp01((beforeHeights[i] - minBefore) /
                    (maxBefore - minBefore)) * 255.0f);
        const auto a = static_cast<std::uint8_t>(
            clamp01((afterHeights[i] - minAfter) /
                    (maxAfter - minAfter)) * 255.0f);
        writePixel(elevationBeforeRgb, i, b, b, b);
        writePixel(elevationRgb, i, a, a, a);
        const float normalized = std::clamp(deltas[i] / deltaExtent,
                                            -1.0f, 1.0f);
        const float t = 0.5f * normalized + 0.5f;
        writeHeat(deltaRgb, i, t);
    }

    writePpm(outputDirectory + "/elevation_before.ppm", width, heightPixels,
             elevationBeforeRgb);
    writePpm(outputDirectory + "/elevation.ppm", width, heightPixels,
             elevationRgb);
    writePpm(outputDirectory + "/height_delta.ppm", width, heightPixels,
             deltaRgb);
    writePpm(outputDirectory + "/formation_class.ppm", width, heightPixels,
             formationRgb);
    writePpm(outputDirectory + "/regional_structure.ppm", width, heightPixels,
             regionalRgb);
    writePpm(outputDirectory + "/ridge_influence.ppm", width, heightPixels,
             ridgeRgb);
    writePpm(outputDirectory + "/valley_influence.ppm", width, heightPixels,
             valleyRgb);
    writePpm(outputDirectory + "/erosion_influence.ppm", width, heightPixels,
             erosionRgb);
    writePpm(outputDirectory + "/geological_layer.ppm", width, heightPixels,
             layerRgb);
    writePpm(outputDirectory + "/refinement_band.ppm", width, heightPixels,
             bandRgb);

    std::ostringstream summary;
    summary << std::fixed << std::setprecision(4);
    summary << "Geological formation diagnostic maps\n";
    summary << "algorithm=" << (fibonacci ? "fibonacci-curves" : "classic-fbm")
            << " refinement=" << refinement << " lod_limit=" << lodLimit
            << " effective_bands=" << config.formation.effectiveRefinementLevel()
            << " seed=" << config.seed
            << " image=" << width << "x" << heightPixels
            << " orientation=row0_zmin_col0_xmin\n";
    summary << "base_ms=" << baseMs << " formation_ms=" << formationMs
            << " sample_ms=" << sampleMs << " failures=" << failures << "\n";
    summary << "elevation_before_range_m=[" << minBefore << "," << maxBefore
            << "] elevation_after_range_m=[" << minAfter << "," << maxAfter
            << "] delta_range_m=[" << minDelta << "," << maxDelta << "]\n";
    summary << "formation_classes:";
    for (std::size_t i = 0; i <= static_cast<std::size_t>(
                                      GeologicalFormationClass::StrataBench);
         ++i) {
        summary << " " << geologicalFormationClassName(
                            static_cast<GeologicalFormationClass>(i))
                << "=" << formationCounts[i];
    }
    summary << "\nrefinement_bands:";
    for (std::size_t i = 0; i < bandCounts.size(); ++i)
        summary << " " << i << "=" << bandCounts[i];
    summary << "\nlayers_non_empty=";
    for (std::size_t i = 0; i < layerCounts.size(); ++i) {
        if (layerCounts[i] > 0) summary << " " << i << ":" << layerCounts[i];
    }
    summary << "\nformation_memory_bytes=" << surface->memoryBytes()
            << " grid_memory_bytes=" << surface->grid().memoryBytes()
            << " formation_object_bytes=" << surface->formation()->memoryBytes()
            << " sample_bytes=" << sizeof(EnvironmentFieldSample) << "\n";
    std::ofstream summaryFile(outputDirectory + "/summary.txt");
    summaryFile << summary.str();
    std::cout << summary.str();
    return failures == 0 ? 0 : 1;
}
