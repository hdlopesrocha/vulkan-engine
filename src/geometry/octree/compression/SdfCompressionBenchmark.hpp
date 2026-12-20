#pragma once

#include <string>
#include <vector>

#include "src/geometry/octree/compression/SdfCompressionBenchmarkResult.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfSourceTree.hpp"

// Repeatable synthetic benchmark: identical source octree and configuration
// for every algorithm, measuring actual memory/error/CPU time (no invented
// results). Covers analytic smooth fields plus planes, hills, cliffs/caves/
// tunnels, spheres, multi-primitive, high-frequency, sparse and repetitive
// workloads.
class SdfCompressionBenchmark {
public:
    static SdfSourceTree makeSyntheticSourceTree(int depth = 2);
    static SdfSourceTree makeSceneSourceTree(const std::string& scene,
                                             int depth = 2);
    static std::vector<std::string> sceneNames();
    static SdfCompressionBenchmarkResult runOnSource(
        const SdfSourceTree& source, const SdfCompressionConfig& baseConfig);
    static SdfCompressionBenchmarkResult runSynthetic(int depth = 2);
    static SdfCompressionBenchmarkResult runScene(const std::string& scene,
                                                 int depth = 2);
    static std::vector<SdfCompressionBenchmarkResult> runAllScenes(int depth = 2);
    static std::string formatTable(const SdfCompressionBenchmarkResult& result);
};
