// Phase 11 CPU benchmark for integrated world generation: quality/sweep
// timings and memory, per-stage timings, selective regeneration/reuse,
// material-appearance no-op, regional rebuild and both Open World generators.
// No GPU resources.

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
#include <sstream>
#include <string>
#include <sys/resource.h>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/climate/ClimateSeason.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/climate/ClimateWeatherState.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/worldgen/WorldChunkSampler.hpp"
#include "src/world/worldgen/WorldGenerationCoordinator.hpp"
#include "src/world/worldgen/WorldGenerationData.hpp"
#include "src/world/worldgen/WorldGenerationManifest.hpp"
#include "src/world/worldgen/WorldGenerationQuality.hpp"
#include "src/world/worldgen/WorldGenerationResult.hpp"

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}

long peakRssKiB() {
    struct rusage usage {};
    if (getrusage(RUSAGE_SELF, &usage) != 0) return 0;
    return usage.ru_maxrss;
}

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

WorldGenerationConfig syntheticConfig(WorldGenerationQuality quality,
                                       float resolutionScale = 1.0f) {
    WorldGenerationConfig config;
    config.genesis.enabled = true;
    config.genesis.seed = 0x51A7F00Du;
    config.genesis.quality = quality;
    config.genesis.resolutionScale = resolutionScale;
    config.genesis.worldSizeMeters = 512.0f;
    config.genesis.chunkSizeMeters = 128.0f;
    config.genesis.enabledStages = kAllWorldGenerationStagesMask;
    config.bounds = BoundingBox(glm::vec3(-256.0f, -128.0f, -256.0f),
                                glm::vec3(256.0f, 512.0f, 256.0f));
    config.waterLevelMeters = -64.0f;
    config.classicFbm.amplitude = 150.0f;
    config.classicFbm.frequency = 1.0f / 192.0f;
    config.classicFbm.offset = -8.0f;
    config.classicFbm.octaves = 6;
    config.classicFbm.baseShape = OpenWorldSurface::BaseShape::CappedCylinder;
    config.classicFbm.waterLevel = -64.0f;
    config.classicFbm.flattenOpenFields = true;
    config.classicFbm.flattenBiomeScale = 1.0f / 128.0f;
    config.classicFbm.flattenBiomeThreshold = 0.44f;
    config.classicFbm.flattenBiomeBlend = 0.16f;
    config.classicFbm.ridgeAmplitude = 55.0f;
    config.classicFbm.ridgeFrequency = 1.0f / 72.0f;
    config.classicFbm.ridgeOctaves = 3;
    config.environment.enabled = true;
    config.environment.sampleStepMeters = 16.0f;
    config.environment.cacheCapacity = 4096u;
    config.environment.formation.enabled = true;
    config.environment.formation.intensity = 0.7f;
    config.environment.formation.regionalStructureScaleMeters = 420.0f;
    config.environment.formation.refinementLevel = 2;
    config.environment.formation.lodDetailLimit = 2;
    config.environment.formation.horizontalDisplacementMeters = 4.0f;
    config.climate.enabled = true;
    applyClimatePreset(ClimatePreset::Temperate, config.climate);
    config.climate.enabled = true;
    config.climate.season = ClimateSeason::Spring;
    config.climate.weatherState = ClimateWeatherState::Clear;
    config.climate.resolutionMeters = 64.0f;
    config.hydrology.enabled = true;
    config.hydrology.resolutionMeters = 64.0f;
    config.hydrology.minChannelContributingAreaMeters2 = 8000.0f;
    config.erosion.enabled = true;
    config.erosion.resolutionMeters = 64.0f;
    config.erosion.iterations = 2;
    config.surfaceFormation.enabled = true;
    config.surfaceFormation.resolutionMeters = 64.0f;
    config.ecosystem.enabled = true;
    applyEcosystemPreset(EcosystemPreset::TemperateMixedForest,
                         config.ecosystem);
    config.ecosystem.enabled = true;
    config.ecosystem.resolutionMeters = 64.0f;
    config.ecosystem.simulationYears = 70.0f;
    config.vegetationDensity.enabled = true;
    config.linearFeatures.enabled = true;
    return config;
}

