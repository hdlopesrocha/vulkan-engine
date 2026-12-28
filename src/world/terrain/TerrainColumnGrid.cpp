#include "src/world/terrain/TerrainColumnGrid.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <thread>

#include "src/core/math/HeightFunction.hpp"

void TerrainColumnGrid::bake(const BoundingBox& mapBounds,
                             float columnStep,
                             const HeightFunction& heightFunction,
                             double* outBakeMs,
                             double* outSlopeMs) {
    if (outBakeMs) *outBakeMs = 0.0;
    if (outSlopeMs) *outSlopeMs = 0.0;
    const auto startClock = std::chrono::steady_clock::now();
    heights_.clear();
    slopeMax_.clear();
    gridWidth_ = 0;
    gridHeight_ = 0;
    gridStep_ = 0.0f;
    probeRadius_ = 0.0f;
    globalMaxSlope_ = 0.0f;
    if (!(columnStep > 0.0f)) return;

    const glm::vec3 min = mapBounds.getMin();
    const glm::vec3 max = mapBounds.getMax();
    const float width = max.x - min.x;
    const float depth = max.z - min.z;
    if (!(width > 0.0f) || !(depth > 0.0f)) return;

    gridMin_ = glm::vec2(min.x, min.z);
    gridStep_ = columnStep;
    gridWidth_ = static_cast<int>(std::ceil(width / columnStep)) + 1;
    gridHeight_ = static_cast<int>(std::ceil(depth / columnStep)) + 1;
    if (gridWidth_ < 2 || gridHeight_ < 2) return;

    std::vector<float> heights(static_cast<std::size_t>(gridWidth_) *
                               static_cast<std::size_t>(gridHeight_));
    const int rows = gridHeight_;
    std::atomic<int> nextRow{0};
    const unsigned hardware = std::thread::hardware_concurrency();
    const unsigned workerCount = std::clamp(
        hardware == 0 ? 1u : hardware, 1u,
        static_cast<unsigned>(rows));
    auto work = [&]() {
        for (;;) {
            const int row = nextRow.fetch_add(1, std::memory_order_relaxed);
            if (row >= rows) break;
            const float z = gridMin_.y + static_cast<float>(row) * gridStep_;
            const std::size_t base = static_cast<std::size_t>(row) *
                                     static_cast<std::size_t>(gridWidth_);
            for (int col = 0; col < gridWidth_; ++col) {
                const float x = gridMin_.x +
                                static_cast<float>(col) * gridStep_;
                heights[base + static_cast<std::size_t>(col)] =
                    heightFunction.getHeightAt(x, z);
            }
        }
    };
    if (workerCount <= 1) {
        work();
    } else {
        std::vector<std::thread> workers;
        workers.reserve(workerCount);
        for (unsigned i = 0; i < workerCount; ++i)
            workers.emplace_back(work);
        for (std::thread& worker : workers) worker.join();
    }

    heights_ = std::move(heights);
    const auto slopeStart = std::chrono::steady_clock::now();
    if (outBakeMs) {
        *outBakeMs = std::chrono::duration<double, std::milli>(
            slopeStart - startClock).count();
    }
    bakeSlopeBounds();
    if (outSlopeMs) {
        *outSlopeMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - slopeStart).count();
    }
}

