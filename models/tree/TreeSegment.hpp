#pragma once

#include <glm/glm.hpp>

namespace tree {

// One flat branch segment (parent to child), in the generator's normalized
// space. Renderers use it to draw the skeleton; TreeGeometry turns each one
// into a tapered capsule for the single tree union.
struct TreeSegment {
    glm::vec3 start{0.0f};
    glm::vec3 end{0.0f};
    float r1 = 0.0f;
    float r2 = 0.0f;
    int depth = 0;
};

} // namespace tree
