// CPU benchmark for Phase 2 geological terrain formation and multi-scale
// refinement. Measures original terrain vs formation-enabled construction,
// baked height/distance sampling, formation metadata/offset evaluation, cost
// at refinement levels 1..4 and memory overhead on both Open World generators.
//
// Build/run: scripts/bench_geological_terrain_formation.sh

#include <algorithm>
#include <array>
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

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/GeologicalFormation.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/scenes/components/OpenWorldTerrain.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/GeologicalTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"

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

struct RefinementResult {
    int level = 0;
    double constructionMs = 0.0;
    double heightNs = 0.0;
    double distanceNs = 0.0;
    double formationOffsetNs = 0.0;
    double metadataNs = 0.0;
    std::size_t memoryBytes = 0;
    std::size_t gridMemoryBytes = 0;
    std::size_t formationObjectBytes = 0;
    bool deterministic = true;
};

struct GeneratorResult {
    std::string name;
    std::string source;
    double baseConstructionMs = 0.0;
    double baseHeightNs = 0.0;
    double baseDistanceNs = 0.0;
    std::size_t baseNodes = 0;
    bool deterministic = true;
    std::array<RefinementResult, 4> refinements{};
    std::size_t sampleBytes = 0;
};

} // namespace

int main(int argc, char** argv) {
    std::string outputDirectory;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--output-dir" && i + 1 < argc)
            outputDirectory = argv[++i];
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
    std::vector<float> heights(points.size(), 0.0f);
    std::vector<float> distances(points.size(), 0.0f);
    for (std::size_t i = 0; i < points.size(); ++i) {
        heights[i] = 120.0f;
    }

    EnvironmentFieldConfig baseConfig = defaults.environment;
    baseConfig.enabled = true;
    baseConfig.sampleStepMeters = OpenWorldTerrainConfig::kTileSize;
    baseConfig.sanitize();
    EnvironmentFieldConfig disabledFormation = baseConfig;
    disabledFormation.formation.enabled = false;
    disabledFormation.sanitize();

    // Direct formation model timing (independent of the selected generator).
    EnvironmentFieldConfig formationOnlyConfig = baseConfig;
    formationOnlyConfig.formation.enabled = true;
    formationOnlyConfig.sanitize();
    GeologicalFormation directFormation(
        formationOnlyConfig, mapBox, OpenWorldTerrainConfig::kTileSize);
    const double directOffsetNs = [&]() {
        std::vector<double> times;
        volatile double sink = 0.0;
        for (int repeat = 0; repeat < 5; ++repeat) {
            const auto start = Clock::now();
            double sum = 0.0;
            for (std::size_t i = 0; i < 8192; ++i) {
                const glm::vec2 p = points[i * 7u % points.size()];
                sum += directFormation.heightOffsetAt(p.x, p.y, heights[i]);
            }
            times.push_back(msSince(start));
            sink = sink + sum;
        }
        const double result = median(times) * 1.0e6 / 8192.0;
        (void)sink;
        return result;
    }();
    const double directMetadataNs = [&]() {
        std::vector<double> times;
        volatile double sink = 0.0;
        for (int repeat = 0; repeat < 5; ++repeat) {
            const auto start = Clock::now();
            double sum = 0.0;
            for (std::size_t i = 0; i < 8192; ++i) {
                const glm::vec2 p = points[i * 7u % points.size()];
                const GeologicalFormationSample s =
                    directFormation.sample(p.x, p.y, heights[i]);
                sum += s.formationInfluence + s.regionalInfluence +
                       s.ridgeInfluence + s.valleyInfluence +
                       s.erosionInfluence + static_cast<float>(s.formation);
            }
            times.push_back(msSince(start));
            sink = sink + sum;
        }
        const double result = median(times) * 1.0e6 / 8192.0;
        (void)sink;
        return result;
    }();

    auto runGenerator = [&](GeneratorResult& result,
                            const std::shared_ptr<HeightFunction>& base,
                            const std::shared_ptr<SignedDistanceFunction>& baseSdf,
                            std::size_t baseNodes) {
        result.baseNodes = baseNodes;
        result.sampleBytes = sizeof(EnvironmentFieldSample);
        std::vector<double> baseConstructionTimes;
        std::vector<double> heightTimes;
        std::vector<double> distanceTimes;
        volatile double sink = 0.0;
        for (int repeat = 0; repeat < 3; ++repeat) {
            const auto start = Clock::now();
            if (result.source == "OpenWorldSurface") {
                auto surface = std::make_shared<OpenWorldSurface>(
                    OpenWorldTerrainConfig::terrainParameters(), mapBox,
                    OpenWorldTerrainConfig::kTileSize);
                result.baseConstructionMs = msSince(start);
            } else {
                auto surface = std::make_shared<FibonacciTerrainSurface>(
                    OpenWorldTerrainConfig::fibonacciParameters(), mapBox,
                    OpenWorldTerrainConfig::kTileSize);
                result.baseConstructionMs = msSince(start);
            }
            baseConstructionTimes.push_back(result.baseConstructionMs);
        }
        result.baseConstructionMs = median(baseConstructionTimes);
        for (int repeat = 0; repeat < 5; ++repeat) {
            const auto start = Clock::now();
            double sum = 0.0;
            for (const glm::vec2& p : points)
                sum += base->getHeightAt(p.x, p.y);
            heightTimes.push_back(msSince(start));
            sink = sink + sum;

            const auto dstart = Clock::now();
            double dsum = 0.0;
            for (std::size_t i = 0; i < points.size(); ++i) {
                const glm::vec2& p = points[i];
                const float y = base->getHeightAt(p.x, p.y) + 10.0f;
                dsum += baseSdf->distance(glm::vec3(p.x, y, p.y));
            }
            distanceTimes.push_back(msSince(dstart));
            sink = sink + dsum;
        }
        result.baseHeightNs =
            median(heightTimes) * 1.0e6 / static_cast<double>(points.size());
        result.baseDistanceNs =
            median(distanceTimes) * 1.0e6 /
            static_cast<double>(points.size());

        // Disabled path check: no wrapper is created by OpenWorldTerrain.
        std::shared_ptr<const HeightFunction> baseH = base;
        std::shared_ptr<const SignedDistanceFunction> baseS = baseSdf;
        auto noWrapper = OpenWorldTerrain::createGeologicalSurface(
            disabledFormation, baseH, baseS, mapBox,
            OpenWorldTerrainConfig::kTileSize);
        if (noWrapper) result.deterministic = false;
        for (int level = 1; level <= 4; ++level) {
            RefinementResult rr;
            rr.level = level;
            EnvironmentFieldConfig config = baseConfig;
            config.formation.enabled = true;
            config.formation.refinementLevel = level;
            config.formation.lodDetailLimit = 4;
            config.sanitize();
            std::vector<double> constructionTimes;
            std::vector<double> offsetTimes;
            std::vector<double> metaTimes;
            for (int repeat = 0; repeat < 3; ++repeat) {
                const auto start = Clock::now();
                auto wrapper = std::make_shared<GeologicalTerrainSurface>(
                    baseH, baseS, mapBox, OpenWorldTerrainConfig::kTileSize,
                    config);
                constructionTimes.push_back(msSince(start));
                if (!wrapper->valid() || !wrapper->hasBakedGrid()) {
                    rr.deterministic = false;
                    continue;
                }
                rr.memoryBytes = wrapper->memoryBytes();
                rr.gridMemoryBytes = wrapper->grid().memoryBytes();
                rr.formationObjectBytes = wrapper->formation()->memoryBytes();
            }
            rr.constructionMs = median(constructionTimes);
            auto wrapper = std::make_shared<GeologicalTerrainSurface>(
                baseH, baseS, mapBox, OpenWorldTerrainConfig::kTileSize,
                config);
            auto wrapperAgain = std::make_shared<GeologicalTerrainSurface>(
                baseH, baseS, mapBox, OpenWorldTerrainConfig::kTileSize,
                config);
            bool deterministic = true;
            for (std::size_t i = 0; i < 64; ++i) {
                const glm::vec2& p = points[(i * 997u) % points.size()];
                if (std::bit_cast<std::uint32_t>(
                        wrapper->getHeightAt(p.x, p.y)) !=
                    std::bit_cast<std::uint32_t>(
                        wrapperAgain->getHeightAt(p.x, p.y))) {
                    deterministic = false;
                }
            }
            rr.deterministic = rr.deterministic && deterministic;
            std::vector<double> heightTimesL;
            std::vector<double> distanceTimesL;
            for (int repeat = 0; repeat < 5; ++repeat) {
                const auto hstart = Clock::now();
                double sum = 0.0;
                for (const glm::vec2& p : points)
                    sum += wrapper->getHeightAt(p.x, p.y);
                heightTimesL.push_back(msSince(hstart));
                sink = sink + sum;

                const auto dstart = Clock::now();
                double dsum = 0.0;
                for (std::size_t i = 0; i < points.size(); ++i) {
                    const glm::vec2& p = points[i];
                    const float y = wrapper->getHeightAt(p.x, p.y) + 10.0f;
                    dsum += wrapper->distance(glm::vec3(p.x, y, p.y));
                }
                distanceTimesL.push_back(msSince(dstart));
                sink = sink + dsum;
            }
            rr.heightNs = median(heightTimesL) * 1.0e6 /
                          static_cast<double>(points.size());
            rr.distanceNs = median(distanceTimesL) * 1.0e6 /
                            static_cast<double>(points.size());

            const auto fstart = Clock::now();
            double fsum = 0.0;
            for (std::size_t i = 0; i < 8192; ++i) {
                const glm::vec2 p = points[i * 7u % points.size()];
                fsum += wrapper->formation()->heightOffsetAt(
                    p.x, p.y, wrapper->getHeightAt(p.x, p.y));
            }
            offsetTimes.push_back(msSince(fstart));
            sink = sink + fsum;
            const auto mstart = Clock::now();
            double msum = 0.0;
            for (std::size_t i = 0; i < 8192; ++i) {
                const glm::vec2 p = points[i * 7u % points.size()];
                const GeologicalFormationSample s =
                    wrapper->formation()->sample(
                        p.x, p.y, wrapper->getHeightAt(p.x, p.y));
                msum += s.formationInfluence + s.regionalInfluence +
                        s.ridgeInfluence + s.valleyInfluence +
                        s.erosionInfluence + static_cast<float>(s.formation);
            }
            metaTimes.push_back(msSince(mstart));
            sink = sink + msum;
            rr.formationOffsetNs =
                median(offsetTimes) * 1.0e6 / 8192.0;
            rr.metadataNs = median(metaTimes) * 1.0e6 / 8192.0;
            result.refinements[static_cast<std::size_t>(level - 1)] = rr;
        }
        (void)sink;
    };

    auto classicStart = Clock::now();
    const auto classic = std::make_shared<OpenWorldSurface>(
        OpenWorldTerrainConfig::terrainParameters(), mapBox,
        OpenWorldTerrainConfig::kTileSize);
    const double classicFirstMs = msSince(classicStart);
    (void)classicFirstMs;
    auto classicSdf = std::static_pointer_cast<SignedDistanceFunction>(classic);
    GeneratorResult classicResult;
    classicResult.name = "Classic fBM";
    classicResult.source = "OpenWorldSurface";
    runGenerator(classicResult, classic, classicSdf,
                 static_cast<std::size_t>(OpenWorldTerrainConfig::kTiles + 1) *
                     static_cast<std::size_t>(OpenWorldTerrainConfig::kTiles + 1));

    auto fibStart = Clock::now();
    const auto fibonacci = std::make_shared<FibonacciTerrainSurface>(
        OpenWorldTerrainConfig::fibonacciParameters(), mapBox,
        OpenWorldTerrainConfig::kTileSize);
    const double fibFirstMs = msSince(fibStart);
    (void)fibFirstMs;
    auto fibSdf = std::static_pointer_cast<SignedDistanceFunction>(fibonacci);
    GeneratorResult fibResult;
    fibResult.name = "Fibonacci Curves";
    fibResult.source = "FibonacciTerrainSurface";
    runGenerator(fibResult, fibonacci, fibSdf,
                 fibonacci->network().curves().size());

    const double rssMiB =
        static_cast<double>(currentRssBytes()) / (1024.0 * 1024.0);
    std::ostringstream text;
    text << std::fixed << std::setprecision(4);
    text << "Geological terrain formation benchmark (host-dependent, g++ -O2)\n";
    text << "Sample points per pass: " << points.size()
         << " (256x256 grid over the map, 32 m spacing)\n";
    text << "Formation evaluation points: 8192 direct + 8192 per refinement\n";
    text << "sizeof(EnvironmentFieldSample)="
         << sizeof(EnvironmentFieldSample) << " B; sizeof(GeologicalFormation)="
         << sizeof(GeologicalFormation) << " B; process RSS="
         << std::setprecision(2) << rssMiB << " MiB\n";
    text << std::setprecision(4);
    text << "Direct formation heightOffsetAt: " << directOffsetNs
         << " ns/query; sample metadata: " << directMetadataNs
         << " ns/query\n\n";
    auto writeResult = [&](const GeneratorResult& r) {
        text << r.name << " (" << r.source << ")\n";
        text << "  original base construction: " << r.baseConstructionMs
             << " ms (" << r.baseNodes << " grid nodes/curves)\n";
        text << "  original baked height: " << r.baseHeightNs
             << " ns/query; original conservative SDF: " << r.baseDistanceNs
             << " ns/query\n";
        text << "  geological formation disabled: no wrapper/grid allocated (0 ms extra, 0 B extra)\n";
        for (const RefinementResult& rr : r.refinements) {
            text << "  refinement " << rr.level << " (effective "
                 << rr.level << " bands): wrapper construction "
                 << rr.constructionMs << " ms; height " << rr.heightNs
                 << " ns/query; SDF " << rr.distanceNs
                 << " ns/query; formation offset " << rr.formationOffsetNs
                 << " ns/query; metadata " << rr.metadataNs
                 << " ns/query; wrapper/grid/formation memory "
                 << rr.memoryBytes << "/" << rr.gridMemoryBytes << "/"
                 << rr.formationObjectBytes << " B; parity="
                 << (rr.deterministic ? "ok" : "FAILED") << "\n";
        }
        text << "\n";
    };
    writeResult(classicResult);
    writeResult(fibResult);
    std::cout << text.str();

    const bool ok = classicResult.deterministic && fibResult.deterministic;
    if (!outputDirectory.empty()) {
        std::ofstream log(outputDirectory + "/benchmark.txt");
        log << text.str();
        std::ofstream json(outputDirectory + "/benchmark.json");
        json << std::fixed << std::setprecision(4);
        json << "{\n";
        json << "  \"build\": \"g++ -O2\",\n";
        json << "  \"points\": " << points.size() << ",\n";
        json << "  \"formation_points\": 8192,\n";
        json << "  \"field_sample_bytes\": " << sizeof(EnvironmentFieldSample)
             << ",\n";
        json << "  \"formation_object_bytes\": " << sizeof(GeologicalFormation)
             << ",\n";
        json << "  \"direct_formation_offset_ns\": " << directOffsetNs << ",\n";
        json << "  \"direct_formation_metadata_ns\": " << directMetadataNs
             << ",\n";
        json << "  \"process_rss_mib\": " << std::setprecision(2) << rssMiB
             << ",\n";
        auto writeJson = [&](const GeneratorResult& r, bool last) {
            json << "  \"" << (r.source == "OpenWorldSurface"
                                   ? "classic_fbm"
                                   : "fibonacci")
                 << "\": {\n";
            json << std::setprecision(4);
            json << "    \"base_construction_ms\": " << r.baseConstructionMs
                 << ",\n";
            json << "    \"base_height_ns\": " << r.baseHeightNs << ",\n";
            json << "    \"base_distance_ns\": " << r.baseDistanceNs << ",\n";
            json << "    \"disabled_wrapper\": false,\n";
            json << "    \"refinements\": {\n";
            for (std::size_t i = 0; i < r.refinements.size(); ++i) {
                const RefinementResult& rr = r.refinements[i];
                json << "      \"" << rr.level << "\": {\"construction_ms\": "
                     << rr.constructionMs << ", \"height_ns\": " << rr.heightNs
                     << ", \"distance_ns\": " << rr.distanceNs
                     << ", \"formation_offset_ns\": " << rr.formationOffsetNs
                     << ", \"metadata_ns\": " << rr.metadataNs
                     << ", \"memory_bytes\": " << rr.memoryBytes
                     << ", \"grid_memory_bytes\": " << rr.gridMemoryBytes
                     << ", \"formation_object_bytes\": "
                     << rr.formationObjectBytes << ", \"parity_ok\": "
                     << (rr.deterministic ? "true" : "false") << "}"
                     << (i + 1 < r.refinements.size() ? "," : "") << "\n";
            }
            json << "    }\n";
            json << "  }" << (last ? "\n" : ",\n");
        };
        writeJson(classicResult, false);
        writeJson(fibResult, true);
        json << "}\n";
    }
    return ok ? 0 : 1;
}
