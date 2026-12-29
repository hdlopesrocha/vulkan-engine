#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Aggregated soil organism/fungal activity and decomposition state for one
// spatial cell. Microorganisms/fungi/earthworms are not simulated individually.
struct SoilBiotaCell {
    int cellCol = 0;
    int cellRow = 0;
    glm::vec2 center{0.0f};
    float elevationMeters = 0.0f;
    float moisture = 0.5f;
    float temperatureC = 12.0f;
    float microbialBiomassKg = 0.0f;
    float saprotrophicFungalBiomassKg = 0.0f;
    float mycorrhizalFungalBiomassKg = 0.0f;
    float earthwormBiomassKg = 0.0f;
    float microbialActivity = 0.0f;
    float fungalActivity = 0.0f;
    float earthwormActivity = 0.0f;
    float decompositionRateKgPerYear = 0.0f;
    float mineralizedNutrientKg = 0.0f;
    float organicCarbonKg = 0.0f;
    float soilDisturbance = 0.0f;
    float lastUpdateYear = -1.0f;
};
