#pragma once

#include <cstdint>

#include "src/world/weather/WeatherEvolutionMode.hpp"

// Authored boundary conditions for the dynamic weather/cloud evolution layer.
// Trivially copyable POD persisted in the scene weather bundle (format 8).
struct WeatherEvolutionSettings {
    WeatherEvolutionMode mode = WeatherEvolutionMode::Disabled;
    float timeScale = 1.0f;          // 0..20 simulated seconds per real second
    float fixedStepSeconds = 0.25f;  // 0.05..2.0 fixed simulation step
    int maxSubSteps = 32;            // 1..128 catch-up bound per update call
    uint64_t seed = 1337ull;
    bool autoPrecipitation = true;   // drive existing precipitation target

    // Atmospheric boundary conditions.
    float humidity = 0.45f;              // 0..1
    float temperatureOffsetC = 0.0f;     // -20..20 C added to ambient forcing
    float pressureOffsetHpa = 0.0f;      // -80..80 hPa
    float stability = 0.55f;             // 0 unstable .. 1 stable
    float verticalMotion = 0.0f;         // -1..1 manual bias
    float convectiveActivity = 0.35f;    // 0..1.5
    float windShear = 0.4f;              // 0..1.5

    // Development rates and potential.
    float cloudFormationRate = 1.0f;     // 0.1..4
    float cloudGrowthRate = 1.0f;        // 0.1..4
    float cloudDissipationRate = 1.0f;   // 0.1..4
    float precipitationPotential = 0.25f; // 0..1
    float stormDevelopment = 0.25f;      // 0..1

    // Optional large-scale front (world-space line moving along its normal).
    bool frontEnabled = false;
    float frontDirectionDeg = 0.0f;      // normal direction in world XZ
    float frontSpeedKmh = 25.0f;         // 0..150
    float frontWidthKm = 90.0f;          // 10..600
    float frontStrength = 0.0f;          // 0..1
    float frontInitialPositionKm = -120.0f; // signed distance from origin

    // Optional storm cell (advected by wind; grows from conditions when
    // stormDevelopment > 0).
    bool stormEnabled = true;
    float stormInitialStrength = 0.0f;   // 0..1
    float stormRadiusKm = 140.0f;        // 20..800

    // Clamp every field to its documented range and normalise invalid enums.
    void sanitize();
};
