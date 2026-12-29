#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Renderer-facing stable tree instance derived from persistent ecological state.
struct EcologicalRenderTree {
    std::uint64_t organismId = 0u;
    glm::vec2 position{0.0f};
    float elevationMeters = 0.0f;
    std::uint32_t speciesIndex = 0u;
    int treeFamily = 0;
    int generation = 1;
    float scale = 1.0f;
    float health = 1.0f;
    float ageYears = 0.0f;
    float heightMeters = 0.0f;
    bool dead = false;
};
