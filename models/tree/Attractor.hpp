#pragma once

#include <glm/glm.hpp>

namespace tree {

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
