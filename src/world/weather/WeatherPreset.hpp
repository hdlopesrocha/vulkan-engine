#pragma once

// `State` is only passed by reference here; the .cpp includes WeatherState.hpp.
namespace weather {

struct State;

// Weather preset selection and the modifiers it applies on top of the season
// palette.
enum class Preset { Clear = 0, PartlyCloudy, Overcast, Rain, Storm, Fog, Snow, Count };

inline constexpr const char* kPresetNames[] = {
    "Clear", "Partly Cloudy", "Overcast", "Rain", "Storm", "Fog", "Snow"};
inline constexpr int kPresetCount = static_cast<int>(Preset::Count);

// Applies the preset modifiers on top of the season palette. The season keeps
// ownership of the colour identity (sun tint, water tint, star brightness,
// ...); this only modulates the sky/cloud/fog/water/wind response.
//
// `airTemperatureDeltaC` is the time-of-day offset returned by
// applyTimeOfDay(); the preset folds it into the snow block together with its
// own temperature offset.
void applyPreset(Preset value, State& state, float airTemperatureDeltaC);

} // namespace weather
