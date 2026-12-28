// CPU benchmark for the Phase 1 geological and environmental field core.
// Measures direct selective sampling, full sampling, exact-point caching,
// cache warm-up/hit behaviour and memory overhead on both Open World terrain
// generators. Host-dependent timings; writes JSON and text output.
//
// Build/run: scripts/bench_environment_field.sh

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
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

#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/scenes/components/OpenWorldTerrain.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(
               Clock::now() - start)
        .count();
}

double median(std::vector<double> values) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const std::size_t n = values.size();
    if (n % 2 == 1) return values[n / 2];
    return 0.5 * (values[n / 2 - 1] + values[n / 2]);
}

std::size_t currentRssBytes() {
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line)) {
        if (line.rfind("VmRSS:", 0) == 0) {
            std::istringstream stream(line.substr(6));
            std::size_t kb = 0;
            stream >> kb;
            return kb * 1024u;
        }
    }
    return 0u;
}

struct TerrainBenchmark {
    std::string name;
    std::string source;
    double surfaceConstructionMs = 0.0;
    std::size_t surfaceNodes = 0;
    double surfaceStepMeters = 0.0;
    std::vector<double> elevationOnlyMs;
    std::vector<double> slopeOnlyMs;
    std::vector<double> classificationMs;
    std::vector<double> allPropertiesMs;
    std::vector<double> cachedHitMs;
    double cacheWarmupMs = 0.0;
    double directReferenceMs = 0.0;
    double cacheSpeedup = 0.0;
    std::size_t fieldDirectBytes = 0;
    std::size_t fieldCachedBytes = 0;
    std::size_t cacheEntries = 0;
    std::size_t sampleBytes = 0;
    std::size_t pointCount = 0;
    std::size_t cachedPointCount = 0;
    bool parityOk = true;
    double checksum = 0.0;
};

} // namespace

