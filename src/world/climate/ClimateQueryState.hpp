#pragma once

#include "src/world/climate/ClimateWeatherState.hpp"

// Runtime query state layered over the baked ClimateField. Fields that alter
// only season/weather/temporary overrides do not require a terrain rebake;
// terrain-dependent spatial fields (elevation, slope, orographic/rain-shadow,
// wind exposure, water proximity) are cached in the field.
struct ClimateQueryState {
    float seasonPosition = 1.0f; // continuous [0,4): Spring..Winter
    ClimateWeatherState weatherState = ClimateWeatherState::Clear;
    float temperatureOffsetC = 0.0f;
    float precipitationIntensity = 1.0f;
    // < 0 uses the baked ClimateConfig value.
    float cloudCoverage = -1.0f;
    float windDirectionDeg = -1.0f;
    float windIntensity = -1.0f;
    float snowAccumulation = 1.0f;
    float snowMelt = 1.0f;
};
