#pragma once

#include <glm/glm.hpp>

#include <vector>

namespace tree {

// One skeleton node. `parent` is an index into TreeGenerator::nodes; the root
// uses -1. `depth` is the number of segments from the root. `branchOrder`
// increments at lateral branch points and drives the discrete taper modes.
struct TreeNode {
    glm::vec3 position{0.0f};
    float     radius = 0.0f;
    int       parent = -1;
    int       depth  = 0;
    int       branchOrder = 0;

    TreeNode() = default;
    TreeNode(const glm::vec3& pos, float r, int p, int d, int order = 0)
        : position(pos), radius(r), parent(p), depth(d), branchOrder(order) {}
};

// An attractor plus the node currently nearest to it. The nearest node is
// cached across iterations: existing nodes never move, so only the nodes added
// in the previous iteration can become closer. That keeps the association
// O(attractors × newNodes) per iteration instead of O(attractors × nodes).
struct Attractor {
    glm::vec3 position{0.0f};
    int       nearest = 0;
    bool      alive = true;
};

} // namespace tree