bool TerrainColumnGrid::bakeFromHeights(const BoundingBox& mapBounds,
                                        float columnStep,
                                        std::vector<float>&& heights,
                                        double* outSlopeMs) {
    if (outSlopeMs) *outSlopeMs = 0.0;
    heights_.clear();
    slopeMax_.clear();
    gridWidth_ = 0;
    gridHeight_ = 0;
    gridStep_ = 0.0f;
    probeRadius_ = 0.0f;
    globalMaxSlope_ = 0.0f;
    if (!(columnStep > 0.0f)) return false;

    const glm::vec3 min = mapBounds.getMin();
    const glm::vec3 max = mapBounds.getMax();
    const float width = max.x - min.x;
    const float depth = max.z - min.z;
    if (!(width > 0.0f) || !(depth > 0.0f)) return false;

    const int gridWidth =
        static_cast<int>(std::ceil(width / columnStep)) + 1;
    const int gridHeight =
        static_cast<int>(std::ceil(depth / columnStep)) + 1;
    if (gridWidth < 2 || gridHeight < 2) return false;
    const std::size_t expected =
        static_cast<std::size_t>(gridWidth) *
        static_cast<std::size_t>(gridHeight);
    if (heights.size() != expected) return false;

    gridMin_ = glm::vec2(min.x, min.z);
    gridStep_ = columnStep;
    gridWidth_ = gridWidth;
    gridHeight_ = gridHeight;
    heights_ = std::move(heights);
    const auto slopeStart = std::chrono::steady_clock::now();
    bakeSlopeBounds();
    if (outSlopeMs) {
        *outSlopeMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - slopeStart).count();
    }
    return true;
}

bool TerrainColumnGrid::replaceHeights(std::vector<float>&& heights,
                                       double* outSlopeMs) {
    if (outSlopeMs) *outSlopeMs = 0.0;
    if (heights_.empty()) return false;
    const std::size_t expected =
        static_cast<std::size_t>(gridWidth_) *
        static_cast<std::size_t>(gridHeight_);
    if (heights.size() != expected) return false;
    heights_ = std::move(heights);
    const auto slopeStart = std::chrono::steady_clock::now();
    bakeSlopeBounds();
    if (outSlopeMs) {
        *outSlopeMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - slopeStart).count();
    }
    return true;
}

