#pragma once

// One resolved spherical cloud layer (altitudes in metres above the Earth
// reference sphere, coverage 0..1+, density extinction multiplier, spherical
// noise scale in 1/m and morphology values).
struct EarthCloudLayerParameters {
    bool enabled = false;
    float baseAltitudeMeters = 2000.0f;
    float thicknessMeters = 400.0f;
    float coverage = 0.45f;
    float density = 1.0f;
    float scale = 0.00045f;
    float windMultiplier = 1.0f;
    float verticalDevelopment = 0.45f;
    float edgeErosion = 0.45f;
    float internalVariation = 0.55f;
    float extinctionPerMeter = 0.018f;
};
