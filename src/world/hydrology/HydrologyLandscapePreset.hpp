#pragma once

#include <cstddef>
#include <cstdint>

struct HydrologyEvolutionConfig;

// Synthetic hydrological landscape process presets; each configures real
// migration/erosion/flood/lake/wetland/delta parameters and process strengths.
enum class HydrologyLandscapePreset : std::uint8_t {
    MeanderingPlain = 0,
    MountainValley,
    SedimentaryBasin,
    RiverDelta,
    CoastalShelf,
    AridCanyon,
    Count
};

inline constexpr std::size_t kHydrologyLandscapePresetCount =
    static_cast<std::size_t>(HydrologyLandscapePreset::Count);

const char* hydrologyLandscapePresetName(HydrologyLandscapePreset preset);
const char* hydrologyLandscapePresetKey(HydrologyLandscapePreset preset);
HydrologyLandscapePreset hydrologyLandscapePresetFromKey(const char* key);
void applyHydrologyLandscapePreset(HydrologyEvolutionConfig& config,
                                   HydrologyLandscapePreset preset);
