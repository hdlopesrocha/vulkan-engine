// Phase 13 CPU benchmark for dynamic hydrological landscape evolution:
// synthetic process presets, resolution scaling, sediment accounting, peak
// RSS, World Genesis Classic/Fibonacci integration and separate CPU timing
// (rendering costs are measured independently by headless runtime logs).

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <sys/resource.h>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/hydrology/HydrologyEvolutionConfig.hpp"
#include "src/world/hydrology/HydrologyEvolutionInput.hpp"
#include "src/world/hydrology/HydrologyEvolutionSimulator.hpp"
#include "src/world/hydrology/HydrologyLandscapePreset.hpp"
#include "src/world/worldgen/WorldGenerationConfig.hpp"
#include "src/world/worldgen/WorldGenerationCoordinator.hpp"
#include "src/world/worldgen/WorldGenerationData.hpp"
#include "src/world/worldgen/WorldGenerationQuality.hpp"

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

class Terrain : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        const float cx = 420.0f * std::sin(z * 0.0017f) +
                         180.0f * std::sin(z * 0.0043f);
        return 420.0f + 0.06f * std::abs(x - cx) - 0.025f * z +
               80.0f * std::sin(x * 0.004f) * std::sin(z * 0.003f);
    }
};

HydrologyEvolutionInput baseInput(float resolution) {
    HydrologyEvolutionInput input;
    input.waterLevelMeters = 0.0f;
    input.hydrologyConfig.enabled = true;
    input.hydrologyConfig.resolutionMeters = resolution;
    input.hydrologyConfig.minChannelContributingAreaMeters2 = 18000.0f;
    input.hydrologyConfig.headwaterThreshold = 0.25f;
    input.hydrologyConfig.lakeSensitivity = 0.65f;
    input.hydrologyConfig.wetlandSensitivity = 0.65f;
    input.hydrologyConfig.sanitize();
    input.environmentConfig.enabled = true;
    input.environmentConfig.sampleStepMeters = 16.0f;
    input.environmentConfig.cacheCapacity = 1024u;
    input.erosionConfig.enabled = true;
    input.erosionConfig.resolutionMeters = resolution;
    input.erosionConfig.iterations = 1;
    input.erosionConfig.maxErosionDepthMeters = 12.0f;
    input.erosionConfig.maxDepositionHeightMeters = 8.0f;
    input.erosionConfig.sanitize();
    input.climateConfig.precipitationMmPerYear = 1050.0f;
    input.climateConfig.sanitize();
    return input;
}

WorldGenerationConfig worldConfig(bool fibonacci) {
    WorldGenerationConfig c;
    c.genesis.enabled = true;
    c.genesis.seed = 0x51A7F00Du;
    c.genesis.quality = WorldGenerationQuality::Standard;
    c.genesis.worldSizeMeters = 512.0f;
    c.genesis.chunkSizeMeters = 128.0f;
    c.genesis.enabledStages = kAllWorldGenerationStagesMask;
    c.algorithm = fibonacci ? OpenWorldTerrainAlgorithm::FibonacciCurves
                            : OpenWorldTerrainAlgorithm::ClassicFbm;
    c.bounds = BoundingBox(glm::vec3(-256.0f, -128.0f, -256.0f),
                           glm::vec3(256.0f, 512.0f, 256.0f));
    c.waterLevelMeters = 0.0f;
    c.terrainTileSize = 16.0f;
    c.classicFbm.amplitude = 150.0f;
    c.classicFbm.frequency = 1.0f / 192.0f;
    c.classicFbm.offset = -8.0f;
    c.classicFbm.octaves = 6;
    c.classicFbm.waterLevel = 0.0f;
    c.classicFbm.flattenOpenFields = true;
    c.classicFbm.flattenBiomeScale = 1.0f / 128.0f;
    c.classicFbm.flattenBiomeThreshold = 0.44f;
    c.classicFbm.flattenBiomeBlend = 0.16f;
    c.classicFbm.flattenEdgeSoftness = 6.0f;
    c.fibonacci.mapWidth = 512.0f;
    c.fibonacci.mapDepth = 512.0f;
    c.fibonacci.baseElevation = -8.0f;
    c.fibonacci.maxHeight = 260.0f;
    c.fibonacci.primaryLength = 240.0f;
    c.fibonacci.primaryRidgeWidth = 72.0f;
    c.fibonacci.primaryRidgeAmplitude = 90.0f;
    c.fibonacci.columnSamplingResolution = 16.0f;
    c.fibonacci.waterLevel = 0.0f;
    c.environment.enabled = true;
    c.environment.sampleStepMeters = 16.0f;
    c.environment.cacheCapacity = 2048u;
    c.climate.enabled = true;
    applyClimatePreset(ClimatePreset::Temperate, c.climate);
    c.climate.enabled = true;
    c.climate.resolutionMeters = 64.0f;
    c.hydrology.enabled = true;
    c.hydrology.resolutionMeters = 32.0f;
    c.hydrology.minChannelContributingAreaMeters2 = 8000.0f;
    c.erosion.enabled = true;
    c.erosion.resolutionMeters = 32.0f;
    c.erosion.iterations = 1;
    c.surfaceFormation.enabled = true;
    c.surfaceFormation.resolutionMeters = 64.0f;
    c.ecosystem.enabled = true;
    applyEcosystemPreset(EcosystemPreset::TemperateMixedForest, c.ecosystem);
    c.ecosystem.enabled = true;
    c.ecosystem.resolutionMeters = 64.0f;
    c.vegetationDensity.enabled = true;
    c.linearFeatures.enabled = true;
    c.hydrologicalEvolution.enabled = true;
    applyHydrologyLandscapePreset(c.hydrologicalEvolution,
                                  HydrologyLandscapePreset::MeanderingPlain);
    c.hydrologicalEvolution.resolutionMeters = 32.0f;
    c.hydrologicalEvolution.channelSampleSpacingMeters = 16.0f;
    c.hydrologicalEvolution.simulationYears = 80.0;
    c.hydrologicalEvolution.timeStepYears = 20.0;
    c.hydrologicalEvolution.maxSteps = 6;
    c.hydrologicalEvolution.sanitize();
    c.sanitize();
    return c;
}
} // namespace

