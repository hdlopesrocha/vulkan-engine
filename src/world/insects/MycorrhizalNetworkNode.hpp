#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Spatial mycorrhizal network node associated with a compatible host-plant
// cell. Colonization/activity/biomass model established nutrient/water uptake
// approximations only; no plant-to-plant signalling is simulated.
struct MycorrhizalNetworkNode {
    std::uint64_t id = 0u;
    int cellCol = 0;
    int cellRow = 0;
    glm::vec2 position{0.0f};
    float elevationMeters = 0.0f;
    std::uint32_t hostSpeciesIndex = 0xFFFFFFFFu;
    float colonization = 0.0f;
    float fungalBiomassKg = 0.0f;
    float activity = 0.0f;
    float compatibility = 0.0f;
    float moisture = 0.5f;
    float ageYears = 0.0f;
    bool active = true;
};
