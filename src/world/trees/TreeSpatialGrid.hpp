#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace tree {

// Focused uniform-grid spatial accelerator for CPU tree generation: blue-noise
// minimum separation, branch competition and local density/packing queries.
// Dense head/next arrays avoid per-cell vector allocations and all-pairs scans.
class TreeSpatialGrid {
public:
    void reset(const glm::vec3& boundsMin, const glm::vec3& boundsMax,
               float cellSize);
    void clear();
    void insert(std::uint32_t index, const glm::vec3& position);

    // Calls fn(index) for every inserted point whose cell is within `radius`
    // of `position`. Returns false if the grid is uninitialized or degenerate.
    template <typename Fn>
    bool forEachNear(const glm::vec3& position, float radius, Fn&& fn) const {
        if (head_.empty() || cellSize_ <= 0.0f) return false;
        const glm::ivec3 lo = cellCoord(position - glm::vec3(radius));
        const glm::ivec3 hi = cellCoord(position + glm::vec3(radius));
        for (int z = lo.z; z <= hi.z; ++z) {
            for (int y = lo.y; y <= hi.y; ++y) {
                for (int x = lo.x; x <= hi.x; ++x) {
                    if (x < 0 || y < 0 || z < 0 ||
                        x >= dims_.x || y >= dims_.y || z >= dims_.z) {
                        continue;
                    }
                    const int cell = (z * dims_.y + y) * dims_.x + x;
                    for (int i = head_[static_cast<std::size_t>(cell)]; i >= 0;
                         i = next_[static_cast<std::size_t>(i)]) {
                        fn(static_cast<std::uint32_t>(i));
                    }
                }
            }
        }
        return true;
    }

    bool hasWithin(const glm::vec3& position, float radius,
                   const std::vector<glm::vec3>& points) const;
    float densityWithin(const glm::vec3& position, float radius,
                        const std::vector<glm::vec3>& points) const;
    bool valid() const { return !head_.empty(); }

private:
    glm::ivec3 cellCoord(const glm::vec3& p) const;
    int cellIndex(const glm::ivec3& c) const;

    glm::vec3 boundsMin_{0.0f};
    glm::vec3 boundsMax_{0.0f};
    glm::ivec3 dims_{0};
    float cellSize_ = 0.0f;
    std::vector<int> head_;
    std::vector<int> next_;
    std::vector<glm::vec3> positions_;
};

} // namespace tree
