#pragma once

#include <glm/glm.hpp>

// One point in a persistent SDF contact manifold. `normal` points from body A
// to body B. Impulse accumulators are warm-started across fixed steps.
struct SdfContactPoint {
    glm::vec3 positionWorld = glm::vec3(0.0f);
    glm::vec3 normal = glm::vec3(0.0f, 1.0f, 0.0f);
    float penetration = 0.0f;
    float normalImpulse = 0.0f;
    float tangentImpulseU = 0.0f;
    float tangentImpulseV = 0.0f;
    bool warmStarted = false;
};
