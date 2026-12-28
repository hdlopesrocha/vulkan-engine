#pragma once

// Configurable weather states for the Phase 8 climate/runtime integration.
// These map deterministically onto the existing WeatherSystem presets,
// precipitation conditions, fog/visibility, wind and wetness controls without
// introducing a second weather renderer.
enum class ClimateWeatherState {
    Clear = 0,
    Cloudy,
    Overcast,
    Rain,
    HeavyRain,
    Fog,
    Snow,
    Windy,
    Storm,
    Count
};

inline constexpr const char* kClimateWeatherStateNames[] = {
    "Clear", "Cloudy", "Overcast", "Rain", "Heavy Rain",
    "Fog", "Snow", "Windy", "Storm"};
inline constexpr int kClimateWeatherStateCount =
    static_cast<int>(ClimateWeatherState::Count);

ClimateWeatherState climateWeatherStateFromName(const char* name);
const char* climateWeatherStateName(ClimateWeatherState state);
