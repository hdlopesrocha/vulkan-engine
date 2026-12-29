#pragma once

#include <glm/glm.hpp>

// CPU reference sample of the procedural bark surface. The GLSL shader mirrors
// these fields; tests use the CPU evaluator for determinism, species
// distinctness and boundedness.
struct BotanicalBarkSample {
    float height = 0.0f;           // normalized relief height
    float fissure = 0.0f;          // 0 plate surface .. 1 deep fissure
    float exposedWood = 0.0f;      // 0 bark .. 1 exposed inner wood/cork gap
    float cork = 0.0f;             // intact cork coverage 0..1
    float moss = 0.0f;
    float lichen = 0.0f;
    glm::vec3 albedo{0.3f};
    float roughness = 0.9f;
    float ao = 1.0f;
    float moisture = 0.0f;
};
