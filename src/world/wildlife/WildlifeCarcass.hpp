#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Persistent carcass created by predation, starvation, injury, disease or
// hazard. Decomposes over simulated time and feeds scavengers/soil nutrient.
struct WildlifeCarcass {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    std::uint32_t regionIndex = 0u;
    glm::vec2 position{0.0f};
    float elevationMeters = 0.0f;
    float initialMassKg = 0.0f;
    float remainingMassKg = 0.0f;
    float ageYears = 0.0f;
    float healthAtDeath = 0.0f;
    bool consumed = false;
};
