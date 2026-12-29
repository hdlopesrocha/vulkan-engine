#pragma once

#include <iostream>
#include <memory>
#include <string>
#include <utility>

#include <glm/glm.hpp>

#include "src/core/math/BrushPainter.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/composition/BrushPrimitiveFactory.hpp"
#include "src/geometry/sdf/composition/CompositePrimitive.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/SvgShape.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"

// Vulkan-free helpers shared by the brush preview, the CPU apply path and the
// undo history. The primitive switch itself is delegated to the existing
// src/geometry/sdf/composition factory so there is only one type-dispatch table.
namespace app::brush {

// Parsed-SVG cache keyed by the path as typed in the widget; failed loads are
// cached as null so a broken file logs once.
std::shared_ptr<const SvgShape> loadSvgShapeCached(const std::string& path,
                                                   std::string* error = nullptr);

// Construct the primitive for `entry` and call `callback` with it. Sweep mode
// wraps the current and previous placements in SweepSignedDistanceFunction.
template <typename Fn>
void forEachBrushSDF(const BrushEntry& entry, const Transformation& model,
                     const glm::vec3& sweepStart, float minSize,
                     const char* logPrefix, Fn&& callback) {
    CompositePrimitive primitive = compositePrimitiveFromEntry(entry);
    forEachBrushSdfPrimitive(
        primitive, model, sweepStart, minSize, &loadSvgShapeCached,
        [&](std::unique_ptr<SignedDistanceFunction> fn) {
            if (fn) callback(*fn);
            else if (logPrefix)
                std::cerr << logPrefix << " unknown/unreadable SDF brush" << std::endl;
        });
}

// Wrap the primitive in the selected effect (if any) and apply it to the octree.
// `uvScale` is the triplanar texel frequency painted onto rewritten nodes; the
// caller supplies the active scene's sceneConfiguration.painterScale so brush
// edits match the authored terrain (0.01 preserves the historical 100 m cycle).
void applyBrushWithEffect(const BrushEntry& entry, SignedDistanceFunction& func,
                          Octree& octree, const SignedDistanceOperation& op,
                          const Transformation& model, const BrushPainter& brush,
                          const Simplifier& simplifier,
                          Octree::OctreeNodeDataHandler& updateHandler,
                          Octree::OctreeNodeDataHandler& deleteHandler,
                          glm::vec2 uvScale = glm::vec2(0.01f));

BoundingSphere brushEntryBounds(const BrushEntry& entry, const glm::vec3& sweepStart);
BoundingSphere unionBoundingSpheres(const BoundingSphere& a, const BoundingSphere& b);
void computeBrushBounds(const BrushEntry& entry, const glm::vec3& sweepStart,
                        glm::vec3& boundsCenter, float& boundsRadius);

} // namespace app::brush
