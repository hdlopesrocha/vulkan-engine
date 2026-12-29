#include "src/world/wildlife/WildlifeSpatialGrid.hpp"

#include <algorithm>
#include <cmath>

void WildlifeSpatialGrid::build(const std::vector<glm::vec2>& positions,
                                const BoundingBox& bounds,
                                float cellSizeMeters) {
    bounds_ = bounds;
    cellSize_ = std::isfinite(cellSizeMeters)
        ? std::clamp(cellSizeMeters, 1.0f, 4096.0f) : 64.0f;
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    cols_ = std::max(1, static_cast<int>(std::ceil(
        std::max(1.0f, mx.x - mn.x) / cellSize_)));
    rows_ = std::max(1, static_cast<int>(std::ceil(
        std::max(1.0f, mx.z - mn.z) / cellSize_)));
    const std::size_t n = static_cast<std::size_t>(cols_) *
                          static_cast<std::size_t>(rows_);
    if (cells_.size() != n) cells_.assign(n, {});
    else for (auto& c : cells_) c.clear();
    itemCount_ = 0u;
    for (std::uint32_t i = 0; i < positions.size(); ++i) {
        const glm::vec2 p = positions[i];
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) continue;
        const int col = std::clamp(
            static_cast<int>(std::floor((p.x - mn.x) / cellSize_)), 0,
            cols_ - 1);
        const int row = std::clamp(
            static_cast<int>(std::floor((p.y - mn.z) / cellSize_)), 0,
            rows_ - 1);
        cells_[static_cast<std::size_t>(row) * static_cast<std::size_t>(cols_) +
               static_cast<std::size_t>(col)].push_back(i);
        ++itemCount_;
    }
}

void WildlifeSpatialGrid::clear() {
    cells_.clear();
    cols_ = rows_ = 0;
    itemCount_ = 0u;
}

void WildlifeSpatialGrid::query(float x, float z, float radiusMeters,
                                std::vector<std::uint32_t>& outIndices) const {
    outIndices.clear();
    if (cells_.empty() || !std::isfinite(x) || !std::isfinite(z)) return;
    const float radius = std::max(0.0f, std::isfinite(radiusMeters)
                                           ? radiusMeters : 0.0f);
    const glm::vec3 mn = bounds_.getMin();
    const int minCol = std::clamp(
        static_cast<int>(std::floor((x - radius - mn.x) / cellSize_)), 0,
        cols_ - 1);
    const int maxCol = std::clamp(
        static_cast<int>(std::floor((x + radius - mn.x) / cellSize_)), 0,
        cols_ - 1);
    const int minRow = std::clamp(
        static_cast<int>(std::floor((z - radius - mn.z) / cellSize_)), 0,
        rows_ - 1);
    const int maxRow = std::clamp(
        static_cast<int>(std::floor((z + radius - mn.z) / cellSize_)), 0,
        rows_ - 1);
    for (int row = minRow; row <= maxRow; ++row) {
        for (int col = minCol; col <= maxCol; ++col) {
            const auto& bucket =
                cells_[static_cast<std::size_t>(row) *
                           static_cast<std::size_t>(cols_) +
                       static_cast<std::size_t>(col)];
            for (std::uint32_t i : bucket) outIndices.push_back(i);
        }
    }
}
