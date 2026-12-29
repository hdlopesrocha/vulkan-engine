#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Persistent social insect colony (bees, bumblebees, ants). Individual worker
// interactions are aggregated; workers/reproductives/brood/food reserves/nest
// and territory remain persistent across simulation, streaming and rendering.
struct InsectColony {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    std::uint32_t regionIndex = 0u;
    glm::vec2 nestPosition{0.0f};
    float nestElevationMeters = 0.0f;
    glm::vec2 center{0.0f};
    float workers = 0.0f;
    float reproductiveIndividuals = 1.0f;
    float brood = 0.0f;
    float nectarReserves = 0.0f;
    float pollenReserves = 0.0f;
    float foodReserves = 0.0f;
    float foodCapacity = 40.0f;
    float health = 1.0f;
    float stress = 0.0f;
    float ageYears = 0.0f;
    float foragingRadiusMeters = 180.0f;
    float territoryRadiusMeters = 180.0f;
    float activityLevel = 0.5f;
    float alarmLevel = 0.0f;
    float foodCollectedTotalKg = 0.0f;
    float pollinationDepositedTotal = 0.0f;
    float workersLostTotal = 0.0f;
    float swarmTimer = 0.0f;
    std::uint8_t behavior = 0u;
    std::uint8_t representation = 1u;
    bool dormant = false;
    bool active = true;
};
