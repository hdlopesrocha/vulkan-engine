// Phase 10 CPU benchmark for the deterministic ecosystem / emergent biome
// model: resolution sweep, memory, per-preset cost and ecological summaries,
// query/seasonal/placement lookup latency, incremental rebuild cost, disabled
// parity cost and both Open World terrain generators. No GPU resources.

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
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/climate/ClimateQueryState.hpp"
#include "src/world/climate/ClimateSeason.hpp"
#include "src/world/climate/ClimateWeatherState.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"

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
        return 140.0f + 85.0f * std::sin(x / 280.0f) *
                            std::cos(z / 330.0f) +
               35.0f * std::sin((x + 0.7f * z) / 130.0f) + 0.02f * x;
    }
};

EcosystemConfig baseConfig(EcosystemPreset preset, float resolution) {
    EcosystemConfig config;
    config.enabled = true;
    config.seed = 0x1234ABCDu;
    config.resolutionMeters = resolution;
    applyEcosystemPreset(preset, config);
    config.sanitize();
    return config;
}

std::shared_ptr<EnvironmentalField> buildEnvironment(
    const std::shared_ptr<const HeightFunction>& terrain,
    const BoundingBox& bounds, std::uint32_t seed) {
    EnvironmentFieldConfig config;
    config.enabled = true;
    config.seed = seed;
    config.sampleStepMeters = 16.0f;
    config.cacheCapacity = 8192u;
    config.sanitize();
    return std::make_shared<EnvironmentalField>(terrain, bounds, config,
                                                0.0f);
}

struct FieldMetrics {
    float resolution = 0.0f;
    std::size_t cells = 0;
    std::size_t steps = 0;
    double buildMs = 0.0;
    std::size_t memoryBytes = 0;
    float meanCanopy = 0.0f;
    float meanDiversity = 0.0f;
    float meanCompetition = 0.0f;
    float meanSuccession = 0.0f;
    std::array<float, kEcosystemBiomeCount> biomeCoverage{};
};

struct PresetMetrics {
    std::string preset;
    double buildMs = 0.0;
    std::size_t memoryBytes = 0;
    float meanCanopy = 0.0f;
    float meanDiversity = 0.0f;
    float meanSuccession = 0.0f;
    float meanGrass = 0.0f;
    float meanRoot = 0.0f;
    float meanOrganic = 0.0f;
    int dominantBiome = 0;
    bool deterministic = true;
};

struct GeneratorMetrics {
    std::string algorithm;
    float resolution = 0.0f;
    double surfaceMs = 0.0;
    double environmentMs = 0.0;
    double climateMs = 0.0;
    double ecosystemMs = 0.0;
    std::size_t cells = 0;
    std::size_t memoryBytes = 0;
    float meanCanopy = 0.0f;
    float meanDiversity = 0.0f;
    float meanSuccession = 0.0f;
    int dominantBiome = 0;
    double sampleQueryNs = 0.0;
    double speciesQueryNs = 0.0;
    double treeFamilyQueryNs = 0.0;
    double groundCoverQueryNs = 0.0;
    double seasonalQueryNs = 0.0;
    double incrementalRegionMs = 0.0;
    bool deterministic = true;
};

} // namespace

