#pragma once

#include "src/geometry/octree/compression/SdfCompressionBenchmarkResult.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfSourceTree.hpp"

// Repeatable synthetic benchmark: identical source octree and configuration
// for every algorithm, measuring actual memory/error/CPU time (no invented
// results). GPU timings are outside this CPU-only benchmark and are reported
// separately by the renderer profiling path.
class SdfCompressionBenchmark {
public:
    static SdfSourceTree makeSyntheticSourceTree(int depth = 2);
    static SdfCompressionBenchmarkResult runOnSource(
        const SdfSourceTree& source, const SdfCompressionConfig& baseConfig);
    static SdfCompressionBenchmarkResult runSynthetic(int depth = 2);
    static std::string formatTable(const SdfCompressionBenchmarkResult& result);
};
