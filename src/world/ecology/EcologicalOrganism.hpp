#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Persistent individual organism state. Independent of GPU handles, render
// instance indices, camera visibility and transient allocations. Derived
// carbon storage is computed from biomass (carbonKg()) rather than stored.
struct EcologicalOrganism {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    glm::vec2 position{0.0f};
    float elevationMeters = 0.0f;
    float ageYears = 0.0f;
    float heightMeters = 0.0f;
    float canopyRadiusMeters = 0.0f;
    float biomassKg = 0.0f;
    float health = 1.0f;
    float growthPotential = 0.0f;
    float reproductiveMaturity = 0.0f;
    float waterStress = 0.0f;
    float nutrientStress = 0.0f;
    float temperatureStress = 0.0f;
    float competitionStress = 0.0f;
    float floodStress = 0.0f;
    float totalStress = 0.0f;
    float mortalityRisk = 0.0f;
    float disturbanceImpact = 0.0f;
    bool dead = false;
    float deadAgeYears = 0.0f;
    float deadwoodKg = 0.0f;
    std::uint64_t birthStep = 0u;

    float carbonKg() const { return biomassKg * 0.47f; }
};
