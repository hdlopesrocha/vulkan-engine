#pragma once

#include <glm/glm.hpp>

#include "src/world/trees/TreeSegmentKind.hpp"

namespace tree {

// One flat branch/trunk/root segment (parent to child), in the generator's
// normalized space. Renderers use it to draw the skeleton; TreeGeometry turns
// each one into a tapered capsule for the single tree union. Additional fields
// default to branch semantics so legacy aggregate initializers remain valid.
struct TreeSegment {
    glm::vec3 start{0.0f};
    glm::vec3 end{0.0f};
    float r1 = 0.0f;
    float r2 = 0.0f;
    int depth = 0;
    int branchOrder = 0;
    TreeSegmentKind kind = TreeSegmentKind::Branch;
    bool dead = false;
    bool exposed = false;
};

} // namespace tree
