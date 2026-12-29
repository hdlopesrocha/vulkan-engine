#pragma once

// Bounded environmental sample used by ground-cover habitat suitability.
// Values are normalized [0,1] except elevation/temperature.
struct BotanicalGroundEnvironment {
    float elevationMeters = 250.0f;
    float slope = 0.15f;          // 0 flat .. 1 steep
    float soilMoisture = 0.45f;
    float soilDepth = 0.65f;
    float soilFertility = 0.50f;
    float sunExposure = 0.75f;
    float canopyShade = 0.20f;
    float rockCoverage = 0.15f;
    float temperatureC = 17.0f;
    float disturbance = 0.0f;
    float seasonProgress = 0.35f;
};
