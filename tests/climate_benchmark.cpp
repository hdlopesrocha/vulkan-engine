// Phase 8 CPU benchmark for the spatial climate/weather/seasonal model:
// field bake resolution sweep, memory, sample/render/runoff query latency,
// no-rebake season/weather update cost, hydrology input overhead, vegetation
// query overhead and both Open World terrain generators. No GPU resources.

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
#include "src/world/climate/ClimateRenderSettings.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/climate/ClimateWeatherState.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologyRunoffInput.hpp"
#include "src/world/hydrology/HydrologySample.hpp"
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
        return 140.0f + 85.0f * std::sin(x / 280.0f) *
                            std::cos(z / 330.0f) +
               35.0f * std::sin((x + 0.7f * z) / 130.0f) + 0.02f * x;
    }
};

ClimateConfig baseConfig(ClimatePreset preset, float resolution) {
    ClimateConfig config;
    config.enabled = true;
    config.seed = 0x1234ABCDu;
    config.resolutionMeters = resolution;
    applyClimatePreset(preset, config);
    config.sanitize();
    return config;
}

struct ClimateMetrics {
    float resolution = 0.0f;
    std::size_t cells = 0;
    double buildMs = 0.0;
    std::size_t memoryBytes = 0;
    float meanTemperatureC = 0.0f;
    float meanPrecipitationMmPerYear = 0.0f;
    float meanRainShadow = 0.0f;
    float meanSnowlineMeters = 0.0f;
};

struct GeneratorMetrics {
    std::string algorithm;
    float resolution = 0.0f;
    double surfaceMs = 0.0;
    double climateMs = 0.0;
    std::size_t cells = 0;
    std::size_t memoryBytes = 0;
    float meanTemperatureC = 0.0f;
    float meanPrecipitationMmPerYear = 0.0f;
    float meanRainShadow = 0.0f;
    float meanSnowlineMeters = 0.0f;
    double sampleQueryNs = 0.0;
    double seasonalQueryNs = 0.0;
    double renderSettingsNs = 0.0;
    double runoffGridMs = 0.0;
    bool deterministic = true;
};

} // namespace