WorldGenerationConfig openWorldConfig(bool fibonacci) {
    OpenWorldTerrainSettings settings;
    settings.algorithm = fibonacci ? OpenWorldTerrainAlgorithm::FibonacciCurves
                                   : OpenWorldTerrainAlgorithm::ClassicFbm;
    settings.worldGenesis.enabled = true;
    settings.worldGenesis.seed = 0x51A7F00Du;
    settings.worldGenesis.quality = WorldGenerationQuality::Standard;
    settings.worldGenesis.chunkSizeMeters = 512.0f;
    settings.worldGenesis.enabledStages = kAllWorldGenerationStagesMask;
    settings.environment.enabled = true;
    settings.environment.sampleStepMeters = 64.0f;
    settings.environment.cacheCapacity = 8192u;
    settings.environment.formation.enabled = true;
    settings.environment.formation.refinementLevel = 2;
    settings.environment.formation.lodDetailLimit = 2;
    settings.environment.formation.intensity = 0.7f;
    settings.climate.enabled = true;
    applyClimatePreset(ClimatePreset::Temperate, settings.climate);
    settings.climate.enabled = true;
    settings.climate.season = ClimateSeason::Spring;
    settings.climate.weatherState = ClimateWeatherState::Clear;
    settings.climate.resolutionMeters = 128.0f;
    settings.hydrology.enabled = true;
    settings.hydrology.resolutionMeters = 128.0f;
    settings.hydrology.minChannelContributingAreaMeters2 = 250000.0f;
    settings.erosion.enabled = true;
    settings.erosion.resolutionMeters = 128.0f;
    settings.erosion.iterations = 2;
    settings.erosion.regionBoundsEnabled = false;
    settings.surfaceFormation.enabled = true;
    settings.surfaceFormation.resolutionMeters = 128.0f;
    settings.ecosystem.enabled = true;
    applyEcosystemPreset(EcosystemPreset::TemperateMixedForest,
                         settings.ecosystem);
    settings.ecosystem.enabled = true;
    settings.ecosystem.resolutionMeters = 128.0f;
    settings.ecosystem.simulationYears = 80.0f;
    settings.vegetationDensity.enabled = true;
    settings.linearFeatures.enabled = true;
    settings.sanitize();
    return settings.toWorldGenerationConfig();
}

struct SelectiveMetric {
    std::string name;
    bool success = false;
    double ms = 0.0;
    WorldGenerationStageMask rebuilt = 0u;
    WorldGenerationStageMask reused = 0u;
    std::size_t memoryBytes = 0;
};

} // namespace

