#pragma once
#include <glm/glm.hpp>

// Control point of a tapered capsule chain. Position is normalized (L,H,L);
// scalar radius is normalized to body length L.
struct WildlifeTaperedNode {
    glm::vec3 position{0.0f};
    float radius = 0.02f;

    WildlifeTaperedNode() = default;
    WildlifeTaperedNode(float x, float y, float z, float r)
        : position(x, y, z), radius(r) {}
};
