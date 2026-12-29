#pragma once

#include <cstddef>
#include <cstdint>

// Semantic body regions used by garment fitting, clearance analysis and
// layer relationships. Values append only; keys are stable identifiers.
enum class GarmentBodyRegion : uint32_t {
    Chest = 0,
    Abdomen,
    Waist,
    Hips,
    Shoulders,
    UpperArms,
    Forearms,
    Thighs,
    Knees,
    Calves,
    Feet,
    Neck,
    Head,
    Count
};

inline constexpr size_t kGarmentBodyRegionCount =
    static_cast<size_t>(GarmentBodyRegion::Count);

const char* garmentBodyRegionKey(GarmentBodyRegion region);
const char* garmentBodyRegionDisplayName(GarmentBodyRegion region);
bool garmentBodyRegionFromKey(const char* key, GarmentBodyRegion& out);
