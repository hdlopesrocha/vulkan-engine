#pragma once

#include <cstdint>

struct GeologicalTimelineConfig;

// Named Open World geological history presets. Each preset configures real
// events and parameters; it is not a static terrain texture/theme.
enum class GeologicalPreset : std::uint8_t {
    AncientMountainRange = 0,
    YoungUpliftedMountains,
    ErodedPlateau,
    GlacialAlpineLandscape,
    VolcanicRegion,
    SedimentaryBasin,
    RiverCarvedCanyon,
    CoastalLandscape,
    Count
};

inline constexpr std::size_t kGeologicalPresetCount =
    static_cast<std::size_t>(GeologicalPreset::Count);

const char* geologicalPresetName(GeologicalPreset preset);
const char* geologicalPresetKey(GeologicalPreset preset);
GeologicalPreset geologicalPresetFromKey(const char* key);
void applyGeologicalPreset(GeologicalTimelineConfig& config,
                           GeologicalPreset preset);
