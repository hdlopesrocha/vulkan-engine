#pragma once

#include <glm/glm.hpp>

// Aggregate representation of fine absorptive roots: one compact sample per
// cluster instead of thousands of tiny SDF primitives.
struct BotanicalFineRootCluster {
    glm::vec3 center{0.0f};
    float radius = 0.12f;
    float density = 0.5f;
    float moisture = 0.5f;
    float depth = 0.25f;
    float health = 1.0f;
};
