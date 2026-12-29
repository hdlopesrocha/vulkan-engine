#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>

// Aggregate population representation for distant/unloaded regions.
// Conversion to/from individuals preserves total count, total biomass and the
// four-bin age distribution (plus mean health/energy/hydration/reproduction).
struct WildlifeCohort {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    std::uint32_t regionIndex = 0u;
    glm::vec2 center{0.0f};
    float elevationMeters = 0.0f;
    std::uint32_t count = 0u;
    std::uint32_t deadCount = 0u;
    float totalBiomassKg = 0.0f;
    std::array<float, 4> ageDistribution{{0.0f, 0.0f, 0.0f, 0.0f}};
    float meanAgeYears = 0.0f;
    float meanHealth = 0.8f;
    float meanEnergy = 0.65f;
    float meanHydration = 0.7f;
    float meanHunger = 0.35f;
    float meanStress = 0.0f;
    float reproductionCooldownYears = 0.0f;
    float reproductionReadiness = 0.0f;
    float migrationProgress = 0.0f;
    std::uint8_t representation = 1u;
};
