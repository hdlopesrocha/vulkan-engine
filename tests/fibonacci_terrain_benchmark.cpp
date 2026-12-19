// CPU benchmark for the Open World Fibonacci Curves terrain generator.
// Reports curve-network size, spatial index, generation/bake timings, height
// query cost and memory. Timings are host-dependent measurements.
//
// Build/run: scripts/bench_fibonacci_terrain.sh

#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/terrain/FibonacciCurveNetwork.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/TerrainColumnGrid.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"

namespace {

double millisSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - start)
        .count();
}

} // namespace

int main() {
    const FibonacciTerrainParameters params =
        OpenWorldTerrainConfig::fibonacciParameters();
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));

    auto t0 = std::chrono::steady_clock::now();
    const FibonacciCurveNetwork network(params);
    const double networkMs = millisSince(t0);

    int levels[5] = {0, 0, 0, 0, 0};
    for (const auto& curve : network.curves()) {
        if (curve.level >= 0 && curve.level < 5) ++levels[curve.level];
    }
    const std::size_t segments =
        network.curvePointCount() > network.curves().size()
            ? network.curvePointCount() - network.curves().size()
            : 0;
    std::printf(
        "Fibonacci network: curves=%zu segments=%zu levels=[%d,%d,%d,%d,%d] "
        "spatial_bins=%dx%d cell=%.1f m spatial_entries=%zu "
        "memory_bytes=%zu generation_ms=%.3f\n",
        network.curves().size(), segments, levels[0], levels[1], levels[2],
        levels[3], levels[4], network.spatialBinsX(), network.spatialBinsZ(),
        network.spatialCellSize(), network.spatialEntryCount(),
        network.memoryBytes(), networkMs);

    // Reproduce the bounded surface bake through the shared grid to split
    // column height sampling from slope-envelope construction.
    const FibonacciTerrainSurface unbounded(params);
    TerrainColumnGrid grid;
    double columnBakeMs = 0.0;
    double slopeMs = 0.0;
    auto tGrid = std::chrono::steady_clock::now();
    grid.bake(mapBox, params.columnSamplingResolution, unbounded,
              &columnBakeMs, &slopeMs);
    const double gridTotalMs = millisSince(tGrid);
    const std::size_t gridMemory =
        static_cast<std::size_t>(grid.width()) *
        static_cast<std::size_t>(grid.height()) * 2u * sizeof(float);
    std::printf(
        "Fibonacci column grid: nodes=%dx%d step=%.1f m "
        "height_bake_ms=%.3f slope_bounds_ms=%.3f total_grid_ms=%.3f "
        "grid_memory_bytes=%zu\n",
        grid.width(), grid.height(), grid.step(), columnBakeMs, slopeMs,
        gridTotalMs, gridMemory);

    auto tSurface = std::chrono::steady_clock::now();
    const FibonacciTerrainSurface surface(params, mapBox,
                                          params.columnSamplingResolution);
    const double surfaceMs = millisSince(tSurface);
    std::printf(
        "Fibonacci surface: total_construction_ms=%.3f max_baked_slope=%.3f\n",
        surfaceMs, surface.maxBakedSlope());

    // Baked height queries (forest/SDF/height API path) and raw network
    // height queries over a deterministic full-map lattice.
    const int gridN = 256;
    std::vector<glm::vec2> points;
    points.reserve(static_cast<std::size_t>(gridN) * gridN);
    for (int z = 0; z < gridN; ++z) {
        for (int x = 0; x < gridN; ++x) {
            points.emplace_back(
                -4096.0f + (static_cast<float>(x) + 0.5f) *
                               8192.0f / static_cast<float>(gridN),
                -4096.0f + (static_cast<float>(z) + 0.5f) *
                               8192.0f / static_cast<float>(gridN));
        }
    }
    volatile float sink = 0.0f;
    auto tBaked = std::chrono::steady_clock::now();
    float sumBaked = 0.0f;
    for (const auto& p : points) sumBaked += surface.getHeightAt(p.x, p.y);
    const double bakedMs = millisSince(tBaked);
    sink = sumBaked;

    // A bounded representative subset for raw network evaluation (raw queries
    // are much more expensive than the O(1) baked grid lookup).
    const int rawN = 96;
    auto tRaw = std::chrono::steady_clock::now();
    float sumRaw = 0.0f;
    int rawQueries = 0;
    for (int z = 0; z < rawN; ++z) {
        for (int x = 0; x < rawN; ++x) {
            const float px = -4096.0f +
                (static_cast<float>(x) + 0.5f) * 8192.0f /
                    static_cast<float>(rawN);
            const float pz = -4096.0f +
                (static_cast<float>(z) + 0.5f) * 8192.0f /
                    static_cast<float>(rawN);
            sumRaw += network.heightAt(px, pz);
            ++rawQueries;
        }
    }
    const double rawMs = millisSince(tRaw);
    sink = sumRaw + sink;
    (void)sink;

    const double bakedQueries = static_cast<double>(points.size());
    const double bakedNs = bakedMs * 1.0e6 / bakedQueries;
    const double rawNs = rawMs * 1.0e6 / static_cast<double>(rawQueries);
    std::printf(
        "Fibonacci height queries: baked_queries=%.0f baked_ms=%.3f "
        "baked_ns_per_query=%.1f raw_queries=%d raw_ms=%.3f "
        "raw_ns_per_query=%.1f\n",
        bakedQueries, bakedMs, bakedNs, rawQueries, rawMs, rawNs);

    const double totalTerrainMs =
        networkMs + columnBakeMs + slopeMs;
    std::printf(
        "Fibonacci total terrain generation: network+grid+slope_ms=%.3f "
        "estimated_memory_bytes=%zu\n",
        totalTerrainMs, network.memoryBytes() + gridMemory);

    return 0;
}