int main(int argc, char** argv) {
    std::string outputDirectory;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--output-dir" && i + 1 < argc)
            outputDirectory = argv[++i];
    }
    if (!outputDirectory.empty())
        std::filesystem::create_directories(outputDirectory);

    const BoundingBox bounds(glm::vec3(-4096.0f, -512.0f, -4096.0f),
                             glm::vec3(4096.0f, 3200.0f, 4096.0f));
    auto terrain = std::make_shared<Terrain>();
    struct Row {
        std::string name;
        bool success = false;
        double ms = 0.0;
        std::size_t memory = 0;
        std::size_t channels = 0;
        std::size_t lakes = 0;
        std::size_t deltas = 0;
        std::size_t waterfalls = 0;
        double eroded = 0.0;
        double deposited = 0.0;
        double balance = 0.0;
        int steps = 0;
        float maxFloodArea = 0.0f;
    };
    std::vector<Row> rows;
    for (int i = 0; i < static_cast<int>(kHydrologyLandscapePresetCount); ++i) {
        const auto preset = static_cast<HydrologyLandscapePreset>(i);
        HydrologyEvolutionConfig config;
        applyHydrologyLandscapePreset(config, preset);
        config.resolutionMeters = 128.0f;
        config.channelSampleSpacingMeters = 32.0f;
        config.maxSteps = 8;
        config.sanitize();
        HydrologyEvolutionSimulator simulator;
        const auto start = Clock::now();
        const bool ok =
            simulator.initialize(config, terrain, bounds,
                                 baseInput(128.0f)) &&
            simulator.simulate();
        Row row;
        row.name = hydrologyLandscapePresetName(preset);
        row.ms = msSince(start);
        row.success = ok;
        if (ok) {
            HydrologyEvolutionResult result = simulator.result();
            if (result.field) {
                row.memory = result.field->memoryBytes();
                row.channels = result.field->channels().size();
                row.lakes = result.field->lakes().size();
                row.deltas = result.field->deltas().size();
                row.waterfalls = result.field->waterfalls().size();
                row.eroded =
                    result.field->sedimentBudget().erodedVolumeMeters3;
                row.deposited =
                    result.field->sedimentBudget().depositedVolumeMeters3;
                row.balance =
                    result.field->sedimentBudget().balanceErrorMeters3;
                row.steps = result.field->stepsCompleted();
                for (const HydrologyEvolutionHistoryEntry& h :
                     result.field->history())
                    row.maxFloodArea =
                        std::max(row.maxFloodArea,
                                 h.floodAreaSquareMeters);
            }
        }
        rows.push_back(row);
    }

    struct ResRow {
        float res = 0.0f;
        int cells = 0;
        bool ok = false;
        double ms = 0.0;
        std::size_t memory = 0;
    };
    std::vector<ResRow> resolutionRows;
    const BoundingBox smallBounds(glm::vec3(-1024.0f, -256.0f, -1024.0f),
                                  glm::vec3(1024.0f, 1200.0f, 1024.0f));
    for (float res : {128.0f, 64.0f, 32.0f}) {
        HydrologyEvolutionConfig config;
        applyHydrologyLandscapePreset(config,
                                      HydrologyLandscapePreset::MeanderingPlain);
        config.resolutionMeters = res;
        config.channelSampleSpacingMeters = std::min(16.0f, res);
        config.simulationYears = 60.0;
        config.timeStepYears = 20.0;
        config.maxSteps = 4;
        config.sanitize();
        HydrologyEvolutionSimulator simulator;
        const auto start = Clock::now();
        const bool ok = simulator.initialize(config, terrain, smallBounds,
                                              baseInput(res)) &&
                        simulator.simulate();
        ResRow row;
        row.res = res;
        row.ms = msSince(start);
        row.ok = ok;
        if (ok) {
            auto result = simulator.result();
            if (result.field) {
                row.cells = static_cast<int>(result.field->cellCount());
                row.memory = result.field->memoryBytes();
            }
        }
        resolutionRows.push_back(row);
    }

    struct WorldRow {
        std::string algorithm;
        bool ok = false;
        bool deterministic = false;
        double totalMs = 0.0;
        double hydroMs = 0.0;
        std::size_t hydroMemory = 0;
        std::size_t worldMemory = 0;
    };
    std::vector<WorldRow> worlds;
    WorldGenerationCoordinator coordinator;
    for (int i = 0; i < 2; ++i) {
        const bool fibonacci = i == 1;
        WorldGenerationConfig config = worldConfig(fibonacci);
        const auto start = Clock::now();
        WorldGenerationResult result = coordinator.generate(config);
        WorldRow row;
        row.algorithm = fibonacci ? "fibonacci" : "classic";
        row.totalMs = msSince(start);
        row.ok = result.success && result.data &&
                 result.data->hydrologicalEvolution &&
                 result.data->hydrologicalEvolution->valid;
        if (row.ok) {
            row.hydroMs = result.data->hydrologicalEvolution->simulationMs;
            row.hydroMemory =
                result.data->hydrologicalEvolution->field->memoryBytes();
            row.worldMemory = result.data->memoryBytes();
            WorldGenerationResult again = coordinator.generate(config);
            row.deterministic = again.success && again.data &&
                again.data->hydrologicalEvolution &&
                again.data->hydrologicalEvolution->field &&
                again.data->hydrologicalEvolution->field->heights() ==
                    result.data->hydrologicalEvolution->field->heights();
        }
        worlds.push_back(row);
    }

    const long rss = peakRssKiB();
    std::ostringstream json;
    json << std::fixed << std::setprecision(4);
    json << "{\n  \"host_cpu\": \"" << cpuModelName() << "\",\n"
         << "  \"peak_rss_kib\": " << rss << ",\n"
         << "  \"world_size_m\": 8192,\n"
         << "  \"preset_resolution_m\": 128,\n"
         << "  \"presets\": [\n";
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        json << "    {\"preset\": \"" << r.name << "\""
             << ", \"success\": " << (r.success ? "true" : "false")
             << ", \"simulation_ms\": " << r.ms
             << ", \"steps\": " << r.steps
             << ", \"memory_bytes\": " << r.memory
             << ", \"channels\": " << r.channels
             << ", \"lakes\": " << r.lakes
             << ", \"deltas\": " << r.deltas
             << ", \"waterfalls\": " << r.waterfalls
             << ", \"eroded_volume_m3\": " << r.eroded
             << ", \"deposited_volume_m3\": " << r.deposited
             << ", \"balance_error_m3\": " << r.balance
             << ", \"max_flood_area_m2\": " << r.maxFloodArea
             << "}" << (i + 1 < rows.size() ? "," : "") << "\n";
    }
    json << "  ],\n  \"resolution_sweep\": [\n";
    for (std::size_t i = 0; i < resolutionRows.size(); ++i) {
        const ResRow& r = resolutionRows[i];
        json << "    {\"resolution_m\": " << r.res
             << ", \"cells\": " << r.cells
             << ", \"success\": " << (r.ok ? "true" : "false")
             << ", \"simulation_ms\": " << r.ms
             << ", \"memory_bytes\": " << r.memory << "}"
             << (i + 1 < resolutionRows.size() ? "," : "") << "\n";
    }
    json << "  ],\n  \"world_genesis\": [\n";
    for (std::size_t i = 0; i < worlds.size(); ++i) {
        const WorldRow& r = worlds[i];
        json << "    {\"algorithm\": \"" << r.algorithm << "\""
             << ", \"success\": " << (r.ok ? "true" : "false")
             << ", \"deterministic\": "
             << (r.deterministic ? "true" : "false")
             << ", \"total_ms\": " << r.totalMs
             << ", \"hydro_simulation_ms\": " << r.hydroMs
             << ", \"hydro_state_memory_bytes\": " << r.hydroMemory
             << ", \"world_memory_bytes\": " << r.worldMemory
             << "}" << (i + 1 < worlds.size() ? "," : "") << "\n";
    }
    json << "  ]\n}\n";
    if (!outputDirectory.empty()) {
        std::ofstream out(outputDirectory +
                          "/hydrological_landscapes_benchmark.json");
        out << json.str();
    }
    std::cout << json.str();
    return 0;
}
