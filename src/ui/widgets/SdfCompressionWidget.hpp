#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "src/geometry/octree/compression/SdfCompressionAlgorithm.hpp"
#include "src/geometry/octree/compression/SdfCompressionBenchmarkResult.hpp"
#include "src/geometry/octree/compression/SdfCompressionStats.hpp"
#include "src/ui/widgets/Widget.hpp"

class Scene;

// Per-scene adaptive SDF compression panel: chooses the algorithm/preset,
// exposes quality, optimizer and LOD controls, reports detailed memory,
// quality, region/payload and timing statistics, runs per-layer analysis and
// shows an in-app all-algorithm benchmark table.
class SdfCompressionWidget : public Widget {
public:
    explicit SdfCompressionWidget(std::function<Scene*()> sceneProvider);

    void render() override;

    // Optional accessors for tests/tooling.
    bool hasBenchmark() const { return hasBenchmark_; }
    const SdfCompressionBenchmarkResult& benchmark() const { return benchmark_; }
    void runBenchmark(int depth = 2);

private:
    void drawStatistics(const SdfCompressionStats& stats);
    void drawRegionAndPayloadBreakdown(const SdfCompressionStats& stats);
    void drawTimings(const SdfCompressionStats& stats);
    void drawLayerAnalysis();
    void drawBenchmark();

    std::function<Scene*()> sceneProvider_;

    int benchmarkDepth_ = 2;
    bool hasBenchmark_ = false;
    std::string benchmarkStatus_;
    SdfCompressionBenchmarkResult benchmark_;

    std::vector<std::string> analyzedLayerNames_;
    std::vector<SdfCompressionAlgorithm> analyzedLayerAlgorithms_;
    std::vector<SdfCompressionStats> analyzedLayerStats_;
};
