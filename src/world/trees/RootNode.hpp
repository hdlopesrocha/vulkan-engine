#pragma once

#include <glm/glm.hpp>

namespace tree {

// One generated root skeleton node. Parent indices reference earlier entries
// in TreeGenerator::rootNodes; roots[0] is the shared trunk-base attachment
// node, so every root is structurally connected to the tree.
struct RootNode {
    glm::vec3 position{0.0f};
    float radius = 0.0f;
    int parent = -1;
    int depth = 0;
    int branchOrder = 0;
    bool exposed = false;

    RootNode() = default;
    RootNode(const glm::vec3& pos, float r, int p, int d, int order = 0,
             bool isExposed = false)
        : position(pos), radius(r), parent(p), depth(d), branchOrder(order),
          exposed(isExposed) {}
};

} // namespace tree