int main(int argc, char** argv) {
    std::string outputDirectory;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--output-dir" && i + 1 < argc)
            outputDirectory = argv[++i];
    }
    if (!outputDirectory.empty())
        std::filesystem::create_directories(outputDirectory);

    WorldGenerationCoordinator coordinator;

    // Quality sweep on synthetic 512 m world.
    std::array<WorldGenerationQuality, 3> qualities{
        WorldGenerationQuality::Draft, WorldGenerationQuality::Standard,
        WorldGenerationQuality::High};
    std::vector<WorldGenerationConfig> sweepConfigs;
    std::vector<WorldGenerationResult> sweepResults;
    std::vector<double> sweepMs;
    for (WorldGenerationQuality quality : qualities) {
        const WorldGenerationConfig cfg = syntheticConfig(quality);
        const auto start = Clock::now();
        WorldGenerationResult result = coordinator.generate(cfg);
        sweepMs.push_back(msSince(start));
        sweepConfigs.push_back(cfg);
        sweepResults.push_back(result);
    }
    const WorldGenerationConfig baseConfig =
        syntheticConfig(WorldGenerationQuality::Standard);
    const WorldGenerationResult base = coordinator.generate(baseConfig);
    if (!base.success || !base.data) {
        std::cerr << "synthetic generation failed: " << base.error << "\n";
        return 1;
    }

    std::vector<SelectiveMetric> selective;
    auto measureSelective = [&](const std::string& name,
                                const WorldGenerationConfig& config,
                                std::shared_ptr<const WorldGenerationData> prev) {
        SelectiveMetric metric;
        metric.name = name;
        const auto start = Clock::now();
        WorldGenerationResult result =
            coordinator.generate(config, std::move(prev));
        metric.ms = msSince(start);
        metric.success = result.success && result.data;
        if (result.data) {
            metric.rebuilt = result.data->manifest.rebuiltStages;
            metric.reused = result.data->manifest.reusedStages;
            metric.memoryBytes = result.data->memoryBytes();
        }
        selective.push_back(metric);
        return result;
    };

    measureSelective("unchanged_reuse", baseConfig, base.data);
    WorldGenerationConfig veg = baseConfig;
    veg.vegetationDensity.globalDensity = 0.45f;
    measureSelective("vegetation_density", veg, base.data);
    WorldGenerationConfig climate = baseConfig;
    climate.climate.seed ^= 0x55AA55AAu;
    measureSelective("climate_seed", climate, base.data);
    WorldGenerationConfig ecosystem = baseConfig;
    ecosystem.ecosystem.seed ^= 0x10u;
    measureSelective("ecosystem_seed", ecosystem, base.data);
    WorldGenerationConfig tint = baseConfig;
    tint.surfaceFormation.materialTint = {0.8f, 0.2f, 0.3f};
    measureSelective("material_appearance", tint, base.data);
    WorldGenerationConfig erosion = baseConfig;
    erosion.erosion.iterations = 4;
    measureSelective("erosion_iterations", erosion, base.data);
    WorldGenerationConfig snow = baseConfig;
    snow.climate.season = ClimateSeason::Winter;
    snow.climate.weatherState = ClimateWeatherState::Snow;
    measureSelective("seasonal_weather", snow, base.data);
    const auto forcedStart = Clock::now();
    WorldGenerationResult forced =
        coordinator.regenerateStages(
            baseConfig, worldGenerationStageBit(
                            WorldGenerationStage::Climate),
            base.data);
    {
        SelectiveMetric metric;
        metric.name = "forced_climate";
        metric.ms = msSince(forcedStart);
        metric.success = forced.success && forced.data;
        if (forced.data) {
            metric.rebuilt = forced.data->manifest.rebuiltStages;
            metric.reused = forced.data->manifest.reusedStages;
            metric.memoryBytes = forced.data->memoryBytes();
        }
        selective.push_back(metric);
    }
    WorldGenerationRegion region;
    region.minX = -128.0f;
    region.maxX = 0.0f;
    region.minZ = -128.0f;
    region.maxZ = 0.0f;
    const auto regionalStart = Clock::now();
    WorldGenerationResult regional =
        coordinator.regenerateRegion(baseConfig, region, base.data);
    SelectiveMetric regionalMetric;
    regionalMetric.name = "regional_derived_rebuild";
    regionalMetric.ms = msSince(regionalStart);
    regionalMetric.success = regional.success && regional.data;
    if (regional.data) {
        regionalMetric.rebuilt = regional.data->manifest.rebuiltStages;
        regionalMetric.reused = regional.data->manifest.reusedStages;
        regionalMetric.memoryBytes = regional.data->memoryBytes();
    }
    selective.push_back(regionalMetric);

    // Both Open World generators.
    std::vector<WorldGenerationResult> generatorResults;
    std::vector<WorldGenerationConfig> generatorConfigs;
    std::vector<double> generatorMs;
    std::vector<bool> generatorDeterministic;
    for (int pass = 0; pass < 2; ++pass) {
        const bool fibonacci = pass == 1;
        const WorldGenerationConfig cfg = openWorldConfig(fibonacci);
        const auto start = Clock::now();
        WorldGenerationResult result = coordinator.generate(cfg);
        generatorMs.push_back(msSince(start));
        generatorConfigs.push_back(cfg);
        generatorResults.push_back(result);
        bool deterministic = result.success && result.data;
        if (deterministic) {
            WorldGenerationResult again = coordinator.generate(cfg);
            deterministic = again.success && again.data &&
                again.data->manifest.worldId == result.data->manifest.worldId &&
                again.data->manifest.completedStages ==
                    result.data->manifest.completedStages &&
                std::fabs(again.data->finalHeightSurface->getHeightAt(0.0f,
                                                                      0.0f) -
                          result.data->finalHeightSurface->getHeightAt(0.0f,
                                                                       0.0f)) <
                    1.0e-4f;
        }
        generatorDeterministic.push_back(deterministic);
    }

    // Chunk sample timing/order check on synthetic base data.
    const WorldGenerationChunkGrid grid(baseConfig.bounds, 128.0f);
    std::vector<WorldGenerationChunkSample> chunkA, chunkB;
    const auto chunkStart = Clock::now();
    for (int cz = 0; cz < grid.chunkCountZ(); ++cz) {
        for (int cx = 0; cx < grid.chunkCountX(); ++cx) {
            WorldChunkSampler::sampleChunk(*base.data, grid, cx, cz, 8, 8,
                                           chunkA);
        }
    }
    const double chunkMs = msSince(chunkStart);
    (void)chunkB;

    const long peakRss = peakRssKiB();
    std::ostringstream json;
    json << std::fixed << std::setprecision(4);
    json << "{\n"
         << "  \"host_cpu\": \"" << cpuModelName() << "\",\n"
         << "  \"peak_rss_kib\": " << peakRss << ",\n"
         << "  \"synthetic_world_size_m\": " << baseConfig.genesis.worldSizeMeters
         << ",\n"
         << "  \"synthetic_world_id\": \"" << base.data->manifest.worldId
         << "\",\n"
         << "  \"synthetic_memory_bytes\": " << base.data->memoryBytes()
         << ",\n"
         << "  \"chunk_sample_all_chunks_ms\": " << chunkMs << ",\n"
         << "  \"quality_sweep\": [\n";
    for (std::size_t i = 0; i < qualities.size(); ++i) {
        const bool ok = sweepResults[i].success && sweepResults[i].data;
        json << "    {\"quality\": \""
             << worldGenerationQualityName(qualities[i]) << "\""
             << ", \"success\": " << (ok ? "true" : "false")
             << ", \"total_ms\": " << sweepMs[i]
             << ", \"memory_bytes\": "
             << (ok ? sweepResults[i].data->memoryBytes() : 0u);
        for (int s = 0; s < static_cast<int>(kWorldGenerationStageCount); ++s) {
            const auto stage = static_cast<WorldGenerationStage>(s);
            const auto* r = ok ? sweepResults[i].data->manifest.stageResult(stage)
                               : nullptr;
            json << ", \"stage_" << worldGenerationStageLetter(stage)
                 << "_ms\": " << (r ? r->durationMs : 0.0);
        }
        json << "}" << (i + 1 < qualities.size() ? "," : "") << "\n";
    }
    json << "  ],\n  \"selective\": [\n";
    for (std::size_t i = 0; i < selective.size(); ++i) {
        const SelectiveMetric& m = selective[i];
        json << "    {\"case\": \"" << m.name << "\""
             << ", \"success\": " << (m.success ? "true" : "false")
             << ", \"ms\": " << m.ms
             << ", \"rebuilt_mask\": " << m.rebuilt
             << ", \"reused_mask\": " << m.reused
             << ", \"memory_bytes\": " << m.memoryBytes << "}"
             << (i + 1 < selective.size() ? "," : "") << "\n";
    }
    json << "  ],\n  \"generators\": [\n";
    for (std::size_t i = 0; i < generatorResults.size(); ++i) {
        const WorldGenerationResult& r = generatorResults[i];
        const bool ok = r.success && r.data;
        json << "    {\"algorithm\": \""
             << (i == 0 ? "classic" : "fibonacci") << "\""
             << ", \"success\": " << (ok ? "true" : "false")
             << ", \"total_ms\": " << generatorMs[i]
             << ", \"memory_bytes\": " << (ok ? r.data->memoryBytes() : 0u)
             << ", \"deterministic\": "
             << (generatorDeterministic[i] ? "true" : "false")
             << ", \"world_id\": " << (ok ? "\"" + r.data->manifest.worldId + "\"" : "\"\"");
        for (int s = 0; s < static_cast<int>(kWorldGenerationStageCount); ++s) {
            const auto stage = static_cast<WorldGenerationStage>(s);
            const auto* stageResult = ok ? r.data->manifest.stageResult(stage)
                                         : nullptr;
            json << ", \"stage_" << worldGenerationStageLetter(stage)
                 << "_ms\": " << (stageResult ? stageResult->durationMs : 0.0);
        }
        if (ok) {
            json << ", \"final_height_origin\": "
                 << r.data->finalHeightSurface->getHeightAt(0.0f, 0.0f)
                 << ", \"mean_canopy\": "
                 << r.data->ecosystemField->meanCanopyCoverage()
                 << ", \"erosion_changed_cells\": "
                 << r.data->erosionField->changedCellCount()
                 << ", \"hydrology_channels\": "
                 << r.data->hydrologyField->channelCellCount();
        }
        json << "}" << (i + 1 < generatorResults.size() ? "," : "") << "\n";
    }
    json << "  ]\n}\n";
    if (!outputDirectory.empty()) {
        std::ofstream out(outputDirectory +
                          "/world_generation_benchmark.json");
        out << json.str();
    }
    std::cout << json.str();
    return 0;
}
