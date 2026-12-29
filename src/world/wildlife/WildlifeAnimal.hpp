#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Persistent individual animal state. Stable id is the authoritative identity;
// renderer instance buffers and scene nodes never own simulation state.
struct WildlifeAnimal {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    std::uint32_t regionIndex = 0u;

    glm::vec2 position{0.0f};
    float elevationMeters = 0.0f;
    glm::vec3 groundNormal{0.0f, 1.0f, 0.0f};
    glm::vec2 heading{1.0f, 0.0f};
    glm::vec2 velocity{0.0f};
    float speedMps = 0.0f;
    float altitudeMeters = 0.0f;
    float locomotionPhase = 0.0f;

    float ageYears = 0.0f;
    float bodyMassKg = 1.0f;
    std::uint8_t developmentalStage = 0u;
    std::uint8_t sex = 0u;

    float health = 1.0f;
    float energy = 0.75f;
    float hydration = 0.8f;
    float hunger = 0.25f;
    float stress = 0.0f;
    float fear = 0.0f;
    float reproductiveMaturity = 0.0f;
    float reproductionCooldownYears = 0.0f;
    float gestationRemainingYears = 0.0f;
    bool pregnant = false;

    std::uint64_t motherId = 0u;
    std::uint64_t groupId = 0u;
    std::uint64_t routeId = 0u;
    std::uint32_t routeWaypoint = 0u;
    glm::vec2 homeCenter{0.0f};
    float homeRadiusMeters = 100.0f;

    std::uint8_t behavior = 0u;
    std::uint8_t activity = 0u;
    float behaviorTimeYears = 0.0f;
    float perceptionTimer = 0.0f;
    glm::vec2 targetPosition{0.0f};
    std::uint64_t targetAnimalId = 0u;
    std::uint64_t targetCarcassId = 0u;
    float huntTimer = 0.0f;

    float gutSeedAmount = 0.0f;
    int gutSeedSpecies = -1;
    float wasteAccumulator = 0.0f;
    float pollinationTimer = 0.0f;
    std::uint32_t offspringFathered = 0u;
    std::uint32_t kills = 0u;
};
