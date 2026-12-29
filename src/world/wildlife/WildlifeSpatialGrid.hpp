#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"

// Uniform-grid spatial partition for local wildlife perception, group
// cohesion, predator/prey and obstacle queries. Avoids all-to-all scans and
// has no mutable global state.
class WildlifeSpatialGrid {
public:
    void build(const std::vector<glm::vec2>& positions,
               const BoundingBox& bounds, float cellSizeMeters);
    void clear();
    void query(float x, float z, float radiusMeters,
               std::vector<std::uint32_t>& outIndices) const;
    std::size_t cellCount() const { return cells_.size(); }
    float cellSize() const { return cellSize_; }
    std::size_t itemCount() const { return itemCount_; }

private:
    BoundingBox bounds_;
    float cellSize_ = 64.0f;
    int cols_ = 0;
    int rows_ = 0;
    std::size_t itemCount_ = 0u;
    std::vector<std::vector<std::uint32_t>> cells_;
};
