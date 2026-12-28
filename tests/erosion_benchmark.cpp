// Phase 6 CPU benchmark for deterministic landscape evolution / erosion:
// synthetic resolution/iteration/process sweeps, query latency, memory and
// both Open World terrain generators. No GPU resources are created.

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
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/erosion/ErodedTerrainSurface.hpp"
#include "src/world/erosion/ErosionConfig.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/erosion/ErosionSample.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"

namespace {
using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}
double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}
long peakRssKiB() {
    struct rusage u{};
    if (getrusage(RUSAGE_SELF, &u) != 0) return 0;
    return u.ru_maxrss;
}
std::string cpuModelName() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("model name", 0) == 0) {
            const auto p = line.find(':');
            if (p != std::string::npos) return line.substr(p + 1);
        }
    }
    return "unknown";
}
class RollingTerrain : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        const float r = std::sqrt(x * x + z * z);
        return 150.0f + 40.0f * std::sin(x / 260.0f) * std::cos(z / 310.0f) +
               18.0f * std::sin((x + 0.7f * z) / 115.0f) + 0.025f * x +
               55.0f * std::exp(-(r * r) / (2.0f * 350.0f * 350.0f));
    }
};
ErosionConfig baseConfig(float resolution, int iterations = 4) {
    ErosionConfig c;
    c.enabled = true;
    c.resolutionMeters = resolution;
    c.iterations = iterations;
    c.hydraulicStrength = 1.4f;
    c.thermalStrength = 1.0f;
    c.weatheringStrength = 1.0f;
    c.sedimentTransportCapacity = 1.0f;
    c.depositionStrength = 0.9f;
    c.geologicalResistance = 0.65f;
    c.slopeStabilityThreshold = 0.55f;
    c.maxErosionDepthMeters = 18.0f;
    c.maxDepositionHeightMeters = 12.0f;
    c.sanitize();
    return c;
}
struct GenMetrics {
    std::string algorithm;
    double surfaceMs = 0.0;
    double envMs = 0.0;
    double hydroMs = 0.0;
    double erosionMs = 0.0;
    double surfaceWrapMs = 0.0;
    std::size_t cells = 0;
    std::size_t changedCells = 0;
    std::size_t fieldMemoryBytes = 0;
    std::size_t surfaceMemoryBytes = 0;
    double erodedVolume = 0.0;
    double depositedVolume = 0.0;
    double accountingError = 0.0;
    double sampleQueryNs = 0.0;
    bool deterministic = true;
};
} // namespace

