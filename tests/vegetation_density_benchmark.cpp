// Phase 3 CPU benchmark: environmental density-field evaluation, coherent
// spatial variation, deterministic placement generation at different density
// scales/LOD distances, and memory footprint. No GPU resources are created by
// this core module; the runtime app logs provide integrated sampling counts.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <sys/resource.h>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"
#include "src/world/vegetation/VegetationSpatialSampler.hpp"

namespace {

class RollingHeightFunction : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        return 80.0f + 42.0f * std::sin(x / 180.0f) * std::cos(z / 210.0f) +
               16.0f * std::sin((x + 0.7f * z) / 75.0f);
    }
};

std::string cpuModelName() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("model name", 0) == 0) {
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos)
                return line.substr(colon + 1);
        }
    }
    return "unknown";
}

long peakRssKiB() {
    struct rusage usage {};
    if (getrusage(RUSAGE_SELF, &usage) != 0) return 0;
    return usage.ru_maxrss;
}

template <typename Fn>
double timeMs(Fn&& fn, int iterations) {
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < iterations; ++i) fn(i);
    const double seconds = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();
    return seconds * 1000.0 / std::max(iterations, 1);
}

} // namespace

int main(int argc, char** argv) {
    std::string outputDirectory;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--output-dir" && i + 1 < argc)
            outputDirectory = argv[++i];
    }

    EnvironmentFieldConfig config;
    config.enabled = true;
    config.seed = 0x5F1B0A21u;
    config.sampleStepMeters = 16.0f;
    config.cacheCapacity = 8192u;
    config.formation.enabled = true;
    config.formation.refinementLevel = 3;
    config.sanitize();

    const BoundingBox bounds(glm::vec3(-4096.0f, -128.0f, -4096.0f),
                             glm::vec3(4096.0f, 1024.0f, 4096.0f));
    const auto height = std::make_shared<RollingHeightFunction>();
    const auto environment =
        std::make_shared<EnvironmentalField>(height, bounds, config, 0.0f);
    VegetationDensityConfig densityConfig;
    densityConfig.enabled = true;
    densityConfig.seed = 0x5EEDBEEFu;
    const auto density = std::make_shared<VegetationDensityField>(
        environment, densityConfig, defaultVegetationProfiles());
    if (!environment->valid() || !density->valid()) {
        std::cerr << "failed to construct benchmark fields\n";
        return 1;
    }

    const std::size_t meadow = vegetationProfileIndexById("grass_meadow");
    const std::size_t pine = vegetationProfileIndexById("pine");

    // Reuse one EnvironmentField mask for the "old" environmental sample
    // baseline: same full sample cost a placement caller paid before Phase 3.
    constexpr EnvironmentProperty kFullMask =
        EnvironmentProperty::Elevation | EnvironmentProperty::Slope |
        EnvironmentProperty::Orientation | EnvironmentProperty::RidgeValley |
        EnvironmentProperty::GeologicalClass |
        EnvironmentProperty::RockExposure | EnvironmentProperty::RockHardness |
        EnvironmentProperty::SoilClass | EnvironmentProperty::SoilDepth |
        EnvironmentProperty::Moisture | EnvironmentProperty::FormationClass |
        EnvironmentProperty::FormationStructure;

    // Warm the exact-point cache before timed repeated sampling.
    EnvironmentFieldSample warmField;
    VegetationDensitySample warmDensity;
    environment->sample(0.0f, 0.0f, kFullMask, warmField);
    density->sampleProfile(0.0f, 0.0f, pine, warmDensity);

    const int kSamples = 4096;
    double checksum = 0.0;
    environment->clearCache();
    const double oldFieldMs = timeMs([&](int i) {
        const float x = -1500.0f + (i % 64) * 47.0f;
        const float z = -1200.0f + ((i / 64) % 64) * 39.0f;
        EnvironmentFieldSample sample;
        environment->sample(x, z, kFullMask, sample);
        checksum += sample.moisture + sample.rockExposure;
    }, kSamples);

    environment->clearCache();
    const double densityProfileMs = timeMs([&](int i) {
        const float x = -1500.0f + (i % 64) * 47.0f;
        const float z = -1200.0f + ((i / 64) % 64) * 39.0f;
        VegetationDensitySample sample;
        density->sampleProfile(x, z, pine, sample);
        checksum += sample.density;
    }, kSamples);

    environment->clearCache();
    const double densityLayerMs = timeMs([&](int i) {
        const float x = -1500.0f + (i % 64) * 47.0f;
        const float z = -1200.0f + ((i / 64) % 64) * 39.0f;
        VegetationDensitySample sample;
        density->sampleLayerMaximum(x, z, VegetationLayer::Grass, sample);
        checksum += sample.density;
    }, kSamples);

    const double spatialMs = timeMs([&](int i) {
        const float x = -1500.0f + (i % 64) * 47.0f;
        const float z = -1200.0f + ((i / 64) % 64) * 39.0f;
        checksum += density->spatialVariationAt(x, z, pine);
    }, kSamples);

    // Cold placement generation (one full call each, including environmental
    // field sampling for every candidate/neighbour evaluated).
    environment->clearCache();
    const glm::vec2 treeRegionMin(-256.0f, -256.0f);
    const glm::vec2 treeRegionMax(256.0f, 256.0f);
    auto placementStart = std::chrono::steady_clock::now();
    const auto treePlacement = VegetationSpatialSampler::generateRegion(
        *density, pine, treeRegionMin, treeRegionMax);
    const double treePlacementMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - placementStart).count();
    checksum += static_cast<double>(treePlacement.size());

    environment->clearCache();
    const glm::vec2 grassRegionMin(-24.0f, -24.0f);
    const glm::vec2 grassRegionMax(24.0f, 24.0f);
    placementStart = std::chrono::steady_clock::now();
    const auto grassPlacement = VegetationSpatialSampler::generateRegion(
        *density, meadow, grassRegionMin, grassRegionMax);
    const double grassPlacementMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - placementStart).count();
    checksum += static_cast<double>(grassPlacement.size());

    std::array<std::size_t, 3> densityCounts{};
    std::array<double, 3> densityTimes{};
    const std::array<float, 3> scales{0.25f, 0.5f, 1.0f};
    for (std::size_t i = 0; i < scales.size(); ++i) {
        VegetationDensityConfig scaledConfig = densityConfig;
        scaledConfig.globalDensity = scales[i];
        const auto scaled = std::make_shared<VegetationDensityField>(
            environment, scaledConfig, defaultVegetationProfiles());
        environment->clearCache();
        placementStart = std::chrono::steady_clock::now();
        const auto points = VegetationSpatialSampler::generateRegion(
            *scaled, pine, glm::vec2(-160.0f, -160.0f),
            glm::vec2(160.0f, 160.0f));
        densityTimes[i] = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - placementStart).count();
        densityCounts[i] = points.size();
        checksum += static_cast<double>(points.size());
    }

    VegetationDensityConfig lodFar = densityConfig;
    lodFar.lodDistanceMeters = 2048.0f;
    const auto lodField = std::make_shared<VegetationDensityField>(
        environment, lodFar, defaultVegetationProfiles());
    environment->clearCache();
    const auto lodPoints = VegetationSpatialSampler::generateRegion(
        *lodField, pine, glm::vec2(-160.0f, -160.0f),
        glm::vec2(160.0f, 160.0f));
    const std::size_t defaultLodCount = densityCounts[2];
    const bool lodCountsEqual = lodPoints.size() == defaultLodCount;

    const long rssKiB = peakRssKiB();
    std::ostringstream json;
    json << std::fixed << std::setprecision(6);
    json << "{\n"
         << "  \"old_environment_sample_us\": " << oldFieldMs * 1000.0 << ",\n"
         << "  \"density_profile_sample_us\": " << densityProfileMs * 1000.0
         << ",\n"
         << "  \"density_layer_max_sample_us\": " << densityLayerMs * 1000.0
         << ",\n"
         << "  \"spatial_variation_us\": " << spatialMs * 1000.0 << ",\n"
         << "  \"tree_region_points\": " << treePlacement.size() << ",\n"
         << "  \"tree_region_generation_ms\": " << treePlacementMs << ",\n"
         << "  \"grass_region_points\": " << grassPlacement.size() << ",\n"
         << "  \"grass_region_generation_ms\": " << grassPlacementMs << ",\n"
         << "  \"density_025_points\": " << densityCounts[0] << ",\n"
         << "  \"density_050_points\": " << densityCounts[1] << ",\n"
         << "  \"density_100_points\": " << densityCounts[2] << ",\n"
         << "  \"density_025_ms\": " << densityTimes[0] << ",\n"
         << "  \"density_050_ms\": " << densityTimes[1] << ",\n"
         << "  \"density_100_ms\": " << densityTimes[2] << ",\n"
         << "  \"lod_2048_points\": " << lodPoints.size() << ",\n"
         << "  \"lod_placement_stable\": " << (lodCountsEqual ? "true" : "false")
         << ",\n"
         << "  \"profile_count\": " << density->profileCount() << ",\n"
         << "  \"profile_object_bytes\": " << sizeof(VegetationProfile) << ",\n"
         << "  \"density_sample_bytes\": " << sizeof(VegetationDensitySample)
         << ",\n"
         << "  \"placement_point_bytes\": " << sizeof(VegetationPlacementPoint)
         << ",\n"
         << "  \"density_field_memory_bytes\": " << density->memoryBytes()
         << ",\n"
         << "  \"environment_field_memory_bytes\": "
         << environment->memoryBytes() << ",\n"
         << "  \"environment_cache_entries\": " << environment->cacheEntryCount()
         << ",\n"
         << "  \"environment_cache_capacity\": " << environment->cacheCapacity()
         << ",\n"
         << "  \"gpu_overhead_bytes\": 0,\n"
         << "  \"peak_rss_kib\": " << rssKiB << ",\n"
         << "  \"checksum\": " << checksum << "\n"
         << "}\n";

    std::cout << "[vegetation-density-benchmark] "
              << "old env sample=" << std::fixed << std::setprecision(3)
              << oldFieldMs * 1000.0 << " us/query, density profile sample="
              << densityProfileMs * 1000.0
              << " us/query, layer-max sample="
              << densityLayerMs * 1000.0
              << " us/query, spatial variation="
              << spatialMs * 1000.0 << " us/query, tree 512m region="
              << treePlacement.size()
              << " pts in " << treePlacementMs << " ms, grass 48m region="
              << grassPlacement.size() << " pts in " << grassPlacementMs
              << " ms, density scales=" << densityCounts[0] << "/"
              << densityCounts[1] << "/" << densityCounts[2]
              << ", profile object=" << sizeof(VegetationProfile)
              << " B, density sample=" << sizeof(VegetationDensitySample)
              << " B, placement point=" << sizeof(VegetationPlacementPoint)
              << " B, field=" << density->memoryBytes()
              << " B, env field=" << environment->memoryBytes()
              << " B, GPU=0 B, RSS=" << rssKiB << " KiB" << std::endl;

    if (!outputDirectory.empty()) {
        std::ofstream out(outputDirectory + "/benchmark.json");
        if (out) out << json.str();
        std::ofstream host(outputDirectory + "/host.txt");
        if (host) host << "cpu:" << cpuModelName() << "\n";
    }
    return 0;
}
