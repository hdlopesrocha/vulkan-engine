#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Persistent individual visible/behaviourally important insect. Stable id is
// authoritative; renderer instances never own simulation state.
struct InsectIndividual {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    std::uint32_t regionIndex = 0u;
    std::uint64_t colonyId = 0u;

    glm::vec2 position{0.0f};
    glm::vec2 previousPosition{0.0f};
    float elevationMeters = 0.0f;
    glm::vec3 groundNormal{0.0f, 1.0f, 0.0f};
    glm::vec2 heading{1.0f, 0.0f};
    glm::vec2 velocity{0.0f};
    float speedMps = 0.0f;
    float altitudeMeters = 0.0f;

    float ageYears = 0.0f;
    float health = 1.0f;
    float energy = 0.75f;
    float hydration = 0.80f;
    float stress = 0.0f;
    float activityTimer = 0.0f;
    float flowerVisitCooldown = 0.0f;

    std::uint8_t behavior = 0u;
    glm::vec2 homeCenter{0.0f};
    float homeRadiusMeters = 100.0f;
    glm::vec2 targetPosition{0.0f};
    std::uint32_t targetSpeciesIndex = 0xFFFFFFFFu;
    std::uint64_t targetEntityId = 0u;

    float carriedPollen = 0.0f;
    int lastFlowerSpecies = -1;
    float flowerVisits = 0.0f;
    float pollinationDeposited = 0.0f;
    float feedingPressureKg = 0.0f;
    float reproductionTimer = 0.0f;
    bool active = true;
};