int main(int argc, char** argv) {
    std::string outputDirectory;
    float openWorldResolution = 64.0f;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--output-dir" && i + 1 < argc) outputDirectory = argv[++i];
        else if (arg == "--resolution" && i + 1 < argc)
            openWorldResolution = std::stof(argv[++i]);
    }
    if (!outputDirectory.empty())
        std::filesystem::create_directories(outputDirectory);
    const BoundingBox synthetic(glm::vec3(-1024.0f, -128.0f, -1024.0f),
                                glm::vec3(1024.0f, 1200.0f, 1024.0f));
    auto rolling = std::make_shared<RollingTerrain>();
    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.seed = 0x5F1B0A21u;
    envConfig.sampleStepMeters = 16.0f;
    envConfig.cacheCapacity = 0u;
    envConfig.sanitize();
    auto env = std::make_shared<EnvironmentalField>(
        rolling, synthetic, envConfig, 0.0f);

    std::ostringstream sweep;
    std::vector<double> sweepBuilds;
    const std::array<float, 4> resolutions = {16.0f, 32.0f, 64.0f, 128.0f};
    for (std::size_t r = 0; r < resolutions.size(); ++r) {
        const float resolution = resolutions[r];
        HydrologyConfig hc;
        hc.enabled = true;
        hc.resolutionMeters = resolution;
        hc.minChannelContributingAreaMeters2 = 40000.0f;
        hc.sanitize();
        const auto hs = Clock::now();
        HydrologyField hydro(rolling, env.get(), synthetic, 0.0f, hc);
        const double hydroMs = msSince(hs);
        const ErosionConfig ec = baseConfig(resolution, 4);
        std::vector<double> times;
        std::size_t cells = 0, mem = 0, changed = 0;
        double eroded = 0, deposited = 0;
        for (int rep = 0; rep < 2; ++rep) {
            const auto es = Clock::now();
            ErosionField ef(rolling, env.get(), &hydro, synthetic, 0.0f, ec);
            times.push_back(msSince(es));
            cells = ef.cellCount();
            mem = ef.memoryBytes();
            changed = ef.changedCellCount();
            eroded = ef.totalErodedVolumeMeters3();
            deposited = ef.totalDepositedVolumeMeters3();
        }
        const double buildMs = median(times);
        sweepBuilds.push_back(buildMs);
        sweep << "    {\"resolution_m\": " << resolution
              << ", \"cells\": " << cells
              << ", \"hydrology_ms\": " << hydroMs
              << ", \"erosion_ms\": " << buildMs
              << ", \"memory_bytes\": " << mem
              << ", \"changed_cells\": " << changed
              << ", \"eroded_m3\": " << eroded
              << ", \"deposited_m3\": " << deposited << "}"
              << (r + 1 < resolutions.size() ? "," : "") << "\n";
    }

    // Iteration and process sweeps on 1024 m / 32 m rolling terrain.
    const BoundingBox bounds(glm::vec3(-512.0f, -128.0f, -512.0f),
                             glm::vec3(512.0f, 1200.0f, 512.0f));
    HydrologyConfig hydroCfg;
    hydroCfg.enabled = true;
    hydroCfg.resolutionMeters = 32.0f;
    hydroCfg.minChannelContributingAreaMeters2 = 30000.0f;
    hydroCfg.sanitize();
    HydrologyField hydro(rolling, env.get(), bounds, 0.0f, hydroCfg);
    std::ostringstream iterationsJson;
    std::ostringstream processesJson;
    const std::array<int, 4> iters = {1, 2, 4, 8};
    for (std::size_t k = 0; k < iters.size(); ++k) {
        const ErosionConfig ec = baseConfig(32.0f, iters[k]);
        const auto s = Clock::now();
        ErosionField ef(rolling, env.get(), &hydro, bounds, 0.0f, ec);
        const double ms = msSince(s);
        iterationsJson << "    {\"iterations\": " << iters[k]
                       << ", \"ms\": " << ms
                       << ", \"eroded_m3\": " << ef.totalErodedVolumeMeters3()
                       << ", \"deposited_m3\": "
                       << ef.totalDepositedVolumeMeters3() << "}"
                       << (k + 1 < iters.size() ? "," : "") << "\n";
    }
    struct ProcessCase { const char* name; bool hyd, therm, weather; };
    const std::array<ProcessCase, 5> cases = {{
        {"all", true, true, true},
        {"hydraulic", true, false, false},
        {"thermal", false, true, false},
        {"weathering", false, false, true},
        {"disabled", false, false, false}}};
    for (std::size_t k = 0; k < cases.size(); ++k) {
        ErosionConfig ec = baseConfig(32.0f, 4);
        ec.hydraulicErosion = cases[k].hyd;
        ec.thermalErosion = cases[k].therm;
        ec.geologicalWeathering = cases[k].weather;
        const auto s = Clock::now();
        ErosionField ef(rolling, env.get(), &hydro, bounds, 0.0f, ec);
        const double ms = msSince(s);
        processesJson << "    {\"case\": \"" << cases[k].name
                      << "\", \"ms\": " << ms
                      << ", \"eroded_m3\": " << ef.totalErodedVolumeMeters3()
                      << ", \"deposited_m3\": "
                      << ef.totalDepositedVolumeMeters3()
                      << ", \"changed_cells\": " << ef.changedCellCount()
                      << "}" << (k + 1 < cases.size() ? "," : "") << "\n";
    }
    const ErosionConfig queryCfg = baseConfig(32.0f, 4);
    ErosionField queryField(rolling, env.get(), &hydro, bounds, 0.0f,
                            queryCfg);
    double sink = 0.0;
    const auto qs = Clock::now();
    for (int i = 0; i < 4096; ++i) {
        ErosionSample s;
        if (queryField.sample(-480.0f + (i % 64) * 15.0f,
                              -480.0f + ((i / 64) % 64) * 15.0f, s)) {
            sink += s.finalHeightMeters + s.erosionDepthMeters;
        }
    }
    const double sampleQueryNs = msSince(qs) * 1.0e6 / 4096.0;
    // Measure baked eroded surface construction with a minimal heightfield
    // SDF wrapper (the wrapper itself bakes one TerrainColumnGrid).
    class WrapSdf : public HeightFunction, public SignedDistanceFunction {
    public:
        explicit WrapSdf(std::shared_ptr<const HeightFunction> h) : h_(std::move(h)) {}
        float getHeightAt(float x, float z) const override { return h_->getHeightAt(x, z); }
        float distance(const glm::vec3& p) const override { return p.y - getHeightAt(p.x,p.z); }
        bool isInfinite() const override { return true; }
        ContainmentType check(const BoundingCube&) const override { return ContainmentType::Intersects; }
        bool isContained(const BoundingCube&) const override { return false; }
    private:
        std::shared_ptr<const HeightFunction> h_;
    };
    auto baseWrap = std::make_shared<WrapSdf>(rolling);
    auto fieldForWrap = std::make_shared<ErosionField>(rolling, env.get(),
                                                       &hydro, bounds, 0.0f,
                                                       queryCfg);
    const auto ws = Clock::now();
    ErodedTerrainSurface surface(baseWrap, baseWrap, fieldForWrap, bounds,
                                 16.0f);
    const double wrapMs = msSince(ws);
    const std::size_t surfaceMem = surface.memoryBytes();

    // Both Open World terrain generators at requested resolution.
    std::vector<GenMetrics> generators;
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    for (int pass = 0; pass < 2; ++pass) {
        const bool fibonacci = pass == 1;
        GenMetrics g;
        g.algorithm = fibonacci ? "fibonacci" : "classic";
        const auto ss = Clock::now();
        std::shared_ptr<const HeightFunction> base;
        if (fibonacci) {
            base = std::make_shared<FibonacciTerrainSurface>(
                OpenWorldTerrainConfig::fibonacciParameters(), mapBox,
                OpenWorldTerrainConfig::kTileSize);
        } else {
            base = std::make_shared<OpenWorldSurface>(
                OpenWorldTerrainConfig::terrainParameters(), mapBox,
                OpenWorldTerrainConfig::kTileSize);
        }
        g.surfaceMs = msSince(ss);
        EnvironmentFieldConfig owEnvCfg = envConfig;
        owEnvCfg.cacheCapacity = 4096u;
        owEnvCfg.sanitize();
        const auto es = Clock::now();
        auto owEnv = std::make_shared<EnvironmentalField>(
            base, mapBox, owEnvCfg, 0.0f);
        g.envMs = msSince(es);
        HydrologyConfig owHydroCfg;
        owHydroCfg.enabled = true;
        owHydroCfg.resolutionMeters = openWorldResolution;
        owHydroCfg.minChannelContributingAreaMeters2 = 120000.0f;
        owHydroCfg.sanitize();
        const auto hs = Clock::now();
        auto owHydro = std::make_shared<HydrologyField>(
            base, owEnv.get(), mapBox, 0.0f, owHydroCfg);
        g.hydroMs = msSince(hs);
        ErosionConfig owErosionCfg = baseConfig(openWorldResolution, 4);
        const auto ers = Clock::now();
        auto erosion = std::make_shared<ErosionField>(
            base, owEnv.get(), owHydro.get(), mapBox, 0.0f, owErosionCfg);
        g.erosionMs = msSince(ers);
        g.cells = erosion->cellCount();
        g.changedCells = erosion->changedCellCount();
        g.fieldMemoryBytes = erosion->memoryBytes();
        g.erodedVolume = erosion->totalErodedVolumeMeters3();
        g.depositedVolume = erosion->totalDepositedVolumeMeters3();
        g.accountingError = erosion->sedimentAccountingError();
        const auto q2 = Clock::now();
        for (int i = 0; i < 2048; ++i) {
            ErosionSample s;
            if (erosion->sample(-3600.0f + (i % 64) * 112.0f,
                                -3200.0f + (i / 64) * 100.0f, s)) {
                sink += s.finalHeightMeters;
            }
        }
        g.sampleQueryNs = msSince(q2) * 1.0e6 / 2048.0;
        auto erosionAgain = std::make_shared<ErosionField>(
            base, owEnv.get(), owHydro.get(), mapBox, 0.0f, owErosionCfg);
        bool det = true;
        for (int i = 0; i < 32 && det; ++i) {
            ErosionSample a, b;
            const float x = -3000.0f + (i % 8) * 700.0f;
            const float z = -2800.0f + (i / 8) * 760.0f;
            if (!erosion->sample(x, z, a) || !erosionAgain->sample(x, z, b) ||
                std::fabs(a.finalHeightMeters - b.finalHeightMeters) > 1.0e-4f ||
                std::fabs(a.erosionDepthMeters - b.erosionDepthMeters) > 1.0e-4f)
                det = false;
        }
        g.deterministic = det;
        auto baseSdf = std::make_shared<WrapSdf>(base);
        const auto ws2 = Clock::now();
        ErodedTerrainSurface owSurface(base, baseSdf, erosion, mapBox,
                                       OpenWorldTerrainConfig::kTileSize);
        g.surfaceWrapMs = msSince(ws2);
        g.surfaceMemoryBytes = owSurface.memoryBytes();
        generators.push_back(g);
    }
    const long peak = peakRssKiB();
    std::ostringstream json;
    json << std::fixed << std::setprecision(3);
    json << "{\n"
         << "  \"host_cpu\": \"" << cpuModelName() << "\",\n"
         << "  \"peak_rss_kib\": " << peak << ",\n"
         << "  \"open_world_resolution_m\": " << openWorldResolution << ",\n"
         << "  \"synthetic_sample_query_ns\": " << sampleQueryNs << ",\n"
         << "  \"eroded_surface_wrap_ms\": " << wrapMs << ",\n"
         << "  \"eroded_surface_memory_bytes\": " << surfaceMem << ",\n"
         << "  \"resolutions\": [\n" << sweep.str() << "  ],\n"
         << "  \"iterations\": [\n" << iterationsJson.str() << "  ],\n"
         << "  \"processes\": [\n" << processesJson.str() << "  ],\n"
         << "  \"generators\": [\n";
    for (std::size_t i = 0; i < generators.size(); ++i) {
        const auto& g = generators[i];
        json << "    {\"algorithm\": \"" << g.algorithm << "\""
             << ", \"surface_ms\": " << g.surfaceMs
             << ", \"env_ms\": " << g.envMs
             << ", \"hydro_ms\": " << g.hydroMs
             << ", \"erosion_ms\": " << g.erosionMs
             << ", \"surface_wrap_ms\": " << g.surfaceWrapMs
             << ", \"cells\": " << g.cells
             << ", \"changed_cells\": " << g.changedCells
             << ", \"field_memory_bytes\": " << g.fieldMemoryBytes
             << ", \"surface_memory_bytes\": " << g.surfaceMemoryBytes
             << ", \"eroded_m3\": " << g.erodedVolume
             << ", \"deposited_m3\": " << g.depositedVolume
             << ", \"accounting_error\": " << g.accountingError
             << ", \"sample_query_ns\": " << g.sampleQueryNs
             << ", \"deterministic\": "
             << (g.deterministic ? "true" : "false") << "}"
             << (i + 1 < generators.size() ? "," : "") << "\n";
    }
    json << "  ]\n}\n";
    if (!outputDirectory.empty()) {
        std::ofstream out(outputDirectory + "/erosion_benchmark.json");
        out << json.str();
    }
    std::cout << json.str();
    (void)sink;
    return 0;
}
