// Phase 14 persistent living worlds CPU diagnostic map fixture: builds a
// synthetic environmental/climate fixture, runs deterministic long-term
// ecological evolution with a disturbance event and writes all 12 documented
// ecological debug channels as PPM maps plus a JSON summary. No GPU resources.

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
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/ecology/EcologicalDebugChannel.hpp"
#include "src/world/ecology/EcologicalDebugMap.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/ecology/EcologicalMetrics.hpp"
#include "src/world/ecology/EcologicalRenderSnapshot.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/environment/EnvironmentalField.hpp"

namespace {

class RollingTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    float getHeightAt(float x, float z) const override {
        const float cx = 45.0f * std::sin(z * 0.035f);
        return 180.0f + 0.055f * std::abs(x - cx) - 0.03f * z +
               2.0f * std::sin(x * 0.04f) * std::cos(z * 0.03f);
    }
    float distance(const glm::vec3& p) const override {
        return p.y - getHeightAt(p.x, p.z);
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }
};

void writePpm(const std::string& path, int width, int height,
              const std::vector<std::uint32_t>& rgba) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << width << " " << height << "\n255\n";
    std::vector<std::uint8_t> rgb(static_cast<std::size_t>(width) *
                                  static_cast<std::size_t>(height) * 3u);
    for (std::size_t i = 0; i < rgba.size(); ++i) {
        rgb[i * 3u] = static_cast<std::uint8_t>(rgba[i] & 0xffu);
        rgb[i * 3u + 1u] =
            static_cast<std::uint8_t>((rgba[i] >> 8u) & 0xffu);
        rgb[i * 3u + 2u] =
            static_cast<std::uint8_t>((rgba[i] >> 16u) & 0xffu);
    }
    out.write(reinterpret_cast<const char*>(rgb.data()),
              static_cast<std::streamsize>(rgb.size()));
}

const char* channelStem(EcologicalDebugChannel channel) {
    switch (channel) {
        case EcologicalDebugChannel::SpeciesDistribution:
            return "species_distribution";
        case EcologicalDebugChannel::VegetationAge: return "vegetation_age";
        case EcologicalDebugChannel::Biomass: return "biomass";
        case EcologicalDebugChannel::HealthStress: return "health_stress";
        case EcologicalDebugChannel::CanopyDensity: return "canopy_density";
        case EcologicalDebugChannel::Regeneration: return "regeneration";
        case EcologicalDebugChannel::Mortality: return "mortality";
        case EcologicalDebugChannel::Succession: return "succession";
        case EcologicalDebugChannel::Biodiversity: return "biodiversity";
        case EcologicalDebugChannel::DeadwoodLitter:
            return "deadwood_litter";
        case EcologicalDebugChannel::SeedBank: return "seed_bank";
        case EcologicalDebugChannel::Representation: return "representation";
        default: return "unknown";
    }
}

} // namespace

