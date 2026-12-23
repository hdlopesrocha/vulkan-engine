#pragma once

#include "src/world/trees/species/RootArchitecture.hpp"
#include "src/world/trees/species/RootMode.hpp"

namespace tree {

// Species root system configuration. Defaults are disabled/neutral so legacy
// paper presets keep their branch-only output exactly.
struct RootProfile {
    bool enabled = false;
    RootArchitecture architecture = RootArchitecture::Lateral;
    RootMode mode = RootMode::Both;
    float depth = 0.35f;             // normalized tree space (negative Y)
    float spread = 0.65f;            // lateral radius in normalized space
    float density = 0.45f;           // 0..1 overall root occupancy
    int primaryCount = 5;
    float secondaryDensity = 0.6f;   // secondary branches per primary
    float fineDensity = 0.5f;        // fine root occupancy
    float surfaceExposure = 0.25f;   // fraction of roots exposed at surface
    float buttressFlare = 0.15f;     // extra basal radius multiplier
    float buttressHeight = 0.20f;    // normalized height of flare ribs
    float radiusScale = 0.45f;       // primary radius / trunk radius
    float twist = 0.20f;             // 0..1 twisting/curving
    float downwardBias = 0.45f;      // 0..1 gravitropic dive

    bool operator==(const RootProfile&) const = default;
};

} // namespace tree
