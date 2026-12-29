#pragma once

#include <cstdint>

// Cached per-cell environmental inputs sampled once from the existing
// EnvironmentalField/SurfaceFormationField/ClimateField/HydrologyField stack.
// Phase 14 never duplicates or mutates those source fields.
struct EcologicalEnvironmentSample {
    bool valid = false;
    float elevationMeters = 0.0f;
    float heightAboveWaterMeters = 0.0f;
    float slope = 0.0f;
    float aspectRadians = 0.0f;
    float temperatureC = 12.0f;
    float precipitationMmPerYear = 800.0f;
    float moisture = 0.5f;
    float windExposure = 0.4f;
    float solarExposure = 0.5f;
    float waterProximity = 0.2f;
    float wetland = 0.0f;
    float floodSusceptibility = 0.0f;
    float channelExposure = 0.0f;
    float rockExposure = 0.1f;
    float rockHardness = 0.5f;
    float soilDepthMeters = 1.5f;
    float baseSoilFertility = 0.5f;
    float snowCoverage = 0.0f;
    float seasonalClimateFactor = 1.0f;
    bool climateAvailable = false;
    bool hydrologyAvailable = false;
    bool waterBody = false;
    std::uint8_t geologicalClass = 0;
    std::uint8_t soilClass = 0;
    std::uint8_t formationClass = 0;
    float geologicalWeight = 1.0f;
    float soilWeight = 1.0f;
    float formationWeight = 1.0f;
};