int main(int argc, char** argv) {
    std::string outputDirectory;
    int size = 384;
    std::string conditionKey = "mature-forest";
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--output" && i + 1 < argc)
            outputDirectory = argv[++i];
        else if (arg == "--size" && i + 1 < argc)
            size = std::atoi(argv[++i]);
        else if (arg == "--condition" && i + 1 < argc)
            conditionKey = argv[++i];
    }
    if (outputDirectory.empty()) {
        std::cerr << "usage: persistent_living_worlds_debug_maps --output DIR "
                     "[--size N] [--condition KEY]\n";
        return 2;
    }
    size = std::clamp(size, 64, 1024);
    std::filesystem::create_directories(outputDirectory);
    const auto terrain = std::make_shared<RollingTerrain>();
    const BoundingBox bounds(glm::vec3(-256.0f, -128.0f, -256.0f),
                             glm::vec3(256.0f, 800.0f, 256.0f));
    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.sampleStepMeters = 16.0f;
    envConfig.cacheCapacity = 2048u;
    envConfig.sanitize();
    auto environment = std::make_shared<EnvironmentalField>(
        terrain, bounds, envConfig, 0.0f);
    ClimateConfig climateConfig;
    climateConfig.enabled = true;
    climateConfig.resolutionMeters = 64.0f;
    applyClimatePreset(ClimatePreset::Temperate, climateConfig);
    climateConfig.enabled = true;
    climateConfig.sanitize();
    auto climate = std::make_shared<ClimateField>(
        terrain, bounds, 0.0f, climateConfig, nullptr);
    if (!environment || !environment->valid() || !climate ||
        !climate->valid()) {
        std::cerr << "environment or climate unavailable\n";
        return 1;
    }
    environment->attachClimateField(climate);

    EcologicalEvolutionConfig config;
    config.enabled = true;
    config.seed = 0xEC014F14u;
    config.preset = EcosystemPreset::TemperateMixedForest;
    config.initialCondition =
        ecologicalInitialConditionFromKey(conditionKey.c_str());
    config.resolutionMeters = 16.0f;
    config.simulationYears = 120.0f;
    config.timeStepYears = 15.0f;
    config.maxSteps = 8;
    config.growthRate = 1.0f;
    config.regenerationIntensity = 1.0f;
    config.environmentalStress = 1.0f;
    config.populationDensity = 1.0f;
    config.decompositionRate = 1.0f;
    config.climateResponse = 1.0f;
    config.hierarchicalSimulation = true;
    config.detailedRadiusMeters = 192.0f;
    config.cohortRadiusMeters = 512.0f;
    config.maxOrganisms = 3000;
    config.maxCohorts = 20000;
    config.sanitize();

    const auto start = std::chrono::steady_clock::now();
    EcologicalWorld world;
    if (!world.initialize(config, environment)) {
        std::cerr << "ecological world initialization failed: "
                  << world.lastError() << "\n";
        return 1;
    }
    if (!world.simulate()) {
        std::cerr << "ecological simulation failed: " << world.lastError()
                  << "\n";
        return 1;
    }
    EcologicalDisturbanceEvent windthrow;
    windthrow.id = 1u;
    windthrow.type = EcosystemDisturbanceType::Windthrow;
    windthrow.center = glm::vec2(0.0f, 0.0f);
    windthrow.radiusMeters = 170.0f;
    windthrow.intensity = 0.65f;
    windthrow.seed = 0xD157u;
    world.applyDisturbance(windthrow);
    world.step();
    const auto snapshot = world.createRenderSnapshot();
    const EcologicalMetrics metrics = world.computeMetrics();
    const double totalMs = std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now() - start)
                               .count();

    std::vector<std::uint32_t> pixels;
    for (int i = 0; i < static_cast<int>(kEcologicalDebugChannelCount); ++i) {
        const auto channel = static_cast<EcologicalDebugChannel>(i);
        if (!EcologicalDebugMap::render(world, channel, size, pixels) ||
            pixels.size() != static_cast<std::size_t>(size) *
                                  static_cast<std::size_t>(size)) {
            std::cerr << "debug channel failed: "
                      << ecologicalDebugChannelName(channel) << "\n";
            return 1;
        }
        writePpm(outputDirectory + "/" + channelStem(channel) + ".ppm",
                 size, size, pixels);
    }

    std::ofstream manifest(outputDirectory + "/manifest.json");
    manifest << std::fixed << std::setprecision(4);
    manifest << "{\n"
             << "  \"condition\": \"" << conditionKey << "\",\n"
             << "  \"worldId\": \"" << world.worldId() << "\",\n"
             << "  \"regionId\": \"" << world.regionId() << "\",\n"
             << "  \"size\": " << size << ",\n"
             << "  \"resolutionMeters\": " << config.resolutionMeters << ",\n"
             << "  \"simulationYears\": " << config.simulationYears << ",\n"
             << "  \"simulationMs\": " << totalMs << ",\n"
             << "  \"organisms\": " << world.organismCount() << ",\n"
             << "  \"cohorts\": " << world.cohortCount() << ",\n"
             << "  \"population\": " << world.totalPopulation() << ",\n"
             << "  \"biomassKg\": " << metrics.totalBiomassKg << ",\n"
             << "  \"canopy\": " << metrics.meanCanopyDensity << ",\n"
             << "  \"deadwoodKg\": " << metrics.deadwoodAbundanceKg << ",\n"
             << "  \"litterKg\": " << metrics.litterAbundanceKg << ",\n"
             << "  \"speciesRichness\": " << metrics.speciesRichness << ",\n"
             << "  \"snapshotTrees\": "
             << (snapshot ? snapshot->renderTrees().size() : 0u) << ",\n"
             << "  \"memoryBytes\": " << world.memoryBytes() << ",\n"
             << "  \"channels\": [\n";
    for (int i = 0; i < static_cast<int>(kEcologicalDebugChannelCount); ++i) {
        const auto channel = static_cast<EcologicalDebugChannel>(i);
        manifest << "    {\"name\": \""
                 << ecologicalDebugChannelName(channel)
                 << "\", \"stem\": \"" << channelStem(channel) << "\"}"
                 << (i + 1 < static_cast<int>(kEcologicalDebugChannelCount)
                         ? "," : "")
                 << "\n";
    }
    manifest << "  ]\n}\n";
    std::cout << "wrote " << kEcologicalDebugChannelCount << " maps at "
              << size << "x" << size << " to " << outputDirectory
              << " (world " << world.worldId() << ", "
              << world.organismCount() << " organisms, "
              << world.cohortCount() << " cohorts)\n";
    return 0;
}
