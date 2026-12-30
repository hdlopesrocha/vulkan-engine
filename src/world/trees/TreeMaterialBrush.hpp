#pragma once

#include <array>
#include <cstddef>
#include <limits>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/math/BrushPainter.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/world/trees/TreeMaterialLookupStats.hpp"
#include "src/world/trees/TreeMaterialSelection.hpp"
#include "src/world/trees/TreeMaterialSlot.hpp"
#include "src/world/trees/TreeSegment.hpp"

namespace tree {

// Immutable position-aware BrushPainter for multi-material tree stamping.
// Built once from the complete flat tree segment span using the same model,
// radius floor and capsule filtering as TreeGeometry. paint() transforms the
// octree node centre into local tree space, traverses a deterministic fixed
// AABB BVH with a conservative scaled lower bound, and returns the brush of
// the capsule that contributes the globally nearest signed distance using the
// exact TaperedCapsuleDistanceFunction formula and lexicographic tie-break
// (distance, fixed slot priority, original segment index).
//
// Thread-safe: construction is the only mutation; queries use local state and
// never allocate, parse strings, take locks or touch shared counters.
class TreeMaterialBrush : public BrushPainter {
public:
    TreeMaterialBrush(
        std::span<const TreeSegment> allSegments, const Transformation& model,
        float radiusFloor,
        const std::array<int, kTreeMaterialSlotCount>& slotBrushes,
        float meshMinSize, bool buildLookup = true);

    // Position-aware octree path used by Octree::shape.
    int paint(const OctreeNode& o, const glm::vec3& nodeCenter) const override;
    // Node-only compatibility path: cannot recover the cube centre, so it
    // queries the world origin deterministically. Octree stamping uses the
    // position-aware overload above.
    int paint(const OctreeNode& o) const override;

    // Exact query returning the complete tuple and optional caller-owned
    // diagnostics. Returns false only when the brush is invalid/empty.
    bool query(const glm::vec3& worldPoint, TreeMaterialSelection& out,
               TreeMaterialLookupStats* stats = nullptr) const;

    bool valid() const { return validationError_.empty(); }
    const std::string& validationError() const { return validationError_; }
    std::size_t capsuleCount() const { return capsules_.size(); }
    std::size_t bvhNodeCount() const { return nodes_.size(); }
    std::size_t bvhLeafCount() const { return leafCount_; }
    bool hasSpatialIndex() const { return root_ >= 0; }

private:
    struct Capsule {
        glm::vec3 a{0.0f};
        glm::vec3 b{0.0f};
        glm::vec3 axis{0.0f};
        float r1 = 0.0f;
        float r2 = 0.0f;
        float axisLengthSquared = 0.0f;
        glm::vec3 boundsMin{0.0f};
        glm::vec3 boundsMax{0.0f};
        glm::vec3 boundsCenter{0.0f};
        TreeMaterialSlot slot = TreeMaterialSlot::Count;
        std::size_t segmentIndex = 0;
    };

    struct Node {
        glm::vec3 min{0.0f};
        glm::vec3 max{0.0f};
        int left = -1;
        int right = -1;
        std::size_t begin = 0;
        std::size_t end = 0;
    };

    int buildNode(std::size_t begin, std::size_t end);

    std::array<int, kTreeMaterialSlotCount> slotBrushes_{};
    std::vector<Capsule> capsules_;
    std::vector<std::size_t> order_;
    std::vector<Node> nodes_;
    std::size_t leafCount_ = 0;
    int root_ = -1;
    glm::quat inverseRotation_{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 scale_{1.0f};
    glm::vec3 translate_{0.0f};
    float minScale_ = 1.0f;
    std::string validationError_;
};

}  // namespace tree
