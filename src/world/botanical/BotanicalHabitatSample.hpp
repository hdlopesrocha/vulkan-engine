#pragma once

// Continuous environmental sample for biome/community evaluation. The fields
// are supplied from existing worldgen/climate/hydrology/terrain systems; this
// struct is a compact integration seam, not a second climate simulation.
struct BotanicalHabitatSample {
    float temperatureC = 17.0f;
    float annualPrecipitationMm = 650.0f;
    float seasonalPrecipitationVariation = 0.35f;
    float soilMoisture = 0.45f;
    float soilDepth = 0.65f;
    float soilFertility = 0.50f;
    float elevationMeters = 250.0f;
    float slope = 0.15f;
    float solarExposure = 0.75f;
    float canopyCoverage = 0.25f;
    float rockCoverage = 0.15f;
    float waterProximity = 0.10f;
    float disturbance = 0.0f;
};
