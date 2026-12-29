#pragma once

#include <cstdint>

// Aggregated population cohort for expensive ground cover or distant regions.
// Deterministic transitions to/from individuals preserve total count, biomass,
// species and mean age/height within rounding bounds.
struct EcologicalCohort {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    int cellCol = 0;
    int cellRow = 0;
    std::uint32_t count = 0u;
    std::uint32_t deadCount = 0u;
    float meanAgeYears = 0.0f;
    float ageSpreadYears = 0.0f;
    float meanHeightMeters = 0.0f;
    float heightSpreadMeters = 0.0f;
    float meanCanopyRadiusMeters = 0.0f;
    float totalBiomassKg = 0.0f;
    float deadBiomassKg = 0.0f;
    float meanHealth = 1.0f;
    float meanGrowthPotential = 0.0f;
    float meanReproductiveMaturity = 0.0f;
    float meanWaterStress = 0.0f;
    float meanNutrientStress = 0.0f;
    float meanTemperatureStress = 0.0f;
    float meanCompetitionStress = 0.0f;
    float meanFloodStress = 0.0f;
    float meanTotalStress = 0.0f;
    float mortalityRisk = 0.0f;
    float disturbanceImpact = 0.0f;
    float deadAgeYears = 0.0f;
    float deadwoodKg = 0.0f;
    std::uint64_t birthStep = 0u;
};
