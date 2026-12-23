#include "src/world/trees/TreeHandler.hpp"

#include <algorithm>
#include <cmath>

#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"

namespace tree {

namespace {

// Keep knife-thin tips representable at coarse leaf sizes: a branch thinner
// than ~half a leaf can fall between SDF corner samples and visually
// disconnect. This only raises radii, never lowers them.
float radiusFloorFor(const Transformation& model, float meshMinSize) {
    const float minSize = std::max(0.01f, meshMinSize);
    const float maxScale = std::max(
        {std::abs(model.scale.x), std::abs(model.scale.y),
         std::abs(model.scale.z), 1e-4f});
    return (minSize * 0.5f) / maxScale;
}

} // namespace

TreeGeometry TreeHandler::buildGeometry(const Transformation& model) const {
    std::vector<TreeSegment> all = segments();
    const std::vector<TreeSegment> roots = rootSegments();
    all.insert(all.end(), roots.begin(), roots.end());
    const std::vector<TreeSegment> details = generator.detailSegments;
    all.insert(all.end(), details.begin(), details.end());
    return TreeGeometry(all, model,
                        radiusFloorFor(model, params.meshMinSize));
}


void TreeHandler::applyToOctree(Octree& octree,
                                Octree::OctreeNodeDataHandler& updateHandler,
                                Octree::OctreeNodeDataHandler& deleteHandler,
                                const Transformation& model,
                                int materialIndex,
                                const Simplifier& simplifier,
                                glm::vec2 uvScale) const {
    const TreeGeometry geometry = buildGeometry(model);
    if (geometry.shapeCount() == 0) return;
    const float minSize = std::max(0.01f, params.meshMinSize);
    // One apply for the complete tree. The union's own AABB/BVH bound the
    // traversal and its distance queries, so the octree never evaluates every
    // branch at every voxel.
    octree.apply(AddSignedDistanceOperation(), geometry.sdf(),
                 SimpleBrush(materialIndex), TriplanarMappingPainter(uvScale),
                 minSize, simplifier, updateHandler, deleteHandler);
}

} // namespace tree
