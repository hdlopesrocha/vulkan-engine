// Phase 14 CPU benchmark for persistent living worlds and long-term
// ecological evolution: world-size/resolution/density scaling, hierarchical
// representation cost, initial conditions, incremental region refresh,
// metrics/snapshot query latency, serialization/checkpoint cost and World
// Genesis Stage G integration. No GPU resources or rendering work.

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
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/ecology/EcologicalMetrics.hpp"
#include "src/world/ecology/EcologicalRenderSnapshot.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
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

double median(std::vector<double> values) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const std::size_t n = values.size();
    return n % 2 == 1 ? values[n / 2]
                      : 0.5 * (values[n / 2 - 1] + values[n / 2]);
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
            if (colon != std::string::npos) return line.substr(colon + 1);
        }
    }
    return "unknown";
}

class RollingTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    float getHeightAt(float x, float z) const override {
        return 180.0f + 80.0f * std::sin(x / 260.0f) *
                            std::cos(z / 300.0f) +
               35.0f * std::sin((x + 0.6f * z) / 140.0f) + 0.018f * x;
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

struct Fixture {
    std::shared_ptr<RollingTerrain> terrain;
    std::shared_ptr<EnvironmentalField> environment;
    std::shared_ptr<ClimateField> climate;
    BoundingBox bounds;
};

Fixture makeFixture(float halfExtent) {
    Fixture f;
    f.terrain = std::make_shared<RollingTerrain>();
    f.bounds = BoundingBox(
        glm::vec3(-halfExtent, -128.0f, -halfExtent),
        glm::vec3(halfExtent, 900.0f, halfExtent));
    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.sampleStepMeters = 16.0f;
    envConfig.cacheCapacity = 4096u;
    envConfig.sanitize();
    f.environment = std::make_shared<EnvironmentalField>(
        f.terrain, f.bounds, envConfig, 0.0f);
    ClimateConfig climateConfig;
    climateConfig.enabled = true;
    climateConfig.resolutionMeters = 64.0f;
    applyClimatePreset(ClimatePreset::Temperate, climateConfig);
    climateConfig.enabled = true;
    climateConfig.sanitize();
    f.climate = std::make_shared<ClimateField>(
        f.terrain, f.bounds, 0.0f, climateConfig, nullptr);
    if (f.environment && f.environment->valid() && f.climate &&
        f.climate->valid())
        f.environment->attachClimateField(f.climate);
    return f;
}

EcologicalEvolutionConfig baseConfig(float resolution, float years,
                                     int steps) {
    EcologicalEvolutionConfig c;
    c.enabled = true;
    c.seed = 0xEC014F14u;
    c.preset = EcosystemPreset::TemperateMixedForest;
    c.initialCondition = EcologicalInitialCondition::YoungWoodland;
    c.resolutionMeters = resolution;
    c.simulationYears = years;
    c.timeStepYears = years / static_cast<float>(steps);
    c.maxSteps = steps;
    c.growthRate = 1.0f;
    c.regenerationIntensity = 1.0f;
    c.environmentalStress = 1.0f;
    c.populationDensity = 1.0f;
    c.hierarchicalSimulation = false;
    c.maxOrganisms = 6000;
    c.maxCohorts = 30000;
    c.autoDisturbance = false;
    c.sanitize();
    return c;
}

struct WorldRow {
    std::string name;
    std::string category;
    float halfExtent = 0.0f;
    float resolution = 0.0f;
    float density = 1.0f;
    bool hierarchical = false;
    float years = 0.0f;
    int steps = 0;
    bool success = false;
    double initMs = 0.0;
    double simulateMs = 0.0;
    double snapshotMs = 0.0;
    double serializeMs = 0.0;
    std::size_t memoryBytes = 0;
    std::size_t cells = 0;
    std::size_t organisms = 0;
    std::size_t cohorts = 0;
    std::size_t population = 0;
    float biomassKg = 0.0f;
    float canopy = 0.0f;
    float species = 0.0f;
    float stability = 0.0f;
    std::size_t snapshotTrees = 0;
    bool deterministic = false;
};

WorldRow runWorldRow(const Fixture& fixture, const std::string& category,
                     const std::string& name, EcologicalEvolutionConfig config,
                     float years, int steps) {
    WorldRow row;
    row.category = category;
    row.name = name;
    row.halfExtent = 0.5f * (fixture.bounds.getMax().x -
                             fixture.bounds.getMin().x);
    row.resolution = config.resolutionMeters;
    row.density = config.populationDensity;
    row.hierarchical = config.hierarchicalSimulation;
    row.years = years;
    row.steps = steps;
    std::vector<double> initTimes;
    std::vector<double> simTimes;
    std::string serialized;
    for (int repeat = 0; repeat < 2; ++repeat) {
        EcologicalWorld world;
        const auto initStart = Clock::now();
        row.success = world.initialize(config, fixture.environment);
        initTimes.push_back(msSince(initStart));
        if (!row.success) break;
        const auto simStart = Clock::now();
        const bool simulated = world.simulate();
        simTimes.push_back(msSince(simStart));
        if (!simulated) {
            row.success = false;
            break;
        }
        if (repeat == 0) {
            const auto snapStart = Clock::now();
            const auto snapshot = world.createRenderSnapshot();
            row.snapshotMs = msSince(snapStart);
            const auto serStart = Clock::now();
            serialized = world.serialize();
            row.serializeMs = msSince(serStart);
            row.memoryBytes = world.memoryBytes() +
                              (snapshot ? snapshot->memoryBytes() : 0u);
            row.cells = world.cellCount();
            row.organisms = world.organismCount();
            row.cohorts = world.cohortCount();
            row.population = world.totalPopulation();
            row.snapshotTrees = snapshot ? snapshot->renderTrees().size() : 0u;
            const EcologicalMetrics m = world.computeMetrics();
            row.biomassKg = m.totalBiomassKg;
            row.canopy = m.meanCanopyDensity;
            row.species = m.speciesRichness;
            row.stability = m.stabilityIndicator;
        } else {
            row.deterministic = serialized == world.serialize();
        }
    }
    row.initMs = median(initTimes);
    row.simulateMs = median(simTimes);
    return row;
}

struct QueryRow {
    double sampleNs = 0.0;
    double snapshotTreeNs = 0.0;
    double snapshotGroundNs = 0.0;
    double regionRebuildMs = 0.0;
    double fullRebuildMs = 0.0;
    double checkpointCreateMs = 0.0;
    double checkpointRestoreMs = 0.0;
    std::size_t metricsCacheHits = 0u;
    bool regionMatchesFull = false;
};

QueryRow measureQueries(const Fixture& fixture,
                        const EcologicalEvolutionConfig& config) {
    QueryRow row;
    EcologicalWorld world;
    if (!world.initialize(config, fixture.environment)) return row;
    world.simulate();
    auto snapshot = world.createRenderSnapshot();
    constexpr int kQueries = 4096;
    const glm::vec3 mn = fixture.bounds.getMin();
    const glm::vec3 mx = fixture.bounds.getMax();
    double sink = 0.0;
    const auto sampleStart = Clock::now();
    for (int i = 0; i < kQueries; ++i) {
        const float x = mn.x + (mx.x - mn.x) *
                                   static_cast<float>((i * 37) % 997) / 997.0f;
        const float z = mn.z + (mx.z - mn.z) *
                                   static_cast<float>((i * 53) % 991) / 991.0f;
        EcologicalSample s;
        if (world.sample(x, z, s)) sink += s.totalBiomassKg + s.canopyCoverage;
    }
    row.sampleNs = msSince(sampleStart) * 1.0e6 / kQueries;

    const auto treeStart = Clock::now();
    for (int i = 0; i < kQueries; ++i) {
        const float x = mn.x + (mx.x - mn.x) *
                                   static_cast<float>((i * 41) % 997) / 997.0f;
        const float z = mn.z + (mx.z - mn.z) *
                                   static_cast<float>((i * 59) % 991) / 991.0f;
        EcosystemSpeciesSample s;
        if (snapshot && snapshot->sampleTreeFamily(x, z, i % 3, s))
            sink += s.density + s.scaleMultiplier;
    }
    row.snapshotTreeNs = msSince(treeStart) * 1.0e6 / kQueries;

    const auto groundStart = Clock::now();
    for (int i = 0; i < kQueries; ++i) {
        const float x = mn.x + (mx.x - mn.x) *
                                   static_cast<float>((i * 43) % 997) / 997.0f;
        const float z = mn.z + (mx.z - mn.z) *
                                   static_cast<float>((i * 61) % 991) / 991.0f;
        EcosystemSpeciesSample s;
        if (snapshot && snapshot->sampleGroundCover(x, z, s))
            sink += s.density;
    }
    row.snapshotGroundNs = msSince(groundStart) * 1.0e6 / kQueries;
    (void)sink;

    const std::size_t hitsBefore = world.metricsCacheHits();
    for (int i = 0; i < 16; ++i) {
        const EcologicalMetrics m = world.computeMetrics();
        (void)m.totalBiomassKg;
    }
    row.metricsCacheHits = world.metricsCacheHits() - hitsBefore;

    const float qx0 = 0.25f * mn.x;
    const float qz0 = 0.25f * mn.z;
    const float qx1 = 0.25f * mx.x;
    const float qz1 = 0.25f * mx.z;
    EcologicalWorld reference;
    reference.deserialize(world.serialize(), fixture.environment);
    const auto regionStart = Clock::now();
    world.rebuildRegion(qx0, qz0, qx1, qz1);
    row.regionRebuildMs = msSince(regionStart);
    const auto fullStart = Clock::now();
    reference.rebuildRegion(mn.x, mn.z, mx.x, mx.z);
    row.fullRebuildMs = msSince(fullStart);
    row.regionMatchesFull = world.serialize() == reference.serialize();

    const auto cpStart = Clock::now();
    world.createCheckpoint("bench");
    row.checkpointCreateMs = msSince(cpStart);
    world.step();
    const auto restoreStart = Clock::now();
    world.restoreCheckpoint("bench");
    row.checkpointRestoreMs = msSince(restoreStart);
    return row;
}

std::string jsonEscape(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '"' || c == '\\') out.push_back('\\');
        out.push_back(c);
    }
    return out;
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

    const Fixture small = makeFixture(256.0f);
    const Fixture medium = makeFixture(512.0f);
    const Fixture large = makeFixture(1024.0f);
    std::vector<WorldRow> rows;

    // World size and resolution scaling.
    rows.push_back(runWorldRow(small, "scale", "512m-r64-d8",
                               baseConfig(64.0f, 120.0f, 8), 120.0f, 8));
    rows.push_back(runWorldRow(medium, "scale", "1024m-r64-d8",
                               baseConfig(64.0f, 120.0f, 8), 120.0f, 8));
    rows.push_back(runWorldRow(large, "scale", "2048m-r64-d8",
                               baseConfig(64.0f, 120.0f, 8), 120.0f, 8));
    rows.push_back(runWorldRow(medium, "resolution", "1024m-r32-d8",
                               baseConfig(32.0f, 120.0f, 8), 120.0f, 8));
    rows.push_back(runWorldRow(medium, "resolution", "1024m-r128-d8",
                               baseConfig(128.0f, 120.0f, 8), 120.0f, 8));

    // Population-density scaling.
    for (float density : {0.25f, 0.5f, 1.0f, 2.0f}) {
        EcologicalEvolutionConfig config = baseConfig(64.0f, 120.0f, 8);
        config.populationDensity = density;
        config.sanitize();
        std::ostringstream name;
        name << "1024m-density-" << std::fixed << std::setprecision(2)
             << density;
        rows.push_back(runWorldRow(medium, "density", name.str(), config,
                                   120.0f, 8));
    }

    // Detailed vs hierarchical representation.
    {
        EcologicalEvolutionConfig detailed = baseConfig(64.0f, 120.0f, 8);
        detailed.hierarchicalSimulation = false;
        detailed.sanitize();
        rows.push_back(runWorldRow(medium, "hierarchy", "1024m-detailed",
                                   detailed, 120.0f, 8));
        EcologicalEvolutionConfig hierarchical = detailed;
        hierarchical.hierarchicalSimulation = true;
        hierarchical.detailedRadiusMeters = 256.0f;
        hierarchical.cohortRadiusMeters = 768.0f;
        hierarchical.maxOrganisms = 1500;
        hierarchical.sanitize();
        rows.push_back(runWorldRow(medium, "hierarchy", "1024m-hierarchical",
                                   hierarchical, 120.0f, 8));
    }

    // Initial conditions.
    for (int i = 0; i < static_cast<int>(EcologicalInitialCondition::Count);
         ++i) {
        const auto condition =
            static_cast<EcologicalInitialCondition>(i);
        EcologicalEvolutionConfig config = baseConfig(64.0f, 100.0f, 8);
        config.initialCondition = condition;
        config.sanitize();
        rows.push_back(runWorldRow(small, "initial-condition",
                                   ecologicalInitialConditionKey(condition),
                                   config, 100.0f, 8));
    }

    // World Genesis Stage G integration (Classic and Fibonacci).
    struct GenesisRow {
        std::string algorithm;
        bool success = false;
        double totalMs = 0.0;
        double stageGMs = 0.0;
        std::size_t memoryBytes = 0;
        std::size_t organisms = 0;
        std::size_t cohorts = 0;
        float biomass = 0.0f;
        bool deterministic = false;
    };
    std::vector<GenesisRow> genesisRows;
    for (int algorithmIndex = 0; algorithmIndex < 2; ++algorithmIndex) {
        WorldGenerationConfig config;
        config.genesis.enabled = true;
        config.genesis.seed = 0x51A7F00Du;
        config.genesis.quality = WorldGenerationQuality::Standard;
        config.genesis.worldSizeMeters = 512.0f;
        config.genesis.chunkSizeMeters = 128.0f;
        config.genesis.enabledStages = kAllWorldGenerationStagesMask;
        config.algorithm = algorithmIndex == 0
            ? OpenWorldTerrainAlgorithm::ClassicFbm
            : OpenWorldTerrainAlgorithm::FibonacciCurves;
        config.bounds = BoundingBox(glm::vec3(-256.0f, -128.0f, -256.0f),
                                    glm::vec3(256.0f, 512.0f, 256.0f));
        config.waterLevelMeters = 0.0f;
        config.terrainTileSize = 32.0f;
        config.classicFbm.amplitude = 150.0f;
        config.classicFbm.frequency = 1.0f / 192.0f;
        config.classicFbm.offset = -8.0f;
        config.classicFbm.octaves = 6;
        config.classicFbm.gain = 0.5f;
        config.classicFbm.waterLevel = 0.0f;
        config.classicFbm.flattenOpenFields = true;
        config.classicFbm.flattenTargetOffset = 0.25f;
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
        config.fibonacci.waterLevel = 0.0f;
        config.environment.enabled = true;
        config.environment.sampleStepMeters = 16.0f;
        config.environment.cacheCapacity = 2048u;
        config.climate.enabled = true;
        config.climate.resolutionMeters = 64.0f;
        applyClimatePreset(ClimatePreset::Temperate, config.climate);
        config.climate.enabled = true;
        config.hydrology.enabled = true;
        config.hydrology.resolutionMeters = 32.0f;
        config.erosion.enabled = true;
        config.erosion.resolutionMeters = 32.0f;
        config.erosion.iterations = 1;
        config.surfaceFormation.enabled = true;
        config.surfaceFormation.resolutionMeters = 64.0f;
        config.ecosystem.enabled = true;
        config.ecosystem.resolutionMeters = 64.0f;
        config.ecosystem.simulationYears = 20.0f;
        config.ecosystem.sanitize();
        config.ecologicalEvolution = baseConfig(64.0f, 60.0f, 6);
        config.ecologicalEvolution.maxOrganisms = 600;
        config.ecologicalEvolution.maxCohorts = 3000;
        config.ecologicalEvolution.hierarchicalSimulation = true;
        config.ecologicalEvolution.detailedRadiusMeters = 128.0f;
        config.ecologicalEvolution.cohortRadiusMeters = 256.0f;
        config.ecologicalEvolution.sanitize();
        config.vegetationDensity.enabled = true;
        config.linearFeatures.enabled = true;
        config.sanitize();
        WorldGenerationCoordinator coordinator;
        const auto start = Clock::now();
        WorldGenerationResult result = coordinator.generate(config);
        const double totalMs = msSince(start);
        GenesisRow row;
        row.algorithm = algorithmIndex == 0 ? "classic-fbm" : "fibonacci-curves";
        row.success = result.success && result.data &&
                      result.data->ecologicalWorld &&
                      result.data->ecologicalRenderSnapshot;
        row.totalMs = totalMs;
        if (row.success) {
            const WorldGenerationData& data = *result.data;
            row.memoryBytes = data.memoryBytes();
            row.organisms = data.ecologicalWorld->organismCount();
            row.cohorts = data.ecologicalWorld->cohortCount();
            row.biomass = data.ecologicalWorld->computeMetrics().totalBiomassKg;
            row.deterministic =
                data.ecologicalRenderSnapshot->revision() ==
                    data.ecologicalWorld->stateRevision() &&
                data.ecologicalRenderSnapshot->worldTimeYears() ==
                    data.ecologicalWorld->currentTimeYears();
            for (const auto& stage : data.manifest.stages) {
                (void)stage;
            }
            for (int i = 0; i < static_cast<int>(
                                    kWorldGenerationStageCount);
                 ++i) {
                const auto stage = static_cast<WorldGenerationStage>(i);
                if (stage == WorldGenerationStage::Ecosystems)
                    row.stageGMs =
                        data.manifest.stages[static_cast<std::size_t>(i)]
                            .durationMs;
            }
        }
        genesisRows.push_back(row);
    }

    const QueryRow queries = measureQueries(
        medium, baseConfig(64.0f, 120.0f, 8));

    const std::string cpu = cpuModelName();
    const long rss = peakRssKiB();
    std::cout << "Phase 14 persistent living worlds CPU benchmark\n"
              << "host cpu: " << cpu << "\n"
              << "peak rss: " << rss << " KiB\n";
    for (const WorldRow& row : rows) {
        std::cout << std::left << std::setw(18) << row.category << " "
                  << std::setw(24) << row.name
                  << " init=" << std::fixed << std::setprecision(2)
                  << row.initMs << "ms sim=" << row.simulateMs
                  << "ms cells=" << row.cells
                  << " org=" << row.organisms << " coh=" << row.cohorts
                  << " pop=" << row.population
                  << " mem=" << row.memoryBytes << "B biomass="
                  << row.biomassKg << "kg det=" << row.deterministic
                  << "\n";
    }
    for (const GenesisRow& row : genesisRows) {
        std::cout << "worldgen " << std::setw(18) << row.algorithm
                  << " success=" << row.success << " total=" << row.totalMs
                  << "ms stageG=" << row.stageGMs << "ms mem="
                  << row.memoryBytes << "B org=" << row.organisms
                  << " coh=" << row.cohorts << " biomass=" << row.biomass
                  << "kg det=" << row.deterministic << "\n";
    }
    std::cout << "queries sample=" << queries.sampleNs
              << "ns snapshotTree=" << queries.snapshotTreeNs
              << "ns snapshotGround=" << queries.snapshotGroundNs
              << "ns regionRebuild=" << queries.regionRebuildMs
              << "ms fullRebuild=" << queries.fullRebuildMs
              << "ms checkpointCreate=" << queries.checkpointCreateMs
              << "ms checkpointRestore=" << queries.checkpointRestoreMs
              << "ms cacheHits=" << queries.metricsCacheHits
              << " regionMatchesFull=" << queries.regionMatchesFull << "\n";

    if (!outputDirectory.empty()) {
        std::ofstream out(outputDirectory +
                          "/persistent_living_worlds_benchmark.json");
        out << std::fixed << std::setprecision(4);
        out << "{\n";
        out << "  \"phase\": 14,\n";
        out << "  \"cpu\": \"" << jsonEscape(cpu) << "\",\n";
        out << "  \"peakRssKiB\": " << rss << ",\n";
        out << "  \"rows\": [\n";
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const WorldRow& r = rows[i];
            out << "    {\"category\":\"" << jsonEscape(r.category)
                << "\",\"name\":\"" << jsonEscape(r.name)
                << "\",\"success\":" << (r.success ? "true" : "false")
                << ",\"halfExtent\":" << r.halfExtent
                << ",\"resolution\":" << r.resolution
                << ",\"density\":" << r.density
                << ",\"hierarchical\":" << (r.hierarchical ? "true" : "false")
                << ",\"years\":" << r.years << ",\"steps\":" << r.steps
                << ",\"initMs\":" << r.initMs
                << ",\"simulateMs\":" << r.simulateMs
                << ",\"snapshotMs\":" << r.snapshotMs
                << ",\"serializeMs\":" << r.serializeMs
                << ",\"memoryBytes\":" << r.memoryBytes
                << ",\"cells\":" << r.cells
                << ",\"organisms\":" << r.organisms
                << ",\"cohorts\":" << r.cohorts
                << ",\"population\":" << r.population
                << ",\"snapshotTrees\":" << r.snapshotTrees
                << ",\"biomassKg\":" << r.biomassKg
                << ",\"canopy\":" << r.canopy
                << ",\"species\":" << r.species
                << ",\"stability\":" << r.stability
                << ",\"deterministic\":" << (r.deterministic ? "true" : "false")
                << "}" << (i + 1 < rows.size() ? "," : "") << "\n";
        }
        out << "  ],\n  \"worldGeneration\": [\n";
        for (std::size_t i = 0; i < genesisRows.size(); ++i) {
            const GenesisRow& r = genesisRows[i];
            out << "    {\"algorithm\":\"" << r.algorithm
                << "\",\"success\":" << (r.success ? "true" : "false")
                << ",\"totalMs\":" << r.totalMs
                << ",\"stageGMs\":" << r.stageGMs
                << ",\"memoryBytes\":" << r.memoryBytes
                << ",\"organisms\":" << r.organisms
                << ",\"cohorts\":" << r.cohorts
                << ",\"biomassKg\":" << r.biomass
                << ",\"deterministic\":" << (r.deterministic ? "true" : "false")
                << "}" << (i + 1 < genesisRows.size() ? "," : "") << "\n";
        }
        out << "  ],\n  \"queries\": {"
            << "\"sampleNs\":" << queries.sampleNs
            << ",\"snapshotTreeNs\":" << queries.snapshotTreeNs
            << ",\"snapshotGroundNs\":" << queries.snapshotGroundNs
            << ",\"regionRebuildMs\":" << queries.regionRebuildMs
            << ",\"fullRebuildMs\":" << queries.fullRebuildMs
            << ",\"checkpointCreateMs\":" << queries.checkpointCreateMs
            << ",\"checkpointRestoreMs\":" << queries.checkpointRestoreMs
            << ",\"metricsCacheHits\":" << queries.metricsCacheHits
            << ",\"regionMatchesFull\":"
            << (queries.regionMatchesFull ? "true" : "false") << "}\n";
        out << "}\n";
    }
    return rows.empty() ? 1 : 0;
}
