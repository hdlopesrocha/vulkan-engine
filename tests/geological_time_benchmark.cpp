// Phase 12 CPU benchmark for the geological time machine: all presets,
// resolution scaling, memory/state footprint, checkpoint restore/replay,
// deterministic repeat, comparison/cross-section cost and World Genesis
// integration with Classic fBM and Fibonacci Curves. No GPU resources.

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

#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/geotime/GeologicalCrossSection.hpp"
#include "src/world/geotime/GeologicalPreset.hpp"
#include "src/world/geotime/GeologicalStateComparison.hpp"
#include "src/world/geotime/GeologicalTimeMachine.hpp"
#include "src/world/geotime/GeologicalTimelineConfig.hpp"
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

class BenchmarkTerrain : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        return 420.0f + 880.0f * std::sin(x * 0.0007f) *
                            std::cos(z * 0.0008f) +
               280.0f * std::sin((x + z) * 0.0012f) +
               160.0f * std::sin((x - z) * 0.0021f);
    }
};

const BoundingBox kWorldBounds(glm::vec3(-4096.0f, -512.0f, -4096.0f),
                               glm::vec3(4096.0f, 3200.0f, 4096.0f));

GeologicalTimelineConfig presetConfig(GeologicalPreset preset, float resolution) {
    GeologicalTimelineConfig config;
    config.enabled = true;
    config.seed = 0x51A7F00Du;
    config.startAgeMa = 20.0;
    config.endAgeMa = 0.0;
    config.resolutionMeters = resolution;
    config.waterLevelMeters = 0.0f;
    applyGeologicalPreset(config, preset);
    config.resolutionMeters = resolution;
    config.waterLevelMeters = 0.0f;
    config.sanitize();
    return config;
}