int main(int argc, char** argv) {
    std::string outputDirectory;
    float openWorldResolution = 128.0f;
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

    const BoundingBox syntheticBounds(
        glm::vec3(-1024.0f, -128.0f, -1024.0f),
        glm::vec3(1024.0f, 1024.0f, 1024.0f));
    const auto rolling = std::make_shared<RollingTerrain>();

    // Shared synthetic environment + climate fixture (same inputs for all
    // resolution and query measurements).
    auto syntheticEnvironment = buildEnvironment(rolling, syntheticBounds,
                                                 0x5F1B0A21u);
    ClimateConfig syntheticClimateConfig;
    syntheticClimateConfig.enabled = true;
    syntheticClimateConfig.seed = 0x1234ABCDu;
    syntheticClimateConfig.resolutionMeters = 32.0f;
    applyClimatePreset(ClimatePreset::Temperate, syntheticClimateConfig);
    syntheticClimateConfig.season = ClimateSeason::Spring;
    syntheticClimateConfig.sanitize();
    auto syntheticClimate = std::make_shared<ClimateField>(
        rolling, syntheticBounds, 0.0f, syntheticClimateConfig, nullptr);
    syntheticEnvironment->attachClimateField(syntheticClimate);

    // ── 1. Resolution sweep ──
    const std::array<float, 4> resolutions = {16.0f, 32.0f, 64.0f, 128.0f};
    std::vector<FieldMetrics> sweep;
    for (float resolution : resolutions) {
        const EcosystemConfig config =
            baseConfig(EcosystemPreset::TemperateMixedForest, resolution);
        std::vector<double> times;
        for (int repeat = 0; repeat < 3; ++repeat) {
            const auto start = Clock::now();
            EcosystemField field(syntheticEnvironment, config);
            times.push_back(msSince(start));
            (void)field.valid();
        }
        EcosystemField field(syntheticEnvironment, config);
        FieldMetrics m;
        m.resolution = resolution;
        m.cells = field.cellCount();
        m.steps = field.simulationSteps();
        m.buildMs = median(times);
        m.memoryBytes = field.memoryBytes();
        m.meanCanopy = field.meanCanopyCoverage();
        m.meanDiversity = field.meanSpeciesDiversity();
        m.meanCompetition = field.meanCompetitionPressure();
        m.meanSuccession = field.meanSuccessionProgress();
        m.biomeCoverage = field.biomeCoverage();
        sweep.push_back(m);
    }

    // ── 2. Query latencies (no seasonal rebake) ──
    const EcosystemConfig queryConfig =
        baseConfig(EcosystemPreset::TemperateMixedForest, 32.0f);
    EcosystemField queryField(syntheticEnvironment, queryConfig);
    double sink = 0.0;
    constexpr int kQueries = 4096;
    const auto qStart = Clock::now();
    for (int i = 0; i < kQueries; ++i) {
        const float x = -900.0f + (i % 64) * 28.0f;
        const float z = -860.0f + ((i / 64) % 64) * 27.0f;
        EcosystemSample s;
        if (queryField.sample(x, z, s)) {
            sink += s.canopyCoverage + s.soilMoisture + s.rootCohesion +
                    s.leafLitterCoverage;
        }
    }
    const double sampleQueryNs = msSince(qStart) * 1.0e6 / kQueries;

    const auto speciesStart = Clock::now();
    const std::size_t oakIndex = ecosystemSpeciesIndexById(
        "temperate_broadleaf_oak");
    for (int i = 0; i < kQueries; ++i) {
        const float x = -900.0f + (i % 64) * 28.0f;
        const float z = -860.0f + ((i / 64) % 64) * 27.0f;
        EcosystemSpeciesSample s;
        if (queryField.sampleSpecies(x, z, oakIndex, s)) {
            sink += s.nicheSuitability + s.density;
        }
    }
    const double speciesQueryNs = msSince(speciesStart) * 1.0e6 / kQueries;

    const auto treeStart = Clock::now();
    for (int i = 0; i < kQueries; ++i) {
        const float x = -900.0f + (i % 64) * 28.0f;
        const float z = -860.0f + ((i / 64) % 64) * 27.0f;
        EcosystemSpeciesSample s;
        if (queryField.sampleTreeFamily(x, z, i % 3, s)) {
            sink += s.placementMultiplier + s.scaleMultiplier;
        }
    }
    const double treeFamilyQueryNs = msSince(treeStart) * 1.0e6 / kQueries;

    const auto groundStart = Clock::now();
    for (int i = 0; i < kQueries; ++i) {
        const float x = -900.0f + (i % 64) * 28.0f;
        const float z = -860.0f + ((i / 64) % 64) * 27.0f;
        EcosystemSpeciesSample s;
        if (queryField.sampleGroundCover(x, z, s)) {
            sink += s.density + s.placementMultiplier;
        }
    }
    const double groundCoverQueryNs =
        msSince(groundStart) * 1.0e6 / kQueries;

    const std::size_t memoryBeforeSeasonal = queryField.memoryBytes();
    const auto seasonalStart = Clock::now();
    for (int i = 0; i < kQueries; ++i) {
        ClimateQueryState q = queryField.baseQuery();
        q.seasonPosition = static_cast<float>(i % 400) * 0.01f;
        q.weatherState = static_cast<ClimateWeatherState>(
            i % static_cast<int>(ClimateWeatherState::Count));
        EcosystemSample s;
        if (queryField.sample(-900.0f + (i % 64) * 28.0f,
                              -860.0f + ((i / 64) % 64) * 27.0f, q, s)) {
            sink += s.seasonalFactor + s.deciduousLeafLoss +
                    s.seasonalFoliageTint.x;
        }
    }
    const double seasonalQueryNs =
        msSince(seasonalStart) * 1.0e6 / kQueries;
    const bool seasonalNoRebake =
        queryField.memoryBytes() == memoryBeforeSeasonal;

    // ── 3. Incremental region rebuild cost ──
    const auto rebuildStart = Clock::now();
    const bool rebuildOk = queryField.rebuildRegion(-256.0f, -256.0f,
                                                    256.0f, 256.0f);
    const double incrementalRegionMs = msSince(rebuildStart);
    sink += rebuildOk ? 1.0 : 0.0;

    // ── 4. Disabled-field cost ──
    EcosystemConfig disabledConfig;
    disabledConfig.sanitize();
    std::vector<double> disabledTimes;
    for (int repeat = 0; repeat < 32; ++repeat) {
        const auto start = Clock::now();
        EcosystemField field(syntheticEnvironment, disabledConfig);
        disabledTimes.push_back(msSince(start));
        (void)field.valid();
    }
    EcosystemField disabledField(syntheticEnvironment, disabledConfig);
    const double disabledMs = median(disabledTimes);
    const bool disabledValid = disabledField.valid();

    // ── 5. Preset sweep ──
    std::vector<PresetMetrics> presets;
    for (int p = 0; p < kEcosystemPresetCount; ++p) {
        const EcosystemPreset preset = static_cast<EcosystemPreset>(p);
        const EcosystemConfig config = baseConfig(preset, 32.0f);
        std::vector<double> times;
        for (int repeat = 0; repeat < 2; ++repeat) {
            const auto start = Clock::now();
            EcosystemField field(syntheticEnvironment, config);
            times.push_back(msSince(start));
            (void)field.valid();
        }
        EcosystemField field(syntheticEnvironment, config);
        EcosystemField again(syntheticEnvironment, config);
        PresetMetrics m;
        m.preset = ecosystemPresetName(preset);
        m.buildMs = median(times);
        m.memoryBytes = field.memoryBytes();
        m.meanCanopy = field.meanCanopyCoverage();
        m.meanDiversity = field.meanSpeciesDiversity();
        m.meanSuccession = field.meanSuccessionProgress();
        double grass = 0.0, root = 0.0, organic = 0.0;
        int samples = 0;
        for (int i = 0; i < 64; ++i) {
            const float x = -900.0f + (i % 8) * 240.0f;
            const float z = -900.0f + (i / 8) * 240.0f;
            EcosystemSample a, b;
            if (field.sample(x, z, a) && again.sample(x, z, b)) {
                grass += a.grassCoverage;
                root += a.rootCohesion;
                organic += a.organicSoil;
                ++samples;
                if (std::fabs(a.canopyCoverage - b.canopyCoverage) > 1.0e-6f ||
                    std::fabs(a.rootCohesion - b.rootCohesion) > 1.0e-6f ||
                    std::fabs(a.successionProgress - b.successionProgress) >
                        1.0e-6f) {
                    m.deterministic = false;
                }
            }
        }
        if (samples > 0) {
            m.meanGrass = static_cast<float>(grass / samples);
            m.meanRoot = static_cast<float>(root / samples);
            m.meanOrganic = static_cast<float>(organic / samples);
        }
        const auto coverage = field.biomeCoverage();
        m.dominantBiome = static_cast<int>(std::max_element(
            coverage.begin(), coverage.end()) - coverage.begin());
        presets.push_back(m);
    }

    // ── 6. Both Open World terrain generators ──
    const OpenWorldTerrainSettings defaults;
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    std::vector<GeneratorMetrics> generators;
    for (int pass = 0; pass < 2; ++pass) {
        const bool fibonacci = pass == 1;
        GeneratorMetrics g;
        g.algorithm = fibonacci ? "fibonacci" : "classic";
        g.resolution = openWorldResolution;
        const float waterLevel =
            fibonacci ? defaults.fibonacci.waterLevel
                      : defaults.classicFbm.waterLevel;
        const auto surfaceStart = Clock::now();
        std::shared_ptr<const HeightFunction> surface;
        if (fibonacci) {
            surface = std::make_shared<FibonacciTerrainSurface>(
                OpenWorldTerrainConfig::fibonacciParameters(), mapBox,
                OpenWorldTerrainConfig::kTileSize);
        } else {
            surface = std::make_shared<OpenWorldSurface>(
                OpenWorldTerrainConfig::terrainParameters(), mapBox,
                OpenWorldTerrainConfig::kTileSize);
        }
        g.surfaceMs = msSince(surfaceStart);

        const auto envStart = Clock::now();
        EnvironmentFieldConfig envConfig;
        envConfig.enabled = true;
        envConfig.seed = 0x5F1B0A21u;
        envConfig.sampleStepMeters = 16.0f;
        envConfig.cacheCapacity = 8192u;
        envConfig.sanitize();
        auto environment = std::make_shared<EnvironmentalField>(
            surface, mapBox, envConfig, waterLevel);
        g.environmentMs = msSince(envStart);

        ClimateConfig climateConfig;
        climateConfig.enabled = true;
        climateConfig.seed = 0x1234ABCDu;
        climateConfig.resolutionMeters = 64.0f;
        applyClimatePreset(ClimatePreset::Temperate, climateConfig);
        climateConfig.season = ClimateSeason::Spring;
        climateConfig.weatherState = ClimateWeatherState::Clear;
        climateConfig.sanitize();
        const auto climateStart = Clock::now();
        auto climate = std::make_shared<ClimateField>(
            surface, mapBox, waterLevel, climateConfig, nullptr);
        g.climateMs = msSince(climateStart);
        if (climate && climate->valid())
            environment->attachClimateField(climate);

        EcosystemConfig ecoConfig = baseConfig(
            EcosystemPreset::TemperateMixedForest, openWorldResolution);
        const auto ecoStart = Clock::now();
        EcosystemField ecosystem(environment, ecoConfig);
        g.ecosystemMs = msSince(ecoStart);
        g.cells = ecosystem.cellCount();
        g.memoryBytes = ecosystem.memoryBytes();
        g.meanCanopy = ecosystem.meanCanopyCoverage();
        g.meanDiversity = ecosystem.meanSpeciesDiversity();
        g.meanSuccession = ecosystem.meanSuccessionProgress();
        const auto coverage = ecosystem.biomeCoverage();
        g.dominantBiome = static_cast<int>(std::max_element(
            coverage.begin(), coverage.end()) - coverage.begin());

        const auto qs = Clock::now();
        constexpr int kGenQueries = 4096;
        for (int i = 0; i < kGenQueries; ++i) {
            const float x = -3800.0f + (i % 64) * 118.0f;
            const float z = -3600.0f + ((i / 64) % 64) * 112.0f;
            EcosystemSample s;
            if (ecosystem.sample(x, z, s)) {
                sink += s.canopyCoverage + s.grassCoverage + s.rootCohesion;
            }
        }
        g.sampleQueryNs = msSince(qs) * 1.0e6 / kGenQueries;

        const auto sps = Clock::now();
        constexpr int kSpeciesQueries = 2048;
        for (int i = 0; i < kSpeciesQueries; ++i) {
            EcosystemSpeciesSample s;
            if (ecosystem.sampleSpecies(-3000.0f + (i % 64) * 90.0f,
                                        -2800.0f + (i / 64) * 80.0f,
                                        oakIndex, s)) {
                sink += s.nicheSuitability + s.density;
            }
        }
        g.speciesQueryNs = msSince(sps) * 1.0e6 / kSpeciesQueries;

        const auto tfq = Clock::now();
        for (int i = 0; i < kSpeciesQueries; ++i) {
            EcosystemSpeciesSample s;
            if (ecosystem.sampleTreeFamily(-3000.0f + (i % 64) * 90.0f,
                                           -2800.0f + (i / 64) * 80.0f,
                                           i % 3, s)) {
                sink += s.placementMultiplier + s.scaleMultiplier;
            }
        }
        g.treeFamilyQueryNs = msSince(tfq) * 1.0e6 / kSpeciesQueries;

        const auto gcq = Clock::now();
        for (int i = 0; i < kSpeciesQueries; ++i) {
            EcosystemSpeciesSample s;
            if (ecosystem.sampleGroundCover(-3000.0f + (i % 64) * 90.0f,
                                            -2800.0f + (i / 64) * 80.0f,
                                            s)) {
                sink += s.density + s.placementMultiplier;
            }
        }
        g.groundCoverQueryNs = msSince(gcq) * 1.0e6 / kSpeciesQueries;

        const auto ssq = Clock::now();
        for (int i = 0; i < kSpeciesQueries; ++i) {
            ClimateQueryState q = ecosystem.baseQuery();
            q.seasonPosition = static_cast<float>(i % 400) * 0.01f;
            q.weatherState = static_cast<ClimateWeatherState>(
                i % static_cast<int>(ClimateWeatherState::Count));
            EcosystemSample s;
            if (ecosystem.sample(-3000.0f + (i % 64) * 90.0f,
                                 -2800.0f + (i / 64) * 80.0f, q, s)) {
                sink += s.seasonalFactor + s.deciduousLeafLoss;
            }
        }
        g.seasonalQueryNs = msSince(ssq) * 1.0e6 / kSpeciesQueries;

        const auto rs = Clock::now();
        const bool regionOk = ecosystem.rebuildRegion(-512.0f, -512.0f,
                                                      512.0f, 512.0f);
        g.incrementalRegionMs = msSince(rs);
        sink += regionOk ? 1.0 : 0.0;

        EcosystemField again(environment, ecoConfig);
        bool deterministic = true;
        for (int i = 0; i < 64 && deterministic; ++i) {
            const float x = -3600.0f + (i % 8) * 980.0f;
            const float z = -3100.0f + (i / 8) * 870.0f;
            EcosystemSample a, b;
            if (!ecosystem.sample(x, z, a) || !again.sample(x, z, b) ||
                std::fabs(a.canopyCoverage - b.canopyCoverage) > 1.0e-6f ||
                std::fabs(a.rootCohesion - b.rootCohesion) > 1.0e-6f ||
                std::fabs(a.successionProgress - b.successionProgress) >
                    1.0e-6f) {
                deterministic = false;
            }
        }
        g.deterministic = deterministic;
        generators.push_back(g);
    }

    const long peakRss = peakRssKiB();
    std::ostringstream json;
    json << std::fixed << std::setprecision(4);
    json << "{\n"
         << "  \"host_cpu\": \"" << cpuModelName() << "\",\n"
         << "  \"peak_rss_kib\": " << peakRss << ",\n"
         << "  \"open_world_resolution_m\": " << openWorldResolution << ",\n"
         << "  \"synthetic_sample_query_ns\": " << sampleQueryNs << ",\n"
         << "  \"synthetic_species_query_ns\": " << speciesQueryNs << ",\n"
         << "  \"synthetic_tree_family_query_ns\": " << treeFamilyQueryNs
         << ",\n"
         << "  \"synthetic_ground_cover_query_ns\": " << groundCoverQueryNs
         << ",\n"
         << "  \"synthetic_seasonal_query_ns\": " << seasonalQueryNs << ",\n"
         << "  \"seasonal_query_no_rebake\": "
         << (seasonalNoRebake ? "true" : "false") << ",\n"
         << "  \"incremental_region_rebuild_ms\": " << incrementalRegionMs
         << ",\n"
         << "  \"disabled_field_build_ms\": " << disabledMs << ",\n"
         << "  \"disabled_field_valid\": "
         << (disabledValid ? "true" : "false") << ",\n"
         << "  \"resolutions\": [\n";
    for (std::size_t i = 0; i < sweep.size(); ++i) {
        const FieldMetrics& m = sweep[i];
        json << "    {\"resolution_m\": " << m.resolution
             << ", \"cells\": " << m.cells
             << ", \"simulation_steps\": " << m.steps
             << ", \"build_ms\": " << m.buildMs
             << ", \"memory_bytes\": " << m.memoryBytes
             << ", \"mean_canopy\": " << m.meanCanopy
             << ", \"mean_diversity\": " << m.meanDiversity
             << ", \"mean_competition\": " << m.meanCompetition
             << ", \"mean_succession\": " << m.meanSuccession << "}"
             << (i + 1 < sweep.size() ? "," : "") << "\n";
    }
    json << "  ],\n  \"presets\": [\n";
    for (std::size_t i = 0; i < presets.size(); ++i) {
        const PresetMetrics& m = presets[i];
        json << "    {\"preset\": \"" << m.preset << "\""
             << ", \"build_ms\": " << m.buildMs
             << ", \"memory_bytes\": " << m.memoryBytes
             << ", \"mean_canopy\": " << m.meanCanopy
             << ", \"mean_diversity\": " << m.meanDiversity
             << ", \"mean_succession\": " << m.meanSuccession
             << ", \"mean_grass\": " << m.meanGrass
             << ", \"mean_root\": " << m.meanRoot
             << ", \"mean_organic\": " << m.meanOrganic
             << ", \"dominant_biome\": \""
             << ecosystemBiomeName(
                    static_cast<EcosystemBiome>(m.dominantBiome))
             << "\""
             << ", \"deterministic\": "
             << (m.deterministic ? "true" : "false") << "}"
             << (i + 1 < presets.size() ? "," : "") << "\n";
    }
    json << "  ],\n  \"generators\": [\n";
    for (std::size_t i = 0; i < generators.size(); ++i) {
        const GeneratorMetrics& g = generators[i];
        json << "    {\"algorithm\": \"" << g.algorithm << "\""
             << ", \"resolution_m\": " << g.resolution
             << ", \"surface_ms\": " << g.surfaceMs
             << ", \"environment_ms\": " << g.environmentMs
             << ", \"climate_ms\": " << g.climateMs
             << ", \"ecosystem_ms\": " << g.ecosystemMs
             << ", \"cells\": " << g.cells
             << ", \"memory_bytes\": " << g.memoryBytes
             << ", \"mean_canopy\": " << g.meanCanopy
             << ", \"mean_diversity\": " << g.meanDiversity
             << ", \"mean_succession\": " << g.meanSuccession
             << ", \"dominant_biome\": \""
             << ecosystemBiomeName(
                    static_cast<EcosystemBiome>(g.dominantBiome))
             << "\""
             << ", \"sample_query_ns\": " << g.sampleQueryNs
             << ", \"species_query_ns\": " << g.speciesQueryNs
             << ", \"tree_family_query_ns\": " << g.treeFamilyQueryNs
             << ", \"ground_cover_query_ns\": " << g.groundCoverQueryNs
             << ", \"seasonal_query_ns\": " << g.seasonalQueryNs
             << ", \"incremental_region_ms\": " << g.incrementalRegionMs
             << ", \"deterministic\": "
             << (g.deterministic ? "true" : "false") << "}"
             << (i + 1 < generators.size() ? "," : "") << "\n";
    }
    json << "  ]\n}\n";
    if (!outputDirectory.empty()) {
        std::ofstream out(outputDirectory + "/ecosystem_benchmark.json");
        out << json.str();
    }
    std::cout << json.str();
    (void)sink;
    return 0;
}
