#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Lightweight deterministic secondary dust/chip particle emitted by the wall
// destruction simulation (rendered as soft dust in the dynamic SDF pass).
struct SdfDebrisParticle {
    uint32_t id = 0u;
    // 0 = dust puff, 1 = small chip.
    uint32_t kind = 0u;
    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 velocity = glm::vec3(0.0f);
    float radius = 0.05f;
    float age = 0.0f;
    float lifetime = 1.5f;
    float seed = 0.0f;
    float density = 1.0f;
    bool active = true;
};
