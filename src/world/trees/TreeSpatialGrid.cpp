#include "src/world/trees/TreeSpatialGrid.hpp"

#include <algorithm>
#include <cmath>

namespace tree {
namespace {

constexpr int kMaxGridCellsPerAxis = 64;

} // namespace

void TreeSpatialGrid::reset(const glm::vec3& boundsMin,
                            const glm::vec3& boundsMax, float cellSize) {
    clear();
    const glm::vec3 extent = boundsMax - boundsMin;
    const float maxExtent = std::max(extent.x, std::max(extent.y, extent.z));
    if (!(maxExtent > 1.0e-6f) || !(cellSize > 1.0e-6f)) return;
    boundsMin_ = boundsMin;
    boundsMax_ = boundsMax;
    cellSize_ = std::max(cellSize, maxExtent /
                                       static_cast<float>(kMaxGridCellsPerAxis));
    dims_ = glm::ivec3(
        std::clamp(static_cast<int>(std::ceil(extent.x / cellSize_)), 1,
                   kMaxGridCellsPerAxis),
        std::clamp(static_cast<int>(std::ceil(extent.y / cellSize_)), 1,
                   kMaxGridCellsPerAxis),
        std::clamp(static_cast<int>(std::ceil(extent.z / cellSize_)), 1,
                   kMaxGridCellsPerAxis));
    const std::size_t cells = static_cast<std::size_t>(dims_.x) *
                              static_cast<std::size_t>(dims_.y) *
                              static_cast<std::size_t>(dims_.z);
    head_.assign(cells, -1);
}

void TreeSpatialGrid::clear() {
    head_.clear();
    next_.clear();
    positions_.clear();
    dims_ = glm::ivec3(0);
    cellSize_ = 0.0f;
}

glm::ivec3 TreeSpatialGrid::cellCoord(const glm::vec3& p) const {
    const glm::vec3 q = (p - boundsMin_) / std::max(cellSize_, 1.0e-6f);
    return glm::ivec3(static_cast<int>(std::floor(q.x)),
                      static_cast<int>(std::floor(q.y)),
                      static_cast<int>(std::floor(q.z)));
}

int TreeSpatialGrid::cellIndex(const glm::ivec3& c) const {
    return (c.z * dims_.y + c.y) * dims_.x + c.x;
}

void TreeSpatialGrid::insert(std::uint32_t index, const glm::vec3& position) {
    if (head_.empty()) return;
    const glm::ivec3 c = cellCoord(position);
    if (c.x < 0 || c.y < 0 || c.z < 0 ||
        c.x >= dims_.x || c.y >= dims_.y || c.z >= dims_.z) {
        return;
    }
    if (index >= next_.size()) {
        next_.resize(static_cast<std::size_t>(index) + 1u, -1);
        positions_.resize(static_cast<std::size_t>(index) + 1u,
                          glm::vec3(0.0f));
    }
    positions_[index] = position;
    const int cell = cellIndex(c);
    next_[index] = head_[static_cast<std::size_t>(cell)];
    head_[static_cast<std::size_t>(cell)] = static_cast<int>(index);
}

bool TreeSpatialGrid::hasWithin(const glm::vec3& position, float radius,
                                const std::vector<glm::vec3>& points) const {
    if (!(radius > 0.0f)) return false;
    const float radius2 = radius * radius;
    bool found = false;
    forEachNear(position, radius, [&](std::uint32_t index) {
        if (found || index >= points.size()) return;
        const glm::vec3 d = points[index] - position;
        if (glm::dot(d, d) < radius2) found = true;
    });
    return found;
}

float TreeSpatialGrid::densityWithin(const glm::vec3& position, float radius,
                                     const std::vector<glm::vec3>& points) const {
    if (!(radius > 0.0f)) return 0.0f;
    float sum = 0.0f;
    forEachNear(position, radius, [&](std::uint32_t index) {
        if (index >= points.size()) return;
        const float d = glm::length(points[index] - position);
        if (d < radius) sum += 1.0f - d / radius;
    });
    return sum;
}

} // namespace tree