bool TerrainColumnGrid::replaceHeightsInRegion(
    std::vector<float>&& heights, int minCol, int minRow, int maxCol,
    int maxRow, double* outSlopeMs) {
    if (outSlopeMs) *outSlopeMs = 0.0;
    if (heights_.empty() || slopeMax_.empty()) return false;
    const std::size_t expected =
        static_cast<std::size_t>(gridWidth_) *
        static_cast<std::size_t>(gridHeight_);
    if (heights.size() != expected) return false;
    heights_ = std::move(heights);
    const auto slopeStart = std::chrono::steady_clock::now();
    minCol = std::clamp(minCol, 0, gridWidth_ - 1);
    maxCol = std::clamp(maxCol, 0, gridWidth_ - 1);
    minRow = std::clamp(minRow, 0, gridHeight_ - 1);
    maxRow = std::clamp(maxRow, 0, gridHeight_ - 1);
    const int cellsW = gridWidth_ - 1;
    const int cellsH = gridHeight_ - 1;
    if (minCol > maxCol || minRow > maxRow || cellsW < 1 || cellsH < 1) {
        if (outSlopeMs) {
            *outSlopeMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - slopeStart).count();
        }
        return true;
    }
    const float invStep = 1.0f / gridStep_;
    const std::size_t nodeStride = static_cast<std::size_t>(gridWidth_);
    // Nodes whose height changed affect adjacent cells [minCol-1..maxCol],
    // and each slope-bound probe window spans +/-pad cells around a node.
    const int cellsRadius = static_cast<int>(
        std::ceil((4.0f * gridStep_ + 1.41421356237f * gridStep_) /
                  gridStep_)) + 1;
    const int pad = cellsRadius;
    const int affectedCellC0 = std::max(0, minCol - 1);
    const int affectedCellC1 = std::min(cellsW - 1, maxCol);
    const int affectedCellR0 = std::max(0, minRow - 1);
    const int affectedCellR1 = std::min(cellsH - 1, maxRow);
    const int nodeC0 = std::max(0, affectedCellC0 - pad);
    const int nodeC1 = std::min(gridWidth_ - 1, affectedCellC1 + pad);
    const int nodeR0 = std::max(0, affectedCellR0 - pad);
    const int nodeR1 = std::min(gridHeight_ - 1, affectedCellR1 + pad);
    const int cellColStart = std::max(0, nodeC0 - pad);
    const int cellColEnd = std::min(cellsW - 1, nodeC1 + pad);
    const int cellRowStart = std::max(0, nodeR0 - pad);
    const int cellRowEnd = std::min(cellsH - 1, nodeR1 + pad);
    const int localCellsW = cellColEnd - cellColStart + 1;
    const int localCellsH = cellRowEnd - cellRowStart + 1;
    const int localNodesW = nodeC1 - nodeC0 + 1;
    const int localNodesH = nodeR1 - nodeR0 + 1;
    std::vector<float> localCellSlope(
        static_cast<std::size_t>(localCellsW) *
        static_cast<std::size_t>(localCellsH));
    auto cellSlopeAt = [&](int col, int row) -> float {
        const std::size_t r0 = static_cast<std::size_t>(row) * nodeStride;
        const std::size_t r1 = r0 + nodeStride;
        const std::size_t c = static_cast<std::size_t>(col);
        const float h00 = heights_[r0 + c];
        const float h10 = heights_[r0 + c + 1];
        const float h01 = heights_[r1 + c];
        const float h11 = heights_[r1 + c + 1];
        const float slopeX =
            std::max(std::abs(h10 - h00), std::abs(h11 - h01)) * invStep;
        const float slopeZ =
            std::max(std::abs(h01 - h00), std::abs(h11 - h10)) * invStep;
        return std::sqrt(slopeX * slopeX + slopeZ * slopeZ);
    };
    for (int row = 0; row < localCellsH; ++row) {
        const int cellRow = cellRowStart + row;
        const std::size_t base =
            static_cast<std::size_t>(row) *
            static_cast<std::size_t>(localCellsW);
        for (int col = 0; col < localCellsW; ++col) {
            localCellSlope[base + static_cast<std::size_t>(col)] =
                cellSlopeAt(cellColStart + col, cellRow);
        }
    }
    std::vector<float> localRowMax(
        static_cast<std::size_t>(localCellsH) *
        static_cast<std::size_t>(localNodesW));
    for (int cellRow = 0; cellRow < localCellsH; ++cellRow) {
        const std::size_t cellBase =
            static_cast<std::size_t>(cellRow) *
            static_cast<std::size_t>(localCellsW);
        const std::size_t outBase =
            static_cast<std::size_t>(cellRow) *
            static_cast<std::size_t>(localNodesW);
        for (int nodeCol = 0; nodeCol < localNodesW; ++nodeCol) {
            const int col = nodeC0 + nodeCol;
            const int begin = std::max(0, col - pad);
            const int end = std::min(cellsW - 1, col + pad);
            float best = 0.0f;
            for (int c = begin; c <= end; ++c) {
                best = std::max(
                    best, localCellSlope[cellBase +
                                         static_cast<std::size_t>(
                                             c - cellColStart)]);
            }
            localRowMax[outBase + static_cast<std::size_t>(nodeCol)] = best;
        }
    }
    for (int nodeRow = 0; nodeRow < localNodesH; ++nodeRow) {
        const int row = nodeR0 + nodeRow;
        const int begin = std::max(0, row - pad);
        const int end = std::min(cellsH - 1, row + pad);
        const std::size_t outRow =
            static_cast<std::size_t>(row) * nodeStride;
        for (int nodeCol = 0; nodeCol < localNodesW; ++nodeCol) {
            float best = 0.0f;
            for (int r = begin; r <= end; ++r) {
                best = std::max(
                    best,
                    localRowMax[
                        static_cast<std::size_t>(r - cellRowStart) *
                            static_cast<std::size_t>(localNodesW) +
                        static_cast<std::size_t>(nodeCol)]);
            }
            slopeMax_[outRow +
                      static_cast<std::size_t>(nodeC0 + nodeCol)] = best;
        }
    }
    // Global fallback slope is a simple max over the updated envelope. It is
    // kept exact after a decrease, so rescan it (linear, no recomputation).
    float globalMax = 0.0f;
    for (float value : slopeMax_) globalMax = std::max(globalMax, value);
    globalMaxSlope_ = globalMax;
    if (outSlopeMs) {
        *outSlopeMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - slopeStart).count();
    }
    return true;
}

