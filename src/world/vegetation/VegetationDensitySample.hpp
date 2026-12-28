#pragma once

#include <cstdint>

#include "src/world/vegetation/VegetationLayer.hpp"

// Result of evaluating one VegetationProfile at a world XZ point. Densities are
// expected coverage in [0,1], independent of individual instances. Factors are
// exposed separately for diagnostics/debug maps.
struct VegetationDensitySample {
    float density = 0.0f;
    // Density before the spatial variation multiplier.
    float intrinsicDensity = 0.0f;
    // Combined non-geological environmental suitability after influence
    // strengths.
    float environmentalSuitability = 0.0f;
    // Combined geological/soil/lithology suitability after influence strength.
    float geologicalSuitability = 0.0f;
    // Individual continuous factors used in the combination.
    float elevationSuitability = 0.0f;
    float slopeSuitability = 0.0f;
    float moistureSuitability = 0.0f;
    float rockExposureSuitability = 0.0f;
    float soilSuitability = 0.0f;
    float geologicalClassSuitability = 0.0f;
    float formationSuitability = 0.0f;
    float ridgeValleySuitability = 0.0f;
    float aspectSuitability = 1.0f;
    float hardnessSuitability = 0.0f;
    // Multi-scale coherent patch/clearing multiplier in [0,1] including any
    // attached linear-feature clearance factor.
    float spatialVariation = 1.0f;
    // Curved road/path vegetation clearance multiplier in [0,1] (1 = clear of
    // any linear feature or linear features disabled).
    float featureClearance = 1.0f;
    // Derived inputs retained for debug maps.
    float moisture = 0.0f;
    float rockExposure = 0.0f;
    float formationInfluence = 0.0f;
    float waterProximity = 0.0f;
    float heightAboveWaterMeters = 0.0f;
    float slope = 0.0f;
    // Phase 5 hydrology inputs retained for diagnostics (zero when no
    // hydrology field is attached to the environmental field).
    float hydrologyMoisture = 0.0f;
    float wetlandSuitability = 0.0f;
    float floodSusceptibility = 0.0f;
    float waterDistanceMeters = 0.0f;
    float channelExposure = 0.0f;
    bool hydrologyActive = false;
    // Phase 8 climate diagnostics (neutral defaults when no ClimateField).
    float climateSuitability = 1.0f;
    float climateTemperatureSuitability = 1.0f;
    float climatePrecipitationSuitability = 1.0f;
    float climateMoistureSuitability = 1.0f;
    float climateWindSuitability = 1.0f;
    float climateSnowSuppression = 1.0f;
    float climateSeasonalFactor = 1.0f;
    float climateTemperatureC = 0.0f;
    float climatePrecipitationMmPerYear = 0.0f;
    float climateSnowCoverage = 0.0f;
    float climateMoistureAvailability = 0.0f;
    bool climateActive = false;
    int profileIndex = -1;
    VegetationLayer layer = VegetationLayer::Grass;
    bool enabled = false;
    bool valid = false;
};
