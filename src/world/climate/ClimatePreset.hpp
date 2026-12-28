#pragma once

#include <cstdint>

// Procedural climate configuration presets. These are deterministic parameter
// bundles for the Phase 8 spatial climate model, not geographically accurate
// meteorological classifications.
enum class ClimatePreset {
    Mediterranean = 0,
    Temperate,
    Continental,
    Alpine,
    Arid,
    Humid,
    Count
};

inline constexpr const char* kClimatePresetNames[] = {
    "Mediterranean", "Temperate", "Continental",
    "Alpine", "Arid", "Humid"};
inline constexpr int kClimatePresetCount =
    static_cast<int>(ClimatePreset::Count);

struct ClimateConfig;

ClimatePreset climatePresetFromName(const char* name);
const char* climatePresetName(ClimatePreset preset);
void applyClimatePreset(ClimatePreset preset, ClimateConfig& config);