std::size_t TerrainColumnGrid::memoryBytes() const {
    return sizeof(*this) +
        heights_.capacity() * sizeof(float) +
        slopeMax_.capacity() * sizeof(float);
}

void TerrainColumnGrid::bakeSlopeBounds() {
    slopeMax_.clear();
    probeRadius_ = 0.0f;
    globalMaxSlope_ = 0.0f;
    if (heights_.empty() || !(gridStep_ > 0.0f)) return;
    const int cellsW = gridWidth_ - 1;
    const int cellsH = gridHeight_ - 1;
    if (cellsW < 1 || cellsH < 1) return;

    const std::size_t cellStride = static_cast<std::size_t>(cellsW);
    const std::size_t nodeStride = static_cast<std::size_t>(gridWidth_);
    std::vector<float> cellSlope(static_cast<std::size_t>(cellsW) *
                                 static_cast<std::size_t>(cellsH));
    const float invStep = 1.0f / gridStep_;
    for (int row = 0; row < cellsH; ++row) {
        const std::size_t r0 = static_cast<std::size_t>(row) * nodeStride;
        const std::size_t r1 = r0 + nodeStride;
        for (int col = 0; col < cellsW; ++col) {
            const float h00 = heights_[r0 + static_cast<std::size_t>(col)];
            const float h10 = heights_[r0 + static_cast<std::size_t>(col) + 1];
            const float h01 = heights_[r1 + static_cast<std::size_t>(col)];
            const float h11 = heights_[r1 + static_cast<std::size_t>(col) + 1];
            // Bilinear H has constant-x and constant-z slopes that are convex
            // combinations of the two opposite edge differences, so the
            // maximum gradient magnitude over the cell is bounded by these
            // per-axis maxima.
            const float slopeX =
                std::max(std::abs(h10 - h00), std::abs(h11 - h01)) * invStep;
            const float slopeZ =
                std::max(std::abs(h01 - h00), std::abs(h11 - h10)) * invStep;
            cellSlope[static_cast<std::size_t>(row) * cellStride +
                      static_cast<std::size_t>(col)] =
                std::sqrt(slopeX * slopeX + slopeZ * slopeZ);
        }
    }

    // Any nearest-surface point within `radius` horizontally lies along a
    // segment whose cells are inside this probe disk. Scaling the vertical
    // gap by sqrt(1 + maxSlope^2) is then a lower bound on the 3D distance to
    // the surface; clamping that bound to `radius` stays conservative when the
    // nearest point is farther than the probe disk.
    const float radius = 4.0f * gridStep_;
    probeRadius_ = radius;
    const int pad = static_cast<int>(std::ceil(
                        (radius + 1.41421356237f * gridStep_) / gridStep_)) + 1;

    // Separable sliding-window maximum over the cell grid, evaluated at the
    // grid nodes. Each node's bound covers the Chebyshev pad neighborhood of
    // cells, so the bilinear interpolation of the four cell-corner node
    // bounds is itself an upper bound over the probe disk of any point in the
    // cell.
    std::vector<float> rowMax(static_cast<std::size_t>(gridWidth_) *
                              static_cast<std::size_t>(cellsH));
    for (int row = 0; row < cellsH; ++row) {
        const std::size_t cellRow = static_cast<std::size_t>(row) * cellStride;
        const std::size_t outRow = static_cast<std::size_t>(row) * nodeStride;
        for (int col = 0; col < gridWidth_; ++col) {
            const int begin = std::max(0, col - pad);
            const int end = std::min(cellsW - 1, col + pad);
            float best = 0.0f;
            for (int c = begin; c <= end; ++c) {
                best = std::max(best,
                                cellSlope[cellRow + static_cast<std::size_t>(c)]);
            }
            rowMax[outRow + static_cast<std::size_t>(col)] = best;
        }
    }
    slopeMax_.assign(static_cast<std::size_t>(gridWidth_) *
                         static_cast<std::size_t>(gridHeight_),
                     0.0f);
    for (int row = 0; row < gridHeight_; ++row) {
        const int begin = std::max(0, row - pad);
        const int end = std::min(cellsH - 1, row + pad);
        const std::size_t outRow = static_cast<std::size_t>(row) * nodeStride;
        for (int col = 0; col < gridWidth_; ++col) {
            float best = 0.0f;
            for (int r = begin; r <= end; ++r) {
                best = std::max(
                    best, rowMax[static_cast<std::size_t>(r) * nodeStride +
                                 static_cast<std::size_t>(col)]);
            }
            slopeMax_[outRow + static_cast<std::size_t>(col)] = best;
            globalMaxSlope_ = std::max(globalMaxSlope_, best);
        }
    }
}

