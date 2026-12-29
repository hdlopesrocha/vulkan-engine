#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Spatial aggregate population for small organisms (aphids, woodlice) or
// aggregated individual insects in unloaded/statistical regions. Preserves
// count, total biomass, mean health/energy/age and feeding/activity state.
struct InsectPopulation {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    std::uint32_t regionIndex = 0u;
    int cellCol = 0;
    int cellRow = 0;
    glm::vec2 center{0.0f};
    float elevationMeters = 0.0f;
    std::uint32_t count = 0u;
    float totalBiomassKg = 0.0f;
    float meanAgeYears = 0.0f;
    float meanHealth = 0.8f;
    float meanEnergy = 0.7f;
    float meanStress = 0.0f;
    float feedingPressureKg = 0.0f;
    float pollinationDeposited = 0.0f;
    float reproductionAccumulator = 0.0f;
    std::uint8_t representation = 2u;
    bool active = true;
};