WorldGenerationConfig worldConfig(bool fibonacci) {
    WorldGenerationConfig config;
    config.genesis.enabled = true;
    config.genesis.seed = 0x51A7F00Du;
    config.genesis.quality = WorldGenerationQuality::Standard;
    config.genesis.worldSizeMeters = 512.0f;
    config.genesis.chunkSizeMeters = 128.0f;
    config.genesis.enabledStages = kAllWorldGenerationStagesMask;
    config.algorithm = fibonacci ? OpenWorldTerrainAlgorithm::FibonacciCurves
                                 : OpenWorldTerrainAlgorithm::ClassicFbm;
    config.bounds = BoundingBox(glm::vec3(-256.0f, -128.0f, -256.0f),
                                glm::vec3(256.0f, 512.0f, 256.0f));
    config.waterLevelMeters = -64.0f;
    config.classicFbm.amplitude = 150.0f;
    config.classicFbm.frequency = 1.0f / 192.0f;
    config.classicFbm.offset = -8.0f;
    config.classicFbm.octaves = 6;
    config.classicFbm.waterLevel = -64.0f;
    config.classicFbm.flattenOpenFields = true;
    config.classicFbm.flattenBiomeScale = 1.0f / 128.0f;
    config.classicFbm.flattenBiomeThreshold = 0.44f;
    config.classicFbm.flattenBiomeBlend = 0.16f;
    config.classicFbm.flattenEdgeSoftness = 6.0f;
    config.fibonacci.mapWidth = 512.0f;
    config.fibonacci.mapDepth = 512.0f;
    config.fibonacci.baseElevation = -8.0f;
    config.fibonacci.maxHeight = 260.0f;
    config.fibonacci.primaryLength = 240.0f;
    config.fibonacci.primaryRidgeWidth = 72.0f;
    config.fibonacci.primaryRidgeAmplitude = 90.0f;
    config.fibonacci.columnSamplingResolution = 16.0f;
    config.fibonacci.waterLevel = -64.0f;
    config.environment.enabled = true;
    config.environment.sampleStepMeters = 16.0f;
    config.environment.cacheCapacity = 2048u;
    config.climate.enabled = true;
    applyClimatePreset(ClimatePreset::Temperate, config.climate);
    config.climate.enabled = true;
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
    config.vegetationDensity.enabled = true;
    config.linearFeatures.enabled = true;
    config.geologicalTime = presetConfig(
        GeologicalPreset::GlacialAlpineLandscape, 64.0f);
    config.geologicalTime.waterLevelMeters = config.waterLevelMeters;
    config.sanitize();
    return config;
}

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

    auto terrain = std::make_shared<BenchmarkTerrain>();
    GeologicalSimulationInputs inputs;

    struct PresetMetric {
        std::string name;
        bool success = false;
        bool deterministic = false;
        double ms = 0.0;
        std::size_t memoryBytes = 0;
        std::size_t initialMemoryBytes = 0;
        std::size_t layers = 0;
        std::size_t events = 0;
        std::size_t checkpoints = 0;
        double maxHeightDelta = 0.0;
        float finalSeaLevel = 0.0f;
        double restoreMs = 0.0;
    };
    std::vector<PresetMetric> presets;
    for (int i = 0; i < static_cast<int>(kGeologicalPresetCount); ++i) {
        const auto preset = static_cast<GeologicalPreset>(i);
        const GeologicalTimelineConfig config =
            presetConfig(preset, 256.0f);
        PresetMetric metric;
        metric.name = geologicalPresetName(preset);
        GeologicalTimeMachine machine;
        const auto start = Clock::now();
        metric.success =
            machine.initialize(config, terrain, kWorldBounds, inputs) &&
            machine.simulate();
        metric.ms = msSince(start);
        GeologicalEvolutionResult result = machine.result();
        if (metric.success && result.valid && result.finalState &&
            result.initialState) {
            GeologicalStateComparison comparison = compareGeologicalStates(
                *result.initialState, *result.finalState);
            metric.deterministic = comparison.valid;
            metric.memoryBytes = result.finalState->memoryBytes();
            metric.initialMemoryBytes = result.initialState->memoryBytes();
            metric.layers = result.finalState->layers().size();
            metric.events = result.completedEvents;
            metric.checkpoints = result.checkpoints.size();
            metric.maxHeightDelta = comparison.maxHeightDifferenceMeters;
            metric.finalSeaLevel = result.finalState->seaLevelMeters();
            // Repeat for determinism + checkpoint restore timing.
            GeologicalTimeMachine repeat;
            const bool repeatOk =
                repeat.initialize(config, terrain, kWorldBounds, inputs) &&
                repeat.simulate();
            if (!repeatOk ||
                repeat.result().finalState->maxHeightDifference(
                    *result.finalState) != 0.0) {
                metric.deterministic = false;
            }
            if (!result.checkpoints.empty()) {
                const GeologicalCheckpoint* restore = nullptr;
                for (const GeologicalCheckpoint& checkpoint :
                     result.checkpoints) {
                    if (checkpoint.automatic &&
                        checkpoint.nextEventIndex > 0u &&
                        checkpoint.nextEventIndex < result.totalEvents) {
                        restore = &checkpoint;
                        break;
                    }
                }
                if (restore && repeat.restoreCheckpoint(restore->name)) {
                    const auto restoreStart = Clock::now();
                    repeat.resume();
                    const bool ok = repeat.simulate();
                    metric.restoreMs = msSince(restoreStart);
                    if (!ok ||
                        repeat.result().finalState->maxHeightDifference(
                            *result.finalState) != 0.0) {
                        metric.deterministic = false;
                    }
                }
            }
        }
        presets.push_back(metric);
    }

    struct ResolutionMetric {
        float resolution = 0.0f;
        int cells = 0;
        bool success = false;
        double ms = 0.0;
        std::size_t memoryBytes = 0;
        std::size_t layers = 0;
    };
    std::vector<ResolutionMetric> resolutions;
    const std::array<float, 4> resolutionSteps{512.0f, 256.0f, 128.0f, 64.0f};
    for (float resolution : resolutionSteps) {
        const GeologicalTimelineConfig config = presetConfig(
            GeologicalPreset::AncientMountainRange, resolution);
        GeologicalTimeMachine machine;
        const auto start = Clock::now();
        const bool ok =
            machine.initialize(config, terrain, kWorldBounds, inputs) &&
            machine.simulate();
        ResolutionMetric metric;
        metric.resolution = resolution;
        metric.ms = msSince(start);
        metric.success = ok;
        if (ok) {
            GeologicalEvolutionResult result = machine.result();
            metric.cells = static_cast<int>(result.finalState->cellCount());
            metric.memoryBytes = result.finalState->memoryBytes();
            metric.layers = result.finalState->layers().size();
        }
        resolutions.push_back(metric);
    }

    // Cross-section + state comparison timing on a 256 m preset result.
    GeologicalTimeMachine visualMachine;
    const GeologicalTimelineConfig visualConfig = presetConfig(
        GeologicalPreset::GlacialAlpineLandscape, 256.0f);
    if (visualMachine.initialize(visualConfig, terrain, kWorldBounds, inputs) &&
        visualMachine.simulate()) {
        GeologicalEvolutionResult visualResult = visualMachine.result();
        GeologicalCrossSectionSettings settings;
        settings.startX = -3500.0f;
        settings.startZ = 0.0f;
        settings.endX = 3500.0f;
        settings.endZ = 0.0f;
        settings.widthPixels = 512;
        settings.heightPixels = 192;
        std::vector<std::uint32_t> pixels;
        const auto crossStart = Clock::now();
        const bool crossOk = GeologicalCrossSection::render(
            *visualResult.finalState, settings, pixels);
        const double crossMs = msSince(crossStart);
        const auto compareStart = Clock::now();
        GeologicalStateComparison comparison = compareGeologicalStates(
            *visualResult.initialState, *visualResult.finalState);
        const double compareMs = msSince(compareStart);
        const long rss = peakRssKiB();
        std::ostringstream json;
        json << std::fixed << std::setprecision(4);
        json << "{\n"
             << "  \"host_cpu\": \"" << cpuModelName() << "\",\n"
             << "  \"peak_rss_kib\": " << rss << ",\n"
             << "  \"world_size_m\": 8192,\n"
             << "  \"preset_resolution_m\": 256,\n"
             << "  \"cross_section_512x192_ms\": " << crossMs << ",\n"
             << "  \"cross_section_ok\": "
             << (crossOk ? "true" : "false") << ",\n"
             << "  \"state_compare_ms\": " << compareMs << ",\n"
             << "  \"state_compare_max_height_m\": "
             << comparison.maxHeightDifferenceMeters << ",\n"
             << "  \"presets\": [\n";
        for (std::size_t i = 0; i < presets.size(); ++i) {
            const PresetMetric& m = presets[i];
            json << "    {\"preset\": \"" << m.name << "\""
                 << ", \"success\": " << (m.success ? "true" : "false")
                 << ", \"deterministic\": "
                 << (m.deterministic ? "true" : "false")
                 << ", \"simulation_ms\": " << m.ms
                 << ", \"state_memory_bytes\": " << m.memoryBytes
                 << ", \"initial_state_memory_bytes\": "
                 << m.initialMemoryBytes
                 << ", \"layers\": " << m.layers
                 << ", \"events\": " << m.events
                 << ", \"checkpoints\": " << m.checkpoints
                 << ", \"max_height_delta_m\": " << m.maxHeightDelta
                 << ", \"final_sea_level_m\": " << m.finalSeaLevel
                 << ", \"resume_from_checkpoint_ms\": " << m.restoreMs
                 << "}" << (i + 1 < presets.size() ? "," : "") << "\n";
        }
        json << "  ],\n  \"resolution_sweep\": [\n";
        for (std::size_t i = 0; i < resolutions.size(); ++i) {
            const ResolutionMetric& m = resolutions[i];
            json << "    {\"resolution_m\": " << m.resolution
                 << ", \"cells\": " << m.cells
                 << ", \"success\": " << (m.success ? "true" : "false")
                 << ", \"simulation_ms\": " << m.ms
                 << ", \"state_memory_bytes\": " << m.memoryBytes
                 << ", \"layers\": " << m.layers << "}"
                 << (i + 1 < resolutions.size() ? "," : "") << "\n";
        }
        json << "  ],\n  \"world_genesis\": [\n";
        WorldGenerationCoordinator coordinator;
        for (int g = 0; g < 2; ++g) {
            const bool fibonacci = g == 1;
            const WorldGenerationConfig config = worldConfig(fibonacci);
            const auto start = Clock::now();
            WorldGenerationResult result = coordinator.generate(config);
            const double totalMs = msSince(start);
            const bool ok = result.success && result.data &&
                            result.data->geologicalEvolution &&
                            result.data->geologicalEvolution->valid;
            bool deterministic = ok;
            if (ok) {
                WorldGenerationResult again = coordinator.generate(config);
                deterministic = again.success && again.data &&
                    again.data->geologicalEvolution &&
                    again.data->geologicalEvolution->finalState
                            ->maxHeightDifference(
                                *result.data->geologicalEvolution->finalState) ==
                        0.0;
            }
            json << "    {\"algorithm\": \""
                 << (fibonacci ? "fibonacci" : "classic") << "\""
                 << ", \"success\": " << (ok ? "true" : "false")
                 << ", \"deterministic\": "
                 << (deterministic ? "true" : "false")
                 << ", \"total_ms\": " << totalMs
                 << ", \"geological_simulation_ms\": "
                 << (ok ? result.data->geologicalEvolution->simulationMs : 0.0)
                 << ", \"geological_state_memory_bytes\": "
                 << (ok ? result.data->geologicalEvolution->finalState
                               ->memoryBytes()
                         : 0u)
                 << ", \"world_memory_bytes\": "
                 << (ok ? result.data->memoryBytes() : 0u)
                 << ", \"final_sea_level_m\": "
                 << (ok ? result.data->effectiveWaterLevelMeters : 0.0f)
                 << "}" << (g == 0 ? "," : "") << "\n";
        }
        json << "  ]\n}\n";
        if (!outputDirectory.empty()) {
            std::ofstream out(outputDirectory +
                              "/geological_time_benchmark.json");
            out << json.str();
        }
        std::cout << json.str();
        return 0;
    }
    std::cerr << "visual benchmark simulation failed\n";
    return 1;
}
