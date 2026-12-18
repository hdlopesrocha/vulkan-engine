#pragma once

#include "src/world/weather/WeatherState.hpp"

// Season selection and the built-in palette that backs each season. The
// palettes are pure data: WeatherSystem copies them into its editable
// per-season state and resetSeason() restores them from here.
namespace weather {

enum class Season { Spring = 0, Summer, Autumn, Winter, Count };

inline constexpr const char* kSeasonNames[] = {"Spring", "Summer", "Autumn", "Winter"};
inline constexpr int kSeasonCount = static_cast<int>(Season::Count);

// Built-in look for `value`. Summer reproduces the engine's original defaults
// bit for bit, so a fresh scene does not change until a different
// season/preset/time is selected.
State builtInSeasonState(Season value);

} // namespace weather
