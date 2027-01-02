#pragma once

// Earth representation tiers: Level A Global is the always-available complete
// spherical global representation (not an octree); Regional, Local and Maximum
// progressively refine the persistent Earth-local octree around required
// regions without ever generating the whole planet at high resolution.
enum class EarthLodTier {
    Global = 0,
    Regional = 1,
    Local = 2,
    Maximum = 3
};

inline const char* earthLodTierName(EarthLodTier tier) {
    switch (tier) {
        case EarthLodTier::Global: return "global";
        case EarthLodTier::Regional: return "regional";
        case EarthLodTier::Local: return "local";
        case EarthLodTier::Maximum: return "maximum";
    }
    return "global";
}
