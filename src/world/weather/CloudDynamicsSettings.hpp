#pragma once

// Renderer-facing snapshot of the dynamic weather/evolution state, appended to
// CloudSettings and packed into SkyUniform (cloudDynamicsA..F) for Clouds.glsl.
// Produced by WeatherEvolution::writeCloudDynamics(); not authored directly.
struct CloudDynamicsSettings {
    bool enabled = false;
    float time = 0.0f;             // simulated seconds (scaled)
    float humidity = 0.45f;        // 0..1
    float temperatureC = 15.0f;
    float pressureHpa = 1013.0f;
    float stability = 0.55f;       // 0 unstable .. 1 stable
    float verticalMotion = 0.0f;   // -1..1
    float convection = 0.0f;       // 0..1
    float cloudDevelopment = 0.0f; // 0..1
    float cloudWater = 0.0f;       // 0..1
    float precipitationPotential = 0.0f; // 0..1
    float precipitationRate = 0.0f;      // 0..4
    float stormIntensity = 0.0f;         // 0..1
    float windShear = 0.4f;              // 0..1.5
    float windX = 0.0f;                  // m/s
    float windZ = 0.0f;                  // m/s
    float frontDirX = 1.0f;
    float frontDirZ = 0.0f;
    float frontPositionKm = 0.0f;
    float frontWidthKm = 90.0f;
    float frontStrength = 0.0f;
    float stormCenterXKm = 0.0f;
    float stormCenterZKm = 0.0f;
    float stormRadiusKm = 140.0f;
    float developmentStage = 0.0f;
    float visibilityKm = 30.0f;
    float surfaceWetness = 0.0f;       // aggregated armospheric/surface reservoir 0..1
    float evaporationPotential = 0.0f; // local evaporation rate proxy 0..1

    // Clamp fields and normalise the front direction (unit or +X fallback).
    void sanitize();
};
