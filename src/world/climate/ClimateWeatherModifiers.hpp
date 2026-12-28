#pragma once

#include "src/world/climate/ClimateWeatherState.hpp"

// Deterministic weather-state modifiers applied on top of the spatial climate
// fields. Values are dimensionless multipliers/offsets, not measured weather.
struct ClimateWeatherModifiers {
    float precipitationScale = 0.0f; // multiplier on current rain/snow supply
    float cloudCoverageOffset = 0.0f; // added to ClimateConfig::cloudCoverage
    float windScale = 1.0f;           // multiplier on base wind intensity
    float visibilityScale = 1.0f;     // multiplier on visibility distance
    float snowScale = 1.0f;           // multiplier on cold snow accumulation
    float wetness = 0.0f;             // [0,1] immediate surface wetness
    float temperatureOffsetC = 0.0f;  // °C air-temperature offset
};

ClimateWeatherModifiers climateWeatherModifiers(ClimateWeatherState state);
