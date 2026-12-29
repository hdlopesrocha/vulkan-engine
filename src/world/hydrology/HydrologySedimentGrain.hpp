#pragma once

#include <cstddef>
#include <cstdint>

// Bulk sediment grain-size category (procedural proxy, not measured grain
// size distribution). Coarse-to-fine: Gravel, Sand, Silt, Clay.
enum class HydrologySedimentGrain : std::uint8_t {
    Gravel = 0,
    Sand = 1,
    Silt = 2,
    Clay = 3,
    Count
};

inline constexpr std::size_t kHydrologySedimentGrainCount =
    static_cast<std::size_t>(HydrologySedimentGrain::Count);

inline const char* hydrologySedimentGrainName(HydrologySedimentGrain grain) {
    switch (grain) {
        case HydrologySedimentGrain::Gravel: return "Gravel";
        case HydrologySedimentGrain::Sand: return "Sand";
        case HydrologySedimentGrain::Silt: return "Silt";
        case HydrologySedimentGrain::Clay: return "Clay";
        default: return "?";
    }
}
