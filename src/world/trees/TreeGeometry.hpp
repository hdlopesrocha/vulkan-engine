#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/operations/MultiUnionDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/world/trees/TreeSegment.hpp"

namespace tree {

// One complete procedural tree as a single SDF: every branch segment becomes a
// tapered capsule in one owned collection, one MultiUnionDistanceFunction
// references the whole collection, and that union owns the single AABB
// enclosing the complete composite.
//
// The type is species-independent: a generator only decides which segments
// exist, and this type packs them. The union is one genuine N-input combine
// (no chain of binary unions) and the octree applies the tree once.
//
// The union references the capsules, so their addresses must stay stable:
// copying and moving are disabled. Build instances in place (guaranteed
// copy elision covers a factory returning a prvalue).
class TreeGeometry {
public:
    // Each segment with a non-zero length becomes one capsule. `radiusFloor`
    // raises both radii to at least that value (thin tips stay representable at
    // the octree leaf size); `model` maps the generator's normalized space to
    // the scene.
    TreeGeometry(std::span<const TreeSegment> segments,
                 const Transformation& model, float radiusFloor);

    TreeGeometry(const TreeGeometry&) = delete;
    TreeGeometry& operator=(const TreeGeometry&) = delete;
    TreeGeometry(TreeGeometry&&) = delete;
    TreeGeometry& operator=(TreeGeometry&&) = delete;

    // The complete tree as one multi-input union of all branch capsules.
    const MultiUnionDistanceFunction& sdf() const { return union_; }
    // The one AABB enclosing the complete union (all capsules).
    const BoundingBox& bounds() const { return union_.bounds(); }
    std::size_t shapeCount() const { return capsules_.size(); }

private:
    std::vector<TaperedCapsuleDistanceFunction> capsules_;
    MultiUnionDistanceFunction union_;
};

} // namespace tree
