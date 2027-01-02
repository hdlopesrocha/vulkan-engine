#pragma once

// Deterministic Earth atmosphere/cloud weather states used by the planetary
// atmosphere, cloud and Animation Lab integration. Values are stable indices
// (clear, thin, dense, storm, rain-bearing, haze, sunrise/sunset, night).
enum class EarthWeatherState : int {
    Clear = 0,
    ThinClouds = 1,
    DenseClouds = 2,
    Storm = 3,
    RainBearing = 4,
    Haze = 5,
    SunriseSunset = 6,
    Night = 7,
    Count = 8
};

const char* earthWeatherStateName(EarthWeatherState state);
const char* earthWeatherStateSlug(EarthWeatherState state);
bool earthWeatherStateFromString(const char* text, EarthWeatherState& out);