int main(int argc, char** argv) {
    std::string outputDirectory;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--output-dir" && i + 1 < argc) {
            outputDirectory = argv[++i];
        }
    }
    if (!outputDirectory.empty())
        std::filesystem::create_directories(outputDirectory);

    const OpenWorldTerrainSettings defaults;
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));

    // Representative full-map interior lattice (32 m spacing, 256 x 256).
    constexpr int kGridN = 256;
    std::vector<glm::vec2> points;
    points.reserve(static_cast<std::size_t>(kGridN) * kGridN);
    for (int z = 0; z < kGridN; ++z) {
        for (int x = 0; x < kGridN; ++x) {
            points.emplace_back(
                -4096.0f + (static_cast<float>(x) + 0.5f) * 32.0f,
                -4096.0f + (static_cast<float>(z) + 0.5f) * 32.0f);
        }
    }
    // Set that fits a 8192-entry open-addressed cache for hit tests.
    constexpr int kCachePointCount = 4096;
    constexpr std::uint32_t kCacheCapacity = 8192u;
    std::vector<glm::vec2> cachePoints;
    cachePoints.reserve(static_cast<std::size_t>(kCachePointCount));
    for (int i = 0; i < kCachePointCount; ++i) {
        cachePoints.emplace_back(
            -4000.0f + static_cast<float>((i * 173) % 7900),
            -4000.0f + static_cast<float>((i * 257) % 7900));
    }

    EnvironmentFieldConfig config;
    config.enabled = true;
    config.seed = 0x5F1B0A21u;
    config.sampleStepMeters = 16.0f;
    config.sanitize();
    EnvironmentFieldConfig cachedConfig = config;
    cachedConfig.cacheCapacity = kCacheCapacity;

    TerrainBenchmark classic;
    classic.name = "Classic fBM";
    classic.source = "OpenWorldSurface";
    TerrainBenchmark fibonacci;
    fibonacci.name = "Fibonacci Curves";
    fibonacci.source = "FibonacciTerrainSurface";

    auto runTerrain = [&](TerrainBenchmark& result,
                          const std::shared_ptr<HeightFunction>& surface,
                          double constructionMs,
                          std::size_t surfaceNodes,
                          float waterLevel) {
        result.surfaceConstructionMs = constructionMs;
        result.surfaceNodes = surfaceNodes;
        result.surfaceStepMeters = OpenWorldTerrainConfig::kTileSize;
        result.pointCount = points.size();
        result.cachedPointCount = cachePoints.size();
        result.sampleBytes = sizeof(EnvironmentFieldSample);

        auto field = OpenWorldTerrain::createEnvironmentField(
            config, surface, mapBox, waterLevel);
        auto cachedField = OpenWorldTerrain::createEnvironmentField(
            cachedConfig, surface, mapBox, waterLevel);
        if (!field || !cachedField || !field->valid() || !cachedField->valid()) {
            std::cerr << "environment field creation failed for "
                      << result.name << "\n";
            result.parityOk = false;
            return;
        }
        result.fieldDirectBytes = field->memoryBytes();
        result.fieldCachedBytes = cachedField->memoryBytes();

        volatile double sink = 0.0;
        constexpr int kRepeats = 9;
        for (int repeat = 0; repeat < kRepeats; ++repeat) {
            std::vector<double> times(4, 0.0);
            auto timed = [&](int index, EnvironmentProperty mask) {
                const auto start = Clock::now();
                double sum = 0.0;
                for (const glm::vec2& p : points) {
                    EnvironmentFieldSample sample;
                    field->sample(p.x, p.y, mask, sample);
                    sum += sample.elevationMeters + sample.slope +
                           sample.moisture + sample.rockExposure;
                }
                times[static_cast<std::size_t>(index)] = msSince(start);
                sink = sink + sum;
            };
            timed(0, EnvironmentProperty::Elevation);
            timed(1, EnvironmentProperty::Slope);
            timed(2, EnvironmentProperty::GeologicalClass |
                         EnvironmentProperty::RockExposure |
                         EnvironmentProperty::SoilClass |
                         EnvironmentProperty::SoilDepth |
                         EnvironmentProperty::Moisture);
            timed(3, EnvironmentProperty::All);
            result.elevationOnlyMs.push_back(times[0]);
            result.slopeOnlyMs.push_back(times[1]);
            result.classificationMs.push_back(times[2]);
            result.allPropertiesMs.push_back(times[3]);
        }

        // Direct reference for the cached point set.
        double referenceSum = 0.0;
        std::vector<EnvironmentFieldSample> reference(cachePoints.size());
        auto directStart = Clock::now();
        for (std::size_t i = 0; i < cachePoints.size(); ++i) {
            field->sample(cachePoints[i].x, cachePoints[i].y, reference[i]);
            referenceSum += reference[i].elevationMeters +
                            reference[i].slope +
                            reference[i].moisture;
        }
        result.directReferenceMs = msSince(directStart);
        sink = sink + referenceSum;

        // Warm cache (first miss pass), then measure hit-only pass.
        auto warmupStart = Clock::now();
        cachedField->clearCache();
        bool warmupParity = true;
        for (std::size_t i = 0; i < cachePoints.size(); ++i) {
            EnvironmentFieldSample sample;
            cachedField->sample(cachePoints[i].x, cachePoints[i].y, sample);
            if (!(sample == reference[i])) warmupParity = false;
        }
        result.cacheWarmupMs = msSince(warmupStart);
        result.cacheEntries = cachedField->cacheEntryCount();
        for (int repeat = 0; repeat < kRepeats; ++repeat) {
            auto start = Clock::now();
            bool parity = true;
            double sum = 0.0;
            for (std::size_t i = 0; i < cachePoints.size(); ++i) {
                EnvironmentFieldSample sample;
                cachedField->sample(cachePoints[i].x, cachePoints[i].y, sample);
                if (!(sample == reference[i])) parity = false;
                sum += sample.elevationMeters + sample.slope +
                       sample.moisture;
            }
            result.cachedHitMs.push_back(msSince(start));
            if (!parity) result.parityOk = false;
            sink = sink + sum;
        }
        if (!warmupParity) result.parityOk = false;
        // Cache must report hits for every repeated lookup and no new misses.
        if (cachedField->cacheHits() < cachePoints.size() * kRepeats ||
            cachedField->cacheMisses() != cachePoints.size()) {
            result.parityOk = false;
        }
        result.cacheSpeedup =
            result.directReferenceMs >
                    median(result.cachedHitMs)
                ? result.directReferenceMs / median(result.cachedHitMs)
                : 0.0;
        result.checksum = sink;
    };

    auto classicStart = Clock::now();
    auto classicSurface = std::make_shared<OpenWorldSurface>(
        defaults.classicFbm, mapBox, OpenWorldTerrainConfig::kTileSize);
    const double classicMs = msSince(classicStart);
    runTerrain(classic, classicSurface, classicMs,
               static_cast<std::size_t>(OpenWorldTerrainConfig::kTiles + 1) *
                   static_cast<std::size_t>(OpenWorldTerrainConfig::kTiles + 1),
               defaults.classicFbm.waterLevel);

    auto fibStart = Clock::now();
    auto fibSurface = std::make_shared<FibonacciTerrainSurface>(
        defaults.fibonacci, mapBox,
        defaults.fibonacci.columnSamplingResolution);
    const double fibMs = msSince(fibStart);
    runTerrain(fibonacci, fibSurface, fibMs,
               static_cast<std::size_t>(fibSurface->network().curves().size()),
               defaults.fibonacci.waterLevel);

    const double rss = static_cast<double>(currentRssBytes()) / (1024.0 * 1024.0);
    const auto medianOrZero = [](const std::vector<double>& values) {
        return median(values);
    };

    std::ostringstream text;
    text << std::fixed << std::setprecision(4);
    text << "Environment field benchmark (host-dependent, g++ -O2)\n";
    text << "Points per full pass: " << points.size()
         << " (256x256 grid, 32 m spacing)\n";
    text << "Cached points: " << cachePoints.size()
         << " (cache capacity " << kCacheCapacity
         << ", open-addressed, exact XZ+mask key)\n";
    text << "sizeof(EnvironmentFieldSample)=" << sizeof(EnvironmentFieldSample)
         << " B; sizeof(EnvironmentalField)=" << sizeof(EnvironmentalField)
         << " B; process RSS=" << std::setprecision(2) << rss << " MiB\n\n";
    auto writeResult = [&](const TerrainBenchmark& r) {
        text << r.name << " (" << r.source << ")\n";
        text << "  surface construction: " << r.surfaceConstructionMs
             << " ms (" << r.surfaceNodes << " grid nodes/curves)\n";
        text << "  direct elevation-only: " << medianOrZero(r.elevationOnlyMs)
             << " ms -> "
             << (r.elevationOnlyMs.empty()
                     ? 0.0
                     : medianOrZero(r.elevationOnlyMs) * 1.0e6 /
                           static_cast<double>(r.pointCount))
             << " ns/sample\n";
        text << "  direct slope-only: " << medianOrZero(r.slopeOnlyMs)
             << " ms -> "
             << (r.slopeOnlyMs.empty()
                     ? 0.0
                     : medianOrZero(r.slopeOnlyMs) * 1.0e6 /
                           static_cast<double>(r.pointCount))
             << " ns/sample\n";
        text << "  direct classification/soil/moisture: "
             << medianOrZero(r.classificationMs) << " ms -> "
             << (r.classificationMs.empty()
                     ? 0.0
                     : medianOrZero(r.classificationMs) * 1.0e6 /
                           static_cast<double>(r.pointCount))
             << " ns/sample\n";
        text << "  direct all properties: " << medianOrZero(r.allPropertiesMs)
             << " ms -> "
             << (r.allPropertiesMs.empty()
                     ? 0.0
                     : medianOrZero(r.allPropertiesMs) * 1.0e6 /
                           static_cast<double>(r.pointCount))
             << " ns/sample\n";
        text << "  cache warm-up miss pass: " << r.cacheWarmupMs
             << " ms for " << r.cachedPointCount << " points; entries="
             << r.cacheEntries << "\n";
        text << "  cached hit pass: " << medianOrZero(r.cachedHitMs)
             << " ms -> "
             << (r.cachedHitMs.empty()
                     ? 0.0
                     : medianOrZero(r.cachedHitMs) * 1.0e6 /
                           static_cast<double>(r.cachedPointCount))
             << " ns/query; direct same set=" << r.directReferenceMs
             << " ms; speedup=" << r.cacheSpeedup << "x\n";
        text << "  memory: direct field=" << r.fieldDirectBytes
             << " B; cached field=" << r.fieldCachedBytes << " B; delta="
             << (r.fieldCachedBytes - r.fieldDirectBytes)
             << " B; sample=" << r.sampleBytes << " B; parity="
             << (r.parityOk ? "ok" : "FAILED") << "\n\n";
    };
    writeResult(classic);
    writeResult(fibonacci);
    std::cout << text.str();

    if (!outputDirectory.empty()) {
        std::ofstream log(outputDirectory + "/benchmark.txt");
        log << text.str();
        auto value = [](const std::vector<double>& v) {
            return median(v);
        };
        std::ofstream json(outputDirectory + "/benchmark.json");
        json << std::fixed << std::setprecision(4);
        json << "{\n";
        json << "  \"build\": \"g++ -O2\",\n";
        json << "  \"points\": " << points.size() << ",\n";
        json << "  \"cached_points\": " << cachePoints.size() << ",\n";
        json << "  \"cache_capacity\": " << kCacheCapacity << ",\n";
        json << "  \"field_sample_bytes\": " << sizeof(EnvironmentFieldSample)
             << ",\n";
        json << "  \"field_object_bytes\": " << sizeof(EnvironmentalField)
             << ",\n";
        json << "  \"process_rss_mib\": " << std::setprecision(2) << rss
             << ",\n";
        auto writeJsonTerrain = [&](const TerrainBenchmark& r, bool last) {
            json << "  \"" << (r.source == "OpenWorldSurface" ? "classic_fbm"
                                                               : "fibonacci")
                 << "\": {\n";
            json << "    \"surface_construction_ms\": " << std::setprecision(4)
                 << r.surfaceConstructionMs << ",\n";
            json << "    \"points\": " << r.pointCount << ",\n";
            json << "    \"elevation_only_ms\": " << value(r.elevationOnlyMs)
                 << ",\n";
            json << "    \"slope_only_ms\": " << value(r.slopeOnlyMs)
                 << ",\n";
            json << "    \"classification_ms\": "
                 << value(r.classificationMs) << ",\n";
            json << "    \"all_properties_ms\": "
                 << value(r.allPropertiesMs) << ",\n";
            json << "    \"cache_warmup_ms\": " << r.cacheWarmupMs << ",\n";
            json << "    \"cache_hit_ms\": " << value(r.cachedHitMs) << ",\n";
            json << "    \"direct_cache_reference_ms\": "
                 << r.directReferenceMs << ",\n";
            json << "    \"cache_speedup\": " << r.cacheSpeedup << ",\n";
            json << "    \"cache_entries\": " << r.cacheEntries << ",\n";
            json << "    \"direct_field_memory_bytes\": "
                 << r.fieldDirectBytes << ",\n";
            json << "    \"cached_field_memory_bytes\": "
                 << r.fieldCachedBytes << ",\n";
            json << "    \"parity_ok\": " << (r.parityOk ? "true" : "false")
                 << "\n";
            json << "  }" << (last ? "\n" : ",\n");
        };
        writeJsonTerrain(classic, false);
        writeJsonTerrain(fibonacci, true);
        json << "}\n";
    }

    const bool ok = classic.parityOk && fibonacci.parityOk;
    return ok ? 0 : 1;
}
