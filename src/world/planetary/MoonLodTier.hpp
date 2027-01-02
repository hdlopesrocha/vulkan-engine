#pragma once

// Progressive lunar representation tiers: global whole-Moon coverage is
// always present; regional, local and maximum tiers refine only the camera's
// neighbourhood, never the complete Moon at maximum resolution.
enum class MoonLodTier {
    Global = 0,
    Regional = 1,
    Local = 2,
    Maximum = 3
};

inline const char* moonLodTierName(MoonLodTier tier) {
    switch (tier) {
        case MoonLodTier::Global: return "global";
        case MoonLodTier::Regional: return "regional";
        case MoonLodTier::Local: return "local";
        case MoonLodTier::Maximum: return "maximum";
    }
    return "global";
}
