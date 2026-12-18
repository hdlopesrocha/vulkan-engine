#pragma once

#include "src/world/weather/MoonSettings.hpp"

namespace weather {

// Artistic Moon presets. They only touch the illusion, atmospheric shape,
// halo and Moonlight controls; physical position/distance/orbit/brightness,
// other weather blocks, lights, fog and scene settings are never modified.
enum class MoonPreset { Realistic = 0, Cinematic, Exaggerated, Count };

inline constexpr const char* kMoonPresetNames[] = {
    "Realistic", "Cinematic", "Exaggerated"};
inline constexpr int kMoonPresetCount = static_cast<int>(MoonPreset::Count);

void applyMoonPreset(MoonSettings& moon, MoonPreset preset);

} // namespace weather