bool TerrainColumnGrid::heightAt(float x, float z, float& height) const {
    float slope = 0.0f;
    return columnAt(x, z, height, slope);
}

bool TerrainColumnGrid::columnAt(float x, float z, float& height,
                                 float& slope) const {
    if (heights_.empty() || !(gridStep_ > 0.0f)) return false;
    const float gx = (x - gridMin_.x) / gridStep_;
    const float gz = (z - gridMin_.y) / gridStep_;
    const float maxX = static_cast<float>(gridWidth_ - 1);
    const float maxZ = static_cast<float>(gridHeight_ - 1);
    if (!(gx >= 0.0f && gx <= maxX && gz >= 0.0f && gz <= maxZ)) {
        return false;
    }
    const int col0 = std::min(static_cast<int>(std::floor(gx)),
                              gridWidth_ - 2);
    const int row0 = std::min(static_cast<int>(std::floor(gz)),
                              gridHeight_ - 2);
    const std::size_t rowStride = static_cast<std::size_t>(gridWidth_);
    const std::size_t i00 = static_cast<std::size_t>(row0) * rowStride +
                            static_cast<std::size_t>(col0);
    const float tx = std::clamp(gx - static_cast<float>(col0), 0.0f, 1.0f);
    const float tz = std::clamp(gz - static_cast<float>(row0), 0.0f, 1.0f);
    const float h00 = heights_[i00];
    const float h10 = heights_[i00 + 1];
    const float h01 = heights_[i00 + rowStride];
    const float h11 = heights_[i00 + rowStride + 1];
    const float hx0 = h00 + (h10 - h00) * tx;
    const float hx1 = h01 + (h11 - h01) * tx;
    height = hx0 + (hx1 - hx0) * tz;
    if (!slopeMax_.empty()) {
        const float s00 = slopeMax_[i00];
        const float s10 = slopeMax_[i00 + 1];
        const float s01 = slopeMax_[i00 + rowStride];
        const float s11 = slopeMax_[i00 + rowStride + 1];
        const float sx0 = s00 + (s10 - s00) * tx;
        const float sx1 = s01 + (s11 - s01) * tx;
        slope = sx0 + (sx1 - sx0) * tz;
    } else {
        slope = 0.0f;
    }
    return true;
}

float TerrainColumnGrid::conservativeDistance(float x, float z,
                                               float y) const {
    float height = 0.0f;
    float slope = 0.0f;
    if (!columnAt(x, z, height, slope)) {
        // The caller should use its own out-of-grid fallback; keep this
        // conservative and finite rather than returning NaN.
        return 0.0f;
    }
    const float gap = y - height;
    // Near the surface, the vertical gap divided by the local maximum slope
    // bound is the signed distance to the tangent plane, and the slope bound
    // keeps it a conservative lower bound on the true 3D distance. Clamping
    // to the probe radius covers points whose nearest surface lies outside
    // the probe disk without ever overestimating the distance.
    const float scaled = std::abs(gap) / std::sqrt(1.0f + slope * slope);
    const float magnitude = std::min(scaled, probeRadius_);
    return gap >= 0.0f ? magnitude : -magnitude;
}
