#pragma once

// `State` is only passed by reference here; the .cpp includes WeatherState.hpp.
namespace weather {

struct State;

// Time-of-day selection and the diurnal sun/sky/temperature profile it applies
// on top of the season palette.
enum class TimeOfDay { Dawn = 0, Morning, Noon, Afternoon, Sunset, Night, Count };

inline constexpr const char* kTimeOfDayNames[] = {
    "Dawn", "Morning", "Noon", "Afternoon", "Sunset", "Night"};
inline constexpr int kTimeOfDayCount = static_cast<int>(TimeOfDay::Count);

// Positions and tints the sun and adds the diurnal sky warmth on the season
// palette. Stars are not gated here: the sky shader fades them by the live sun
// elevation, so moving the sun below the horizon always reveals the night sky.
// Returns the air-temperature offset (C) so applyPreset() can fold it into the
// snow block.
float applyTimeOfDay(TimeOfDay value, State& state);

} // namespace weather
