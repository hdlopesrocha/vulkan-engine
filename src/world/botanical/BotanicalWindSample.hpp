#pragma once

#include <glm/glm.hpp>

// Spatially/temporally coherent wind sample at one world-space location.
struct BotanicalWindSample {
    glm::vec3 velocity{1.0f, 0.0f, 0.0f};
    glm::vec2 direction{1.0f, 0.0f};
    float speed = 1.0f;
    float gust = 0.65f;
    float turbulence = 0.0f;
    float shelter = 0.0f;
    float exposure = 1.0f;
    float gustPhase = 0.0f;
};
