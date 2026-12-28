// Phase 5 CPU benchmark for terrain-aware hydrology: build time, world-space
// query latency, D8/MFD/depression-mode cost, resolution scaling, memory,
// local terrain-change rebake cost, environmental/geological sampling
// overhead, road/vegetation query overhead and both Open World terrain
// generators (Classic fBM and Fibonacci Curves). No GPU resources are created.
//
// Build/run: scripts/bench_hydrology.sh [--resolution 64]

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
#include <set>
#include <sstream>
#include <string>
#include <sys/resource.h>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/linear/LinearRoutePlanner.hpp"
#include "src/world/linear/LinearRouteRequest.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/vegetation/VegetationDensityConfig.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"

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
    if (n % 2 == 1) return values[n / 2];
    return 0.5 * (values[n / 2 - 1] + values[n / 2]);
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

class RollingTerrain : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        const float r = std::sqrt(x * x + z * z);
        const float basin = -55.0f * std::exp(-r * r / (2.0f * 420.0f * 420.0f));
        return 150.0f + 38.0f * std::sin(x / 260.0f) * std::cos(z / 310.0f) +
               16.0f * std::sin((x + 0.7f * z) / 115.0f) +
               0.025f * x + basin;
    }
};

class ChangedRollingTerrain : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        const float base = base_.getHeightAt(x, z);
        const float dx = x - 120.0f;
        const float dz = z + 80.0f;
        return base + 18.0f * std::exp(-(dx * dx + dz * dz) /
                                       (2.0f * 140.0f * 140.0f));
    }

private:
    RollingTerrain base_;
};

class SyntheticBowl : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        const float r2 = x * x + z * z;
        return 160.0f - 85.0f * std::exp(-r2 / (2.0f * 360.0f * 360.0f));
    }
};

EnvironmentFieldConfig envConfig(std::uint32_t cache = 0u) {
    EnvironmentFieldConfig config;
    config.enabled = true;
    config.seed = 0x5F1B0A21u;
    config.sampleStepMeters = 16.0f;
    config.cacheCapacity = cache;
    config.sanitize();
    return config;
}

HydrologyConfig baseConfig(float resolution) {
    HydrologyConfig config;
    config.enabled = true;
    config.resolutionMeters = resolution;
    config.minChannelContributingAreaMeters2 = 120000.0f;
    config.headwaterThreshold = 0.35f;
    config.sanitize();
    return config;
}

struct BuildMetrics {
    float resolution = 0.0f;
    std::size_t cells = 0;
    double buildMs = 0.0;
    std::size_t memoryBytes = 0;
    std::size_t channelCells = 0;
    std::size_t riverSegments = 0;
    std::size_t lakes = 0;
    std::size_t closedCells = 0;
    std::size_t oceanCells = 0;
    std::size_t watersheds = 0;
};

struct GeneratorMetrics {
    std::string algorithm;
    double baseSurfaceMs = 0.0;
    double envFieldMs = 0.0;
    double hydrologyMs = 0.0;
    std::size_t cells = 0;
    std::size_t channelCells = 0;
    std::size_t riverSegments = 0;
    std::size_t lakes = 0;
    std::size_t closedCells = 0;
    std::size_t oceanCells = 0;
    std::size_t memoryBytes = 0;
    double sampleQueryNs = 0.0;
    double routeCellNs = 0.0;
    double vegetationQueryNs = 0.0;
    double roadImpactMs = 0.0;
    std::size_t roadCrossings = 0;
    double buildMs32 = 0.0;
    double buildMs64 = 0.0;
    double riverLengthMeters = 0.0;
    double lakeAreaSquareMeters = 0.0;
    bool deterministic = true;
};

} // namespace

