#pragma once

#include <glm/glm.hpp>

// CPU reference sample of wood/under-bark procedural structure.
struct BotanicalWoodSample {
    float height = 0.0f;
    float ring = 0.0f;      // growth-ring phase value [0,1]
    float grain = 0.0f;     // longitudinal fibre pattern [0,1]
    float knot = 0.0f;      // knot mask [0,1]
    float scar = 0.0f;      // wound/branch-scar mask [0,1]
    float decay = 0.0f;     // softening/decay mask [0,1]
    glm::vec3 albedo{0.35f, 0.24f, 0.14f};
    float roughness = 0.85f;
    float ao = 1.0f;
};