int main(int argc, char** argv) {
    std::string outputDirectory;
    float openWorldResolution = 64.0f;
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

    // ── 1. Synthetic resolution sweep ──
    const std::array<float, 4> resolutions = {16.0f, 32.0f, 64.0f, 128.0f};
    std::vector<ClimateMetrics> sweep;
    for (float resolution : resolutions) {
        const ClimateConfig config = baseConfig(ClimatePreset::Alpine,
                                                resolution);
        ClimateField field(rolling, syntheticBounds, 0.0f, config);
        ClimateMetrics m;
        m.resolution = resolution;
        m.cells = field.cellCount();
        m.memoryBytes = field.memoryBytes();
        m.meanTemperatureC = field.meanTemperatureC();
        m.meanPrecipitationMmPerYear = field.meanPrecipitationMmPerYear();
        m.meanRainShadow = field.meanRainShadow();
        m.meanSnowlineMeters = field.meanSnowlineMeters();
        std::vector<double> times;
        for (int repeat = 0; repeat < 3; ++repeat) {
            const auto start = Clock::now();
            ClimateField rebuilt(rolling, syntheticBounds, 0.0f, config);
            times.push_back(msSince(start));
            (void)rebuilt.valid();
        }
        m.buildMs = median(times);
        sweep.push_back(m);
    }

    const ClimateConfig base = baseConfig(ClimatePreset::Alpine, 32.0f);
    ClimateField field(rolling, syntheticBounds, 0.0f, base);
    double sink = 0.0;
    constexpr int kQueries = 4096;
    const auto qStart = Clock::now();
    for (int i = 0; i < kQueries; ++i) {
        const float x = -900.0f + (i % 64) * 28.0f;
        const float z = -860.0f + ((i / 64) % 64) * 27.0f;
        ClimateSample s;
        if (field.sample(x, z, s)) {
            sink += s.temperatureC + s.precipitationMmPerYear +
                    s.snowCoverage + s.moistureAvailability;
        }
    }
    const double sampleQueryNs = msSince(qStart) * 1.0e6 / kQueries;

    const auto renderStart = Clock::now();
    for (int i = 0; i < 128; ++i) {
        ClimateQueryState q = field.queryFromConfig();
        q.seasonPosition = static_cast<float>(i % 4);
        q.weatherState = static_cast<ClimateWeatherState>(
            i % static_cast<int>(ClimateWeatherState::Count));
        const ClimateRenderSettings rs = field.renderSettings(q);
        sink += rs.meanTemperatureC + rs.ambientWetness;
    }
    const double renderSettingsNs = msSince(renderStart) * 1.0e6 / 128.0;

    const auto seasonStart = Clock::now();
    for (int i = 0; i < kQueries; ++i) {
        ClimateQueryState q = field.queryFromConfig();
        q.seasonPosition = static_cast<float>(i % 400) * 0.01f;
        q.weatherState = static_cast<ClimateWeatherState>(
            i % static_cast<int>(ClimateWeatherState::Count));
        ClimateSample s;
        if (field.sample(-200.0f + (i % 32) * 12.0f,
                         -180.0f + (i / 32) * 9.0f, q, s)) {
            sink += s.temperatureC + s.snowCoverage;
        }
    }
    const double seasonalQueryNs = msSince(seasonStart) * 1.0e6 / kQueries;

    HydrologyRunoffInput runoff;
    const int runoffCols = 33;
    const int runoffRows = 33;
    const auto runoffStart = Clock::now();
    bool runoffOk = field.buildHydrologyRunoffInput(
        runoffCols, runoffRows, 64.0f, glm::vec2(-1024.0f, -1024.0f),
        field.queryFromConfig(), runoff);
    const double runoffGridMs = msSince(runoffStart);
    sink += runoffOk ? runoff.rainRunoff.size() : 0u;

    // ── 2. Hydrology integration overhead on 1024 m rolling terrain ──
    const BoundingBox hydroBounds(
        glm::vec3(-512.0f, -128.0f, -512.0f),
        glm::vec3(512.0f, 1024.0f, 512.0f));
    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.seed = 0x5F1B0A21u;
    envConfig.sampleStepMeters = 16.0f;
    envConfig.cacheCapacity = 0u;
    envConfig.sanitize();
    auto envField = std::make_shared<EnvironmentalField>(
        rolling, hydroBounds, envConfig, 0.0f);
    HydrologyConfig hydroConfig;
    hydroConfig.enabled = true;
    hydroConfig.resolutionMeters = 32.0f;
    hydroConfig.minChannelContributingAreaMeters2 = 80000.0f;
    hydroConfig.sanitize();
    ClimateConfig hydroClimateConfig = baseConfig(ClimatePreset::Temperate,
                                                  32.0f);
    hydroClimateConfig.season = ClimateSeason::Spring;
    hydroClimateConfig.weatherState = ClimateWeatherState::Rain;
    hydroClimateConfig.hydrologyInfluence = 0.80f;
    hydroClimateConfig.sanitize();
    ClimateField hydroClimate(rolling, hydroBounds, 0.0f,
                              hydroClimateConfig);
    const int hydroCols = static_cast<int>(
        std::ceil((hydroBounds.getMax().x - hydroBounds.getMin().x) /
                  hydroConfig.resolutionMeters)) + 1;
    const int hydroRows = static_cast<int>(
        std::ceil((hydroBounds.getMax().z - hydroBounds.getMin().z) /
                  hydroConfig.resolutionMeters)) + 1;
    HydrologyRunoffInput hydroRunoff;
    hydroClimate.buildHydrologyRunoffInput(
        hydroCols, hydroRows, hydroConfig.resolutionMeters,
        glm::vec2(hydroBounds.getMin().x, hydroBounds.getMin().z),
        hydroClimate.queryFromConfig(), hydroRunoff);
    std::vector<double> hydroBaseTimes;
    std::vector<double> hydroClimateTimes;
    for (int repeat = 0; repeat < 3; ++repeat) {
        auto start = Clock::now();
        HydrologyField h(rolling, envField.get(), hydroBounds, 0.0f,
                         hydroConfig, nullptr);
        hydroBaseTimes.push_back(msSince(start));
        (void)h.valid();
        start = Clock::now();
        HydrologyField hc(rolling, envField.get(), hydroBounds, 0.0f,
                          hydroConfig, &hydroRunoff);
        hydroClimateTimes.push_back(msSince(start));
        (void)hc.valid();
    }
    HydrologyField hydroBase(rolling, envField.get(), hydroBounds, 0.0f,
                             hydroConfig, nullptr);
    HydrologyField hydroWithClimate(rolling, envField.get(), hydroBounds, 0.0f,
                                    hydroConfig, &hydroRunoff);
    double baseRunoffSum = 0.0;
    double climateRunoffSum = 0.0;
    int runoffSamples = 0;
    for (int r = -3; r <= 3; ++r) {
        for (int c = -3; c <= 3; ++c) {
            HydrologySample a, b;
            if (hydroBase.sample(c * 110.0f, r * 90.0f, a) &&
                hydroWithClimate.sample(c * 110.0f, r * 90.0f, b)) {
                baseRunoffSum += a.runoffPotential;
                climateRunoffSum += b.runoffPotential;
                ++runoffSamples;
            }
        }
    }
    const double hydrologyBaseMs = median(hydroBaseTimes);
    const double hydrologyClimateMs = median(hydroClimateTimes);

    // ── 3. Vegetation query overhead with/without climate ──
    auto envNoClimate = std::make_shared<EnvironmentalField>(
        rolling, hydroBounds, envConfig, 0.0f);
    auto envWithClimate = std::make_shared<EnvironmentalField>(
        rolling, hydroBounds, envConfig, 0.0f);
    envWithClimate->attachClimateField(
        std::make_shared<ClimateField>(rolling, hydroBounds, 0.0f,
                                       hydroClimateConfig));
    VegetationDensityConfig vegConfig;
    vegConfig.enabled = true;
    vegConfig.seed = 0x5EEDBEEFu;
    vegConfig.sanitize();
    auto vegBase = std::make_shared<VegetationDensityField>(
        envNoClimate, vegConfig, defaultVegetationProfiles());
    auto vegClimate = std::make_shared<VegetationDensityField>(
        envWithClimate, vegConfig, defaultVegetationProfiles());
    constexpr int kVegQueries = 1024;
    auto vStart = Clock::now();
    for (int i = 0; i < kVegQueries; ++i) {
        VegetationDensitySample s;
        if (vegBase->sampleProfile(-400.0f + (i % 32) * 24.0f,
                                   -360.0f + (i / 32) * 20.0f,
                                   0, s)) {
            sink += s.density;
        }
    }
    const double vegBaseNs = msSince(vStart) * 1.0e6 / kVegQueries;
    vStart = Clock::now();
    for (int i = 0; i < kVegQueries; ++i) {
        VegetationDensitySample s;
        if (vegClimate->sampleProfile(-400.0f + (i % 32) * 24.0f,
                                      -360.0f + (i / 32) * 20.0f,
                                      0, s)) {
            sink += s.density;
        }
    }
    const double vegClimateNs = msSince(vStart) * 1.0e6 / kVegQueries;

    // ── 4. Both Open World terrain generators ──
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
        const auto surfStart = Clock::now();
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
        g.surfaceMs = msSince(surfStart);
        ClimateConfig genConfig = baseConfig(ClimatePreset::Alpine,
                                             openWorldResolution);
        genConfig.season = ClimateSeason::Winter;
        genConfig.weatherState = ClimateWeatherState::Overcast;
        genConfig.sanitize();
        const auto climateStart = Clock::now();
        auto climate = std::make_shared<ClimateField>(
            surface, mapBox, waterLevel, genConfig, nullptr);
        g.climateMs = msSince(climateStart);
        g.cells = climate->cellCount();
        g.memoryBytes = climate->memoryBytes();
        g.meanTemperatureC = climate->meanTemperatureC();
        g.meanPrecipitationMmPerYear = climate->meanPrecipitationMmPerYear();
        g.meanRainShadow = climate->meanRainShadow();
        g.meanSnowlineMeters = climate->meanSnowlineMeters();
        const auto qs = Clock::now();
        constexpr int kGenQueries = 4096;
        for (int i = 0; i < kGenQueries; ++i) {
            const float x = -3800.0f + (i % 64) * 118.0f;
            const float z = -3600.0f + ((i / 64) % 64) * 112.0f;
            ClimateSample s;
            if (climate->sample(x, z, s)) {
                sink += s.temperatureC + s.precipitationMmPerYear +
                        s.snowCoverage;
            }
        }
        g.sampleQueryNs = msSince(qs) * 1.0e6 / kGenQueries;
        const auto ss = Clock::now();
        constexpr int kSeasonQueries = 2048;
        for (int i = 0; i < kSeasonQueries; ++i) {
            ClimateQueryState q = climate->queryFromConfig();
            q.seasonPosition = static_cast<float>(i % 400) * 0.01f;
            q.weatherState = static_cast<ClimateWeatherState>(
                i % static_cast<int>(ClimateWeatherState::Count));
            ClimateSample s;
            if (climate->sample(-3000.0f + (i % 64) * 90.0f,
                                -2800.0f + (i / 64) * 80.0f, q, s)) {
                sink += s.snowCoverage + s.temperatureC;
            }
        }
        g.seasonalQueryNs = msSince(ss) * 1.0e6 / kSeasonQueries;
        const auto rs2 = Clock::now();
        for (int i = 0; i < 32; ++i) {
            ClimateQueryState q = climate->queryFromConfig();
            q.weatherState = static_cast<ClimateWeatherState>(i % 9);
            const ClimateRenderSettings rs = climate->renderSettings(q);
            sink += rs.meanSnowCoverage;
        }
        g.renderSettingsNs = msSince(rs2) * 1.0e6 / 32.0;
        const int cols = static_cast<int>(
            std::ceil((mapBox.getMax().x - mapBox.getMin().x) /
                      openWorldResolution)) + 1;
        const int rows = static_cast<int>(
            std::ceil((mapBox.getMax().z - mapBox.getMin().z) /
                      openWorldResolution)) + 1;
        HydrologyRunoffInput genRunoff;
        const auto rStart = Clock::now();
        if (climate->buildHydrologyRunoffInput(
                cols, rows, openWorldResolution,
                glm::vec2(mapBox.getMin().x, mapBox.getMin().z),
                climate->queryFromConfig(), genRunoff)) {
            sink += genRunoff.rainRunoff.size();
        }
        g.runoffGridMs = msSince(rStart);
        auto climateAgain = std::make_shared<ClimateField>(
            surface, mapBox, waterLevel, genConfig, nullptr);
        bool deterministic = true;
        for (int i = 0; i < 64 && deterministic; ++i) {
            const float x = -3600.0f + (i % 8) * 980.0f;
            const float z = -3100.0f + (i / 8) * 870.0f;
            ClimateSample a, b;
            if (!climate->sample(x, z, a) || !climateAgain->sample(x, z, b) ||
                std::fabs(a.temperatureC - b.temperatureC) > 1.0e-4f ||
                std::fabs(a.precipitationMmPerYear -
                          b.precipitationMmPerYear) > 1.0e-2f ||
                std::fabs(a.snowCoverage - b.snowCoverage) > 1.0e-4f) {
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
         << "  \"synthetic_seasonal_query_ns\": " << seasonalQueryNs << ",\n"
         << "  \"synthetic_render_settings_ns\": " << renderSettingsNs
         << ",\n"
         << "  \"synthetic_runoff_grid_ms\": " << runoffGridMs << ",\n"
         << "  \"hydrology_base_ms\": " << hydrologyBaseMs << ",\n"
         << "  \"hydrology_with_climate_ms\": " << hydrologyClimateMs
         << ",\n"
         << "  \"hydrology_climate_overhead_ms\": "
         << (hydrologyClimateMs - hydrologyBaseMs) << ",\n"
         << "  \"hydrology_avg_runoff_base\": "
         << (runoffSamples > 0 ? baseRunoffSum / runoffSamples : 0.0)
         << ",\n"
         << "  \"hydrology_avg_runoff_climate\": "
         << (runoffSamples > 0 ? climateRunoffSum / runoffSamples : 0.0)
         << ",\n"
         << "  \"vegetation_query_base_ns\": " << vegBaseNs << ",\n"
         << "  \"vegetation_query_climate_ns\": " << vegClimateNs << ",\n"
         << "  \"vegetation_climate_overhead_ns\": "
         << (vegClimateNs - vegBaseNs) << ",\n"
         << "  \"resolutions\": [\n";
    for (std::size_t i = 0; i < sweep.size(); ++i) {
        const ClimateMetrics& m = sweep[i];
        json << "    {\"resolution_m\": " << m.resolution
             << ", \"cells\": " << m.cells
             << ", \"build_ms\": " << m.buildMs
             << ", \"memory_bytes\": " << m.memoryBytes
             << ", \"mean_temperature_c\": " << m.meanTemperatureC
             << ", \"mean_precipitation_mm\": "
             << m.meanPrecipitationMmPerYear
             << ", \"mean_rain_shadow\": " << m.meanRainShadow
             << ", \"mean_snowline_m\": " << m.meanSnowlineMeters << "}"
             << (i + 1 < sweep.size() ? "," : "") << "\n";
    }
    json << "  ],\n  \"generators\": [\n";
    for (std::size_t i = 0; i < generators.size(); ++i) {
        const GeneratorMetrics& g = generators[i];
        json << "    {\"algorithm\": \"" << g.algorithm << "\""
             << ", \"resolution_m\": " << g.resolution
             << ", \"surface_ms\": " << g.surfaceMs
             << ", \"climate_ms\": " << g.climateMs
             << ", \"cells\": " << g.cells
             << ", \"memory_bytes\": " << g.memoryBytes
             << ", \"mean_temperature_c\": " << g.meanTemperatureC
             << ", \"mean_precipitation_mm\": "
             << g.meanPrecipitationMmPerYear
             << ", \"mean_rain_shadow\": " << g.meanRainShadow
             << ", \"mean_snowline_m\": " << g.meanSnowlineMeters
             << ", \"sample_query_ns\": " << g.sampleQueryNs
             << ", \"seasonal_query_ns\": " << g.seasonalQueryNs
             << ", \"render_settings_ns\": " << g.renderSettingsNs
             << ", \"runoff_grid_ms\": " << g.runoffGridMs
             << ", \"deterministic\": "
             << (g.deterministic ? "true" : "false") << "}"
             << (i + 1 < generators.size() ? "," : "") << "\n";
    }
    json << "  ]\n}\n";
    if (!outputDirectory.empty()) {
        std::ofstream out(outputDirectory + "/climate_benchmark.json");
        out << json.str();
    }
    std::cout << json.str();
    (void)sink;
    return 0;
}