int main(int argc, char** argv) {
    std::string outputDirectory;
    float openWorldResolution = 32.0f;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--output-dir" && i + 1 < argc) {
            outputDirectory = argv[++i];
        } else if (arg == "--resolution" && i + 1 < argc) {
            openWorldResolution = std::stof(argv[++i]);
        }
    }
    if (!outputDirectory.empty())
        std::filesystem::create_directories(outputDirectory);

    const BoundingBox syntheticBounds(glm::vec3(-1024.0f, -128.0f, -1024.0f),
                                      glm::vec3(1024.0f, 1024.0f, 1024.0f));
    const auto rolling = std::make_shared<RollingTerrain>();

    // ── 1. Synthetic resolution sweep (raw terrain + env field variants) ──
    const std::array<float, 3> resolutions = {16.0f, 32.0f, 64.0f};
    std::vector<BuildMetrics> sweep;
    for (float resolution : resolutions) {
        HydrologyConfig config = baseConfig(resolution);
        HydrologyField field(rolling, nullptr, syntheticBounds, 0.0f, config);
        BuildMetrics m;
        m.resolution = resolution;
        m.cells = field.cellCount();
        m.memoryBytes = field.memoryBytes();
        m.channelCells = field.channelCellCount();
        m.riverSegments = field.rivers().size();
        m.lakes = field.lakes().size();
        m.closedCells = field.closedBasinCellCount();
        m.oceanCells = field.oceanCellCount();
        std::set<std::uint32_t> watershedIds;
        for (std::size_t i = 0; i < field.cellCount(); ++i) {
            HydrologySample s;
            if (field.sampleCell(i, s) && s.watershedId != 0u)
                watershedIds.insert(s.watershedId);
        }
        m.watersheds = watershedIds.size();
        std::vector<double> times;
        for (int repeat = 0; repeat < 3; ++repeat) {
            const auto start = Clock::now();
            HydrologyField rebuilt(rolling, nullptr, syntheticBounds, 0.0f,
                                   config);
            times.push_back(msSince(start));
            (void)rebuilt.valid();
        }
        m.buildMs = median(times);
        sweep.push_back(m);
    }

    // Environmental/geological field integration build overhead.
    EnvironmentFieldConfig envCfg = envConfig(0u);
    auto syntheticEnv = std::make_shared<EnvironmentalField>(
        rolling, syntheticBounds, envCfg, 0.0f);
    HydrologyConfig envHydroConfig = baseConfig(32.0f);
    std::vector<double> envTimes;
    for (int repeat = 0; repeat < 3; ++repeat) {
        const auto start = Clock::now();
        HydrologyField withEnv(rolling, syntheticEnv.get(), syntheticBounds,
                               0.0f, envHydroConfig);
        envTimes.push_back(msSince(start));
        (void)withEnv.cellCount();
    }
    const double buildWithEnvMs = median(envTimes);
    const double buildWithoutEnvMs =
        sweep.size() > 1u ? sweep[1].buildMs : 0.0;

    // ── 2. Flow/depression-mode comparison on synthetic bowl ─────────────
    const auto bowl = std::make_shared<SyntheticBowl>();
    HydrologyConfig preserve = baseConfig(32.0f);
    HydrologyConfig mfd = preserve;
    mfd.flowAlgorithm = HydrologyFlowAlgorithm::Mfd;
    HydrologyConfig fill = preserve;
    fill.depressionMode = HydrologyDepressionMode::FillOnly;
    HydrologyConfig raw = preserve;
    raw.depressionMode = HydrologyDepressionMode::RawSinks;
    auto timeBowl = [&](const HydrologyConfig& config, float* outLakes,
                        float* outClosed) {
        std::vector<double> times;
        HydrologyField field(bowl, nullptr, syntheticBounds, 0.0f, config);
        for (int repeat = 0; repeat < 3; ++repeat) {
            const auto start = Clock::now();
            HydrologyField rebuilt(bowl, nullptr, syntheticBounds, 0.0f,
                                   config);
            times.push_back(msSince(start));
            (void)rebuilt.valid();
        }
        if (outLakes) *outLakes = static_cast<float>(field.lakes().size());
        if (outClosed)
            *outClosed = static_cast<float>(field.closedBasinCellCount());
        return median(times);
    };
    float preserveLakes = 0.0f, preserveClosed = 0.0f;
    float fillLakes = 0.0f, fillClosed = 0.0f;
    float rawLakes = 0.0f, rawClosed = 0.0f;
    const double preserveMs =
        timeBowl(preserve, &preserveLakes, &preserveClosed);
    const double mfdMs = timeBowl(mfd, nullptr, nullptr);
    const double fillMs = timeBowl(fill, &fillLakes, &fillClosed);
    const double rawMs = timeBowl(raw, &rawLakes, &rawClosed);

    // ── 3. Local terrain-change rebuild (full deterministic rebake) ──────
    const auto changedRolling = std::make_shared<ChangedRollingTerrain>();
    HydrologyConfig rebuildConfig = baseConfig(32.0f);
    HydrologyField original(rolling, nullptr, syntheticBounds, 0.0f,
                            rebuildConfig);
    std::vector<double> rebuildTimes;
    for (int repeat = 0; repeat < 3; ++repeat) {
        const auto start = Clock::now();
        HydrologyField changed(changedRolling, nullptr, syntheticBounds,
                               0.0f, rebuildConfig);
        rebuildTimes.push_back(msSince(start));
        (void)changed.cellCount();
    }
    HydrologyField changedField(changedRolling, nullptr, syntheticBounds, 0.0f,
                                rebuildConfig);
    HydrologySample origSample, changedSample;
    original.sample(120.0f, -80.0f, origSample);
    changedField.sample(120.0f, -80.0f, changedSample);

    // ── 4. Query latency (sampling/trace/cache) ──────────────────────────
    HydrologyField queryField(rolling, syntheticEnv.get(), syntheticBounds,
                              0.0f, envHydroConfig);
    constexpr int kQueries = 32768;
    std::vector<glm::vec2> queryPoints;
    queryPoints.reserve(kQueries);
    for (int i = 0; i < kQueries; ++i) {
        const float x = -1000.0f + (static_cast<float>(i % 128) + 0.5f) *
                                      2000.0f / 128.0f;
        const float z = -1000.0f +
                        (static_cast<float>((i / 128) % 256) + 0.5f) *
                            2000.0f / 256.0f;
        queryPoints.emplace_back(x, z);
    }
    volatile double sink = 0.0;
    const auto sampleStart = Clock::now();
    for (const glm::vec2& p : queryPoints) {
        HydrologySample s;
        if (queryField.sample(p.x, p.y, s)) {
            sink += s.flowAccumulation + s.wetlandSuitability +
                    s.hydrologyMoisture + s.waterProximity;
        }
    }
    const double sampleQueryNs = msSince(sampleStart) * 1.0e6 / kQueries;

    // Attach hydrology to an environment field for integrated queries.
    auto integratedEnv = std::make_shared<EnvironmentalField>(
        rolling, syntheticBounds, envConfig(8192u), 0.0f);
    integratedEnv->attachHydrologyField(
        std::make_shared<HydrologyField>(rolling, integratedEnv.get(),
                                         syntheticBounds, 0.0f,
                                         envHydroConfig));
    const auto envQueryStart = Clock::now();
    for (int i = 0; i < 8192; ++i) {
        EnvironmentFieldSample s;
        if (integratedEnv->sample(queryPoints[static_cast<std::size_t>(i)].x,
                                  queryPoints[static_cast<std::size_t>(i)].y,
                                  s)) {
            sink += s.hydrology.flowAccumulation +
                    s.hydrology.wetlandSuitability;
        }
    }
    const double envHydrologyQueryNs = msSince(envQueryStart) * 1.0e6 / 8192.0;
    const auto routeStart = Clock::now();
    LinearRouteRequest routeRequest;
    routeRequest.start = glm::vec2(-800.0f, 0.0f);
    routeRequest.end = glm::vec2(800.0f, 0.0f);
    routeRequest.gridStepMeters = 32.0f;
    routeRequest.hardMaxSlope = 2.0f;
    routeRequest.hardMaxGrade = 1.5f;
    routeRequest.sanitize();
    for (int i = 0; i < 8192; ++i) {
        const glm::vec2& p = queryPoints[static_cast<std::size_t>(i)];
        LinearRouteCellSample cell;
        if (LinearRoutePlanner::evaluateCell(*integratedEnv, p.x, p.y,
                                             routeRequest, cell)) {
            sink += cell.cost;
        }
    }
    const double routeCellNs = msSince(routeStart) * 1.0e6 / 8192.0;
    const auto traceStart = Clock::now();
    std::vector<glm::vec2> trace;
    for (int i = 0; i < 256; ++i) {
        const glm::vec2& p = queryPoints[static_cast<std::size_t>(i * 13)];
        queryField.traceDownstream(p.x, p.y, 1024, trace);
    }
    const double traceNs = msSince(traceStart) * 1.0e6 / 256.0;

    // ── 5. Both Open World generators ────────────────────────────────────
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    const OpenWorldTerrainSettings defaults;
    std::vector<GeneratorMetrics> generators;
    for (int gen = 0; gen < 2; ++gen) {
        GeneratorMetrics g;
        g.algorithm = gen == 0 ? "classic" : "fibonacci";
        std::shared_ptr<HeightFunction> base;
        const auto baseStart = Clock::now();
        if (gen == 0) {
            base = std::make_shared<OpenWorldSurface>(
                OpenWorldTerrainConfig::terrainParameters(), mapBox,
                OpenWorldTerrainConfig::kTileSize);
        } else {
            base = std::make_shared<FibonacciTerrainSurface>(
                OpenWorldTerrainConfig::fibonacciParameters(), mapBox,
                OpenWorldTerrainConfig::kTileSize);
        }
        g.baseSurfaceMs = msSince(baseStart);
        const float waterLevel = gen == 0
                                     ? defaults.classicFbm.waterLevel
                                     : defaults.fibonacci.waterLevel;
        EnvironmentFieldConfig genEnvConfig = envConfig(8192u);
        const auto envStart = Clock::now();
        auto genEnv = std::make_shared<EnvironmentalField>(
            base, mapBox, genEnvConfig, waterLevel);
        g.envFieldMs = msSince(envStart);
        HydrologyConfig genHydroConfig = baseConfig(openWorldResolution);
        const auto hydroStart = Clock::now();
        auto hydro = std::make_shared<HydrologyField>(
            base, genEnv.get(), mapBox, waterLevel, genHydroConfig);
        g.hydrologyMs = msSince(hydroStart);
        if (openWorldResolution <= 32.0f) {
            g.buildMs32 = g.hydrologyMs;
            HydrologyConfig res64 = baseConfig(64.0f);
            const auto t64 = Clock::now();
            HydrologyField field64(base, genEnv.get(), mapBox, waterLevel,
                                   res64);
            g.buildMs64 = msSince(t64);
            (void)field64.valid();
        } else {
            g.buildMs64 = g.hydrologyMs;
            HydrologyConfig res32 = baseConfig(32.0f);
            const auto t32 = Clock::now();
            HydrologyField field32(base, genEnv.get(), mapBox, waterLevel,
                                   res32);
            g.buildMs32 = msSince(t32);
            (void)field32.valid();
        }
        for (const HydrologyRiverSegment& segment : hydro->rivers())
            g.riverLengthMeters += segment.lengthMeters;
        for (const HydrologyLake& lake : hydro->lakes())
            g.lakeAreaSquareMeters += lake.areaSquareMeters;
        g.cells = hydro->cellCount();
        g.channelCells = hydro->channelCellCount();
        g.riverSegments = hydro->rivers().size();
        g.lakes = hydro->lakes().size();
        g.closedCells = hydro->closedBasinCellCount();
        g.oceanCells = hydro->oceanCellCount();
        g.memoryBytes = hydro->memoryBytes();
        genEnv->attachHydrologyField(hydro);
        constexpr int kGenQueries = 4096;
        const auto sStart = Clock::now();
        for (int i = 0; i < kGenQueries; ++i) {
            const float x = -3800.0f + (i % 64) * 118.0f;
            const float z = -3600.0f + ((i / 64) % 64) * 112.0f;
            HydrologySample s;
            if (hydro->sample(x, z, s)) {
                sink += s.flowAccumulation + s.riverWidthMeters +
                        s.wetlandSuitability;
            }
        }
        g.sampleQueryNs = msSince(sStart) * 1.0e6 / kGenQueries;

        const auto rStart = Clock::now();
        for (int i = 0; i < 1024; ++i) {
            const float x = -2400.0f + (i % 32) * 150.0f;
            const float z = -2200.0f + ((i / 32) % 32) * 140.0f;
            LinearRouteCellSample cell;
            if (LinearRoutePlanner::evaluateCell(*genEnv, x, z, routeRequest,
                                                 cell)) {
                sink += cell.cost;
            }
        }
        g.routeCellNs = msSince(rStart) * 1.0e6 / 1024.0;

        VegetationDensityConfig densityConfig;
        densityConfig.enabled = true;
        densityConfig.seed = 0x5EEDBEEFu;
        densityConfig.sanitize();
        auto density = std::make_shared<VegetationDensityField>(
            genEnv, densityConfig, defaultVegetationProfiles());
        const std::size_t profile =
            vegetationProfileIndexById("wetland_sedge");
        const auto vStart = Clock::now();
        for (int i = 0; i < 1024; ++i) {
            const float x = -2000.0f + (i % 32) * 125.0f;
            const float z = -1800.0f + ((i / 32) % 32) * 112.0f;
            VegetationDensitySample sample;
            if (density->sampleProfile(x, z, profile, sample))
                sink += sample.density;
        }
        g.vegetationQueryNs = msSince(vStart) * 1.0e6 / 1024.0;

        // Deterministic repeat signature (same environment/hydrology config).
        auto hydroAgain = std::make_shared<HydrologyField>(
            base, genEnv.get(), mapBox, waterLevel, genHydroConfig);
        bool deterministic = true;
        for (int i = 0; i < 64 && deterministic; ++i) {
            const float x = -3600.0f + (i % 8) * 980.0f;
            const float z = -3100.0f + (i / 8) * 870.0f;
            HydrologySample a, b;
            if (!hydro->sample(x, z, a) || !hydroAgain->sample(x, z, b) ||
                a.flowDirection != b.flowDirection ||
                a.watershedId != b.watershedId ||
                a.lakeId != b.lakeId ||
                std::fabs(a.flowAccumulation - b.flowAccumulation) > 1.0e-2f) {
                deterministic = false;
            }
        }
        g.deterministic = deterministic;

        // Road interaction diagnostics with a synthetic crossing road.
        LinearFeatureConfig roadConfig;
        roadConfig.enabled = true;
        roadConfig.terrainModificationEnabled = false;
        roadConfig.vegetationClearanceEnabled = false;
        LinearFeature road;
        road.id = 9001;
        road.name = "Benchmark Road";
        road.type = LinearFeatureType::SecondaryRoad;
        road.style = defaultLinearFeatureStyle(LinearFeatureType::SecondaryRoad);
        for (const glm::vec2& p : {glm::vec2(-3600.0f, 0.0f),
                                   glm::vec2(-1200.0f, 220.0f),
                                   glm::vec2(1200.0f, -180.0f),
                                   glm::vec2(3600.0f, 60.0f)}) {
            LinearFeatureControlPoint cp;
            cp.position = glm::vec3(p.x, 0.0f, p.y);
            road.controlPoints.push_back(cp);
        }
        road.sanitize();
        roadConfig.features = {road};
        roadConfig.sanitize();
        auto network = LinearFeatureNetwork::build(roadConfig, base, mapBox,
                                                   waterLevel);
        const auto iStart = Clock::now();
        HydrologyRoadImpact impact;
        if (network && network->valid())
            impact = hydro->analyzeLinearFeatures(*network);
        g.roadImpactMs = msSince(iStart);
        g.roadCrossings =
            impact.channelCrossings + impact.lakeCrossings;
        generators.push_back(g);
    }

    const long peakRss = peakRssKiB();
    std::ostringstream json;
    json << std::fixed << std::setprecision(4);
    json << "{\n"
         << "  \"host_cpu\": \"" << cpuModelName() << "\",\n"
         << "  \"peak_rss_kib\": " << peakRss << ",\n"
         << "  \"open_world_resolution_m\":" << openWorldResolution << ",\n"
         << "  \"synthetic_build_with_env_ms\": " << buildWithEnvMs << ",\n"
         << "  \"synthetic_build_without_env_ms\": " << buildWithoutEnvMs
         << ",\n"
         << "  \"bowl_preserve_ms\": " << preserveMs << ",\n"
         << "  \"bowl_preserve_lakes\": " << preserveLakes << ",\n"
         << "  \"bowl_preserve_closed_cells\": " << preserveClosed << ",\n"
         << "  \"bowl_mfd_ms\": " << mfdMs << ",\n"
         << "  \"bowl_fill_ms\": " << fillMs << ",\n"
         << "  \"bowl_fill_lakes\": " << fillLakes << ",\n"
         << "  \"bowl_fill_closed_cells\": " << fillClosed << ",\n"
         << "  \"bowl_raw_ms\": " << rawMs << ",\n"
         << "  \"bowl_raw_lakes\": " << rawLakes << ",\n"
         << "  \"bowl_raw_closed_cells\": " << rawClosed << ",\n"
         << "  \"local_change_rebuild_ms\": " << median(rebuildTimes) << ",\n"
         << "  \"local_change_elevation_delta\": "
         << std::fabs(changedSample.elevationMeters -
                      origSample.elevationMeters)
         << ",\n"
         << "  \"sample_query_ns\": " << sampleQueryNs << ",\n"
         << "  \"env_hydrology_sample_ns\": " << envHydrologyQueryNs << ",\n"
         << "  \"route_cell_query_ns\": " << routeCellNs << ",\n"
         << "  \"trace_downstream_ns\": " << traceNs << ",\n"
         << "  \"resolutions\": [\n";
    for (std::size_t i = 0; i < sweep.size(); ++i) {
        const BuildMetrics& m = sweep[i];
        json << "    {\"resolution_m\": " << m.resolution
             << ", \"cells\": " << m.cells
             << ", \"build_ms\": " << m.buildMs
             << ", \"memory_bytes\": " << m.memoryBytes
             << ", \"channel_cells\": " << m.channelCells
             << ", \"watersheds\": " << m.watersheds
             << ", \"river_segments\": " << m.riverSegments
             << ", \"lakes\": " << m.lakes
             << ", \"closed_cells\": " << m.closedCells
             << ", \"ocean_cells\": " << m.oceanCells << "}"
             << (i + 1 < sweep.size() ? "," : "") << "\n";
    }
    json << "  ],\n  \"generators\": [\n";
    for (std::size_t i = 0; i < generators.size(); ++i) {
        const GeneratorMetrics& g = generators[i];
        json << "    {\"algorithm\": \"" << g.algorithm << "\""
             << ", \"base_surface_ms\": " << g.baseSurfaceMs
             << ", \"env_field_ms\": " << g.envFieldMs
             << ", \"hydrology_ms\": " << g.hydrologyMs
             << ", \"hydrology_ms_32m\": " << g.buildMs32
             << ", \"hydrology_ms_64m\": " << g.buildMs64
             << ", \"river_length_m\": " << g.riverLengthMeters
             << ", \"lake_area_m2\": " << g.lakeAreaSquareMeters
             << ", \"cells\": " << g.cells
             << ", \"channel_cells\": " << g.channelCells
             << ", \"river_segments\": " << g.riverSegments
             << ", \"lakes\": " << g.lakes
             << ", \"closed_cells\": " << g.closedCells
             << ", \"ocean_cells\": " << g.oceanCells
             << ", \"memory_bytes\": " << g.memoryBytes
             << ", \"sample_query_ns\": " << g.sampleQueryNs
             << ", \"route_cell_ns\": " << g.routeCellNs
             << ", \"vegetation_query_ns\": " << g.vegetationQueryNs
             << ", \"road_impact_ms\": " << g.roadImpactMs
             << ", \"road_crossings\": " << g.roadCrossings
             << ", \"deterministic\": "
             << (g.deterministic ? "true" : "false") << "}"
             << (i + 1 < generators.size() ? "," : "") << "\n";
    }
    json << "  ]\n}\n";
    if (!outputDirectory.empty()) {
        std::ofstream out(outputDirectory + "/hydrology_benchmark.json");
        out << json.str();
    }
    std::cout << json.str();
    (void)sink;
    return 0;
}
