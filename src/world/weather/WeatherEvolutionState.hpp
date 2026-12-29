#pragma once

#include <cstdint>

#include "src/world/weather/WeatherEvolutionStage.hpp"

// Deterministic fixed-step atmospheric/cloud evolution state. Trivially
// copyable POD persisted together with the settings (WeatherSystem format 8).
struct WeatherEvolutionState {
    float simTime = 0.0f;          // accumulated fixed-step simulated seconds
    float accumulator = 0.0f;      // fractional fixed-step remainder
    float humidity = 0.45f;        // 0..1
    float temperatureC = 15.0f;
    float pressureHpa = 1013.0f;
    float stability = 0.55f;       // 0 unstable .. 1 stable
    float verticalMotion = 0.0f;   // -1..1
    float convection = 0.0f;       // 0..1
    float cloudWater = 0.0f;       // 0..1
    float cloudDevelopment = 0.0f; // 0..1
    float developmentTrend = 0.0f; // smoothed d(development)/dt
    float precipitationPotential = 0.0f; // 0..1
    float precipitationRate = 0.0f;      // 0..4 mm/h-equivalent
    float stormIntensity = 0.0f;         // 0..1
    float windX = 0.0f;            // m/s
    float windZ = 0.0f;            // m/s
    float windShear = 0.4f;        // 0..1.5
    float frontPositionKm = -120.0f;
    float frontStrength = 0.0f;
    float stormCenterXKm = 0.0f;
    float stormCenterZKm = 0.0f;
    float stormRadiusKm = 140.0f;
    float visibilityKm = 30.0f;
    float surfaceWetness = 0.0f;
    float evaporationPotential = 0.0f;
    // External forcing from authored Weather Lab regions (summed targets).
    float forcingPressureHpa = 0.0f;
    float forcingTemperatureC = 0.0f;
    float forcingHumidity = 0.0f;
    float forcingVerticalMotion = 0.0f;
    float forcingConvection = 0.0f;
    float forcingWindX = 0.0f;
    float forcingWindZ = 0.0f;
    float forcingPrecipitation = 0.0f;
    uint64_t rngState = 0x9e3779b97f4a7c15ull;
    WeatherEvolutionStage stage = WeatherEvolutionStage::Clear;
};
