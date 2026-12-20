#pragma once

#include <cstddef>
#include <vector>

#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/world/trees/TreeGenerator.hpp"
#include "src/world/trees/TreeGeometry.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeSegment.hpp"
#include "src/world/trees/TreeNode.hpp"

namespace tree {

// Owns one generated tree and turns its skeleton into octree geometry.
// Generation is pure CPU work; the scene loader runs it on the content build
// thread, never while the renderer is reading the tree.
class TreeHandler {
public:
    TreeParameters params;
    TreeGenerator  generator;
    TreeGenerator::Stats stats;

    void generate() {
        generator.params = params;
        // Rebuild the crown from scratch: the seed and crown sliders must
        // produce a fresh attractor cloud on every regeneration.
        generator.field.clear();
        stats = generator.generate();
    }

    const std::vector<TreeNode>& nodes() const { return generator.nodes; }

    std::vector<TreeSegment> segments() const {
        std::vector<TreeSegment> out;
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

    // Collects the trunk and every branch as one capsule collection and builds
    // the complete tree as a single multi-input union plus its one AABB. The
    // generator decides which segments exist; this packing is species-neutral.
    TreeGeometry buildGeometry(const Transformation& model) const;

    // Stamps the complete tree once: one multi-input union of every branch,
    // one Octree::apply. Foliage is not part of the SDF: the leaves are
    // instanced cards built from generator.foliage, so the octree carries only
    // the branch skeleton.
    void applyToOctree(Octree& octree,
                       Octree::OctreeNodeDataHandler& updateHandler,
                       Octree::OctreeNodeDataHandler& deleteHandler,
                       const Transformation& model,
                       int materialIndex,
                       const Simplifier& simplifier,
                       glm::vec2 uvScale = glm::vec2(0.01f)) const;
};

} // namespace tree
