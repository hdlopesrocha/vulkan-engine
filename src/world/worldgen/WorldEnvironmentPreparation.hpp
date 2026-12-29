#pragma once

#include <array>

#include "src/world/climate/ClimateWeatherState.hpp"

// Stage I environment-preparation snapshot: runtime seasonal/weather/atmosphere
// parameters derived from the configured climate block and material appearance
// hint. Existing scene environment/WeatherSystem/SkyRenderer consumers remain
// authoritative for rendering; this record makes the prepared inputs explicit
// in world data, manifest logs and debug maps.
struct WorldEnvironmentPreparation {
    bool valid = false;
    float seasonPosition = 0.0f;
    ClimateWeatherState weatherState = ClimateWeatherState::Clear;
    float temperatureOffsetC = 0.0f;
    float precipitationIntensity = 1.0f;
    float cloudCoverage = 0.45f;
    float windIntensity = 6.0f;
    float solarExposureStrength = 0.60f;
    float snowAccumulation = 1.0f;
    float snowMelt = 1.0f;
    float snowlineOffsetMeters = 0.0f;
    std::array<float, 3> materialTint{{0.55f, 0.48f, 0.36f}};
};
