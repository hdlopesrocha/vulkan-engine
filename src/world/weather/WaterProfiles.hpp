#pragma once

#include "src/core/types/WaterSettings.hpp"

// Coherent water environment profile presets and value clamping.
//
// A profile owns the complete water behaviour: spectral wave bands, wind
// response, shoreline physics, surface detail, foam, optics, flow and quality.
// Applying a profile replaces those fields with the preset while preserving
// the authored identity-independent plumbing toggles (blur/gate settings).
class WaterProfiles {
public:
    // Load a complete coherent preset into `settings`. Custom with Default
    // leaves the existing values untouched (backward-compatible); any other
    // profile resets the profile-owned fields from a clean default and then
    // applies the profile + optional sub-profile modulation.
    static void apply(WaterSettings& settings, WaterEnvironmentProfile profile,
                      WaterSubProfile subProfile = WaterSubProfile::Default);

    // Clamp all numeric fields into their shader-supported ranges.
    static void clamp(WaterSettings& settings);

    // Human-readable one-line summary of the active profile.
    static const char* summary(WaterEnvironmentProfile profile);
};
