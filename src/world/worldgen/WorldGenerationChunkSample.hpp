#pragma once

#include <cstdint>

// Deterministic world-space sample used for regional/chunk generation tests
// and diagnostics. Values are sampled from the shared world-space fields, so
// chunk request order and execution scheduling cannot change them.
struct WorldGenerationChunkSample {
    float x = 0.0f;
    float z = 0.0f;
    float elevationMeters = 0.0f;
    float slope = 0.0f;
    float temperatureC = 0.0f;
    float precipitationMmPerYear = 0.0f;
    float waterProximity = 0.0f;
    float wetland = 0.0f;
    std::uint32_t watershedId = 0u;
    float erosionDeltaMeters = 0.0f;
    float soilMoisture = 0.0f;
    float organicMatter = 0.0f;
    float forestSoilPotential = 0.0f;
    float canopyCoverage = 0.0f;
    float grassCoverage = 0.0f;
    std::uint8_t substrate = 0u;
    std::uint8_t dominantBiome = 0u;
    bool waterBody = false;
};
