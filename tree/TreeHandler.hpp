#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "../brushPainters/SimpleBrush.hpp"
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "../space/Octree.hpp"
#include "../space/Simplifier.hpp"
#include "../textureCoordPainters/TriplanarMappingPainter.hpp"
#include "AttractorField.hpp"
#include "TreeGenerator.hpp"
#include "TreeParameters.hpp"
#include "TreeNode.hpp"

namespace tree {

// Owns one generated tree and turns its skeleton into octree geometry.
// Generation is pure CPU work; the scene loader runs it on the content build
// thread, never while the renderer is reading the tree.
class TreeHandler {
public:
    struct Segment {
        glm::vec3 start{0.0f};
        glm::vec3 end{0.0f};
        float     r1 = 0.0f;
        float     r2 = 0.0f;
        int       depth = 0;
    };

    TreeParameters params;
    TreeGenerator  generator;
    TreeGenerator::Stats stats;

    void generate() {
        generator.params = params;
        // Rebuild the crown from scratch: the seed and crown sliders must
        // produce a fresh attractor cloud on every regeneration.
        generator.field.clear();
        generator.field.populateCrown(
            glm::vec3(0.0f, params.crownCenterY, 0.0f),
            params.crownRadiusXZ, params.crownRadiusY,
            params.attractorCount, static_cast<unsigned>(params.seed));
        stats = generator.generate();
    }

    const std::vector<TreeNode>& nodes() const { return generator.nodes; }

    std::vector<Segment> segments() const {
        std::vector<Segment> out;
        out.reserve(generator.nodes.size());
        for (size_t i = 1; i < generator.nodes.size(); ++i) {
            const TreeNode& child = generator.nodes[i];
            if (child.parent < 0) continue;
            const TreeNode& parent = generator.nodes[static_cast<size_t>(child.parent)];
            out.push_back({parent.position, child.position,
                           parent.radius, child.radius, child.depth});
        }
        return out;
    }

    // Stamp every branch as a tapered capsule. One octree apply per segment
    // keeps each query local to that branch's bounding sphere; a single union
    // of all segments would evaluate the whole skeleton at every voxel.
    void applyToOctree(Octree& octree,
                       Octree::OctreeNodeDataHandler& updateHandler,
                       Octree::OctreeNodeDataHandler& deleteHandler,
                       const Transformation& model,
                       int materialIndex,
                       const Simplifier& simplifier) const {
        const float minSize = std::max(0.01f, params.meshMinSize);
        // Keep knife-thin tips representable at coarse leaf sizes: a branch
        // thinner than ~half a leaf can fall between SDF corner samples and
        // visually disconnect. This only raises radii, never lowers them.
        const float maxScale = std::max(
            {std::abs(model.scale.x), std::abs(model.scale.y),
             std::abs(model.scale.z), 1e-4f});
        const float radiusFloor = (minSize * 0.5f) / maxScale;
        for (const Segment& seg : segments()) {
            if (glm::dot(seg.end - seg.start, seg.end - seg.start) <= 1e-10f) continue;
            TaperedCapsuleDistanceFunction function(
                seg.start, seg.end, std::max(seg.r1, radiusFloor),
                std::max(seg.r2, radiusFloor), model, 0.0f);
            octree.apply(AddSignedDistanceOperation(), function,
                         SimpleBrush(materialIndex), TriplanarMappingPainter(),
                         minSize, simplifier, updateHandler, deleteHandler);
        }
    }
};

} // namespace tree
