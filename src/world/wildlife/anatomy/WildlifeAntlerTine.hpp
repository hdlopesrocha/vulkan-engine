#pragma once
#include <glm/glm.hpp>

// One antler tine point on the +Z side: it attaches to the beam at
// attachFraction [0,1] and grows to tip (normalized L,H,L coordinates).
struct WildlifeAntlerTine {
    float attachFraction = 0.5f;
    glm::vec3 tip{0.0f};
    float baseRadius = 0.012f;
};
