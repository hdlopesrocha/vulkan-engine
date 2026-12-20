// Repeatable CPU benchmark for the adaptive SDF compression subsystem.
// Run scripts/bench_sdf_compression.sh; output is measured, never invented.
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>
#include "src/geometry/octree/compression/SdfCompressionBenchmark.hpp"
#include "src/geometry/octree/compression/SdfCompressionAlgorithm.hpp"
#include "src/geometry/octree/compression/SdfLowRankCompressor.hpp"
#include "src/geometry/octree/compression/SdfWaveletCompressor.hpp"
#include <chrono>
#include <glm/gtc/constants.hpp>
#include <cmath>
#include <functional>

int main(int argc, char** argv) {
    int depth = 2;
    std::string selected = "all";
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--depth" && i + 1 < argc) depth = std::atoi(argv[++i]);
        else if (arg == "--scene" && i + 1 < argc) selected = argv[++i];
    }
    std::vector<SdfCompressionBenchmarkResult> results;
    const bool abOnly = selected == "ab";
    if (!abOnly) {
        if (selected == "all") {
            results = SdfCompressionBenchmark::runAllScenes(depth);
        } else {
            results.push_back(SdfCompressionBenchmark::runScene(selected, depth));
        }
    }
    bool ok = abOnly || !results.empty();
    for (const auto& result : results) {
        std::cout << SdfCompressionBenchmark::formatTable(result) << "\n";
        if (result.rows.size() != kSdfCompressionAlgorithmCount) ok = false;
    }
    // Algorithm improvement A/B measurements (host timing, deterministic
    // fields). Included in the benchmark log as evidence for the report.
    auto makeVolume = [](int n, const std::function<float(const glm::vec3&)>& fn) {
        SdfVolume v(n);
        for (int z = 0; z < n; ++z)
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x)
                    v.at(x, y, z) = fn(glm::vec3(
                        static_cast<float>(x) / (n - 1),
                        static_cast<float>(y) / (n - 1),
                        static_cast<float>(z) / (n - 1)));
        return v;
    };
    auto maxDiff = [](const SdfVolume& a, const SdfVolume& b) {
        float m = 0.0f;
        const int n = std::min(a.resolution(), b.resolution());
        for (int z = 0; z < n; ++z)
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const glm::vec3 p(static_cast<float>(x) / (n - 1),
                                      static_cast<float>(y) / (n - 1),
                                      static_cast<float>(z) / (n - 1));
                    m = std::max(m, std::fabs(a.sample(p) - b.sample(p)));
                }
        return m;
    };
    std::cout << "Algorithm improvement A/B (measured on 8^3 local volumes):\n";
    SdfCompressionConfig config;
    config.applyPreset(SdfCompressionPreset::Balanced);
    SdfVolume oriented = makeVolume(8, [](const glm::vec3& p) {
        const float a = 0.5f + 0.4f * p.y;
        const float b = 0.7f + 0.25f * std::sin(3.0f * glm::pi<float>() * p.x) *
                                    std::cos(2.0f * glm::pi<float>() * p.z) +
                        0.15f * std::cos(5.0f * glm::pi<float>() * p.x);
        return a * b - 0.20f;
    });
    SdfCompressionConfig low = config;
    low.maxSdfError = 0.01f; low.rmsErrorThreshold = 0.01f;
    low.lowRankTolerance = 0.01f; low.lowRankMaxRank = 2;
    low.lowRankOrientationSearch = false;
    auto t0 = std::chrono::steady_clock::now();
    SdfLowRankModel noOrient = SdfLowRankCompressor::encode(oriented, low);
    double msNo = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    low.lowRankOrientationSearch = true;
    t0 = std::chrono::steady_clock::now();
    SdfLowRankModel withOrient = SdfLowRankCompressor::encode(oriented, low);
    double msWith = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    std::printf("LowRank orientation A/B: fixed-axis rank=%d axis=%d bytes=%llu "
                "maxErr=%.5f time=%.2fms | orientation-search rank=%d axis=%d "
                "bytes=%llu maxErr=%.5f time=%.2fms\n",
                noOrient.rank, noOrient.axis,
                static_cast<unsigned long long>(noOrient.memoryBytes()),
                maxDiff(oriented, SdfLowRankCompressor::reconstruct(noOrient)),
                msNo, withOrient.rank, withOrient.axis,
                static_cast<unsigned long long>(withOrient.memoryBytes()),
                maxDiff(oriented, SdfLowRankCompressor::reconstruct(withOrient)),
                msWith);
    SdfVolume smooth = makeVolume(8, [](const glm::vec3& p) {
        const float r2 = glm::dot(p - glm::vec3(0.4f), p - glm::vec3(0.4f));
        return 0.35f * p.x + 0.25f * p.y + 0.10f * p.z - 0.35f +
               0.12f * std::exp(-20.0f * r2);
    });
    SdfCompressionConfig wave = config;
    wave.maxSdfError = 0.04f; wave.rmsErrorThreshold = 0.02f;
    wave.waveletThreshold = 0.01f; wave.waveletLevels = 3;
    wave.waveletPruneRedundant = false;
    t0 = std::chrono::steady_clock::now();
    SdfWaveletModel unpruned = SdfWaveletCompressor::encode(smooth, wave);
    double msUnpruned = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    wave.waveletPruneRedundant = true;
    t0 = std::chrono::steady_clock::now();
    SdfWaveletModel pruned = SdfWaveletCompressor::encode(smooth, wave);
    double msPruned = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    std::printf("Wavelet pruning A/B: disabled entries=%zu bytes=%llu maxErr=%.5f "
                "time=%.2fms | enabled entries=%zu bytes=%llu maxErr=%.5f "
                "time=%.2fms\n",
                unpruned.positions.size(),
                static_cast<unsigned long long>(unpruned.memoryBytes()),
                maxDiff(smooth, SdfWaveletCompressor::reconstruct(unpruned)),
                msUnpruned, pruned.positions.size(),
                static_cast<unsigned long long>(pruned.memoryBytes()),
                maxDiff(smooth, SdfWaveletCompressor::reconstruct(pruned)),
                msPruned);
    return ok ? 0 : 1;
}
