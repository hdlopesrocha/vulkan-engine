#pragma once

#include <glm/glm.hpp>

namespace tree {

// Hollow or cavity carved into the authored trunk/branch skeleton. Stored in
// .vktree v2 and exported as ModelDocument cut ellipsoids.
struct TreeCavity {
    glm::vec3 center{0.0f};
    glm::vec3 radii{0.02f};
    bool hollow = false;
    int trunkNode = 0;

    bool operator==(const TreeCavity&) const = default;
};

} // namespace tree
