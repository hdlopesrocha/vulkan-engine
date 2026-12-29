#include "src/core/clothing/GarmentBodyRegion.hpp"

#include <cstring>

const char* garmentBodyRegionKey(GarmentBodyRegion region) {
    switch (region) {
        case GarmentBodyRegion::Chest: return "chest";
        case GarmentBodyRegion::Abdomen: return "abdomen";
        case GarmentBodyRegion::Waist: return "waist";
        case GarmentBodyRegion::Hips: return "hips";
        case GarmentBodyRegion::Shoulders: return "shoulders";
        case GarmentBodyRegion::UpperArms: return "upper_arms";
        case GarmentBodyRegion::Forearms: return "forearms";
        case GarmentBodyRegion::Thighs: return "thighs";
        case GarmentBodyRegion::Knees: return "knees";
        case GarmentBodyRegion::Calves: return "calves";
        case GarmentBodyRegion::Feet: return "feet";
        case GarmentBodyRegion::Neck: return "neck";
        case GarmentBodyRegion::Head: return "head";
        case GarmentBodyRegion::Count: break;
    }
    return "unknown";
}

const char* garmentBodyRegionDisplayName(GarmentBodyRegion region) {
    switch (region) {
        case GarmentBodyRegion::Chest: return "Chest";
        case GarmentBodyRegion::Abdomen: return "Abdomen";
        case GarmentBodyRegion::Waist: return "Waist";
        case GarmentBodyRegion::Hips: return "Hips";
        case GarmentBodyRegion::Shoulders: return "Shoulders";
        case GarmentBodyRegion::UpperArms: return "Upper Arms";
        case GarmentBodyRegion::Forearms: return "Forearms";
        case GarmentBodyRegion::Thighs: return "Thighs";
        case GarmentBodyRegion::Knees: return "Knees";
        case GarmentBodyRegion::Calves: return "Calves";
        case GarmentBodyRegion::Feet: return "Feet";
        case GarmentBodyRegion::Neck: return "Neck";
        case GarmentBodyRegion::Head: return "Head";
        case GarmentBodyRegion::Count: break;
    }
    return "Unknown";
}

bool garmentBodyRegionFromKey(const char* key, GarmentBodyRegion& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(GarmentBodyRegion::Count); ++i) {
        const auto region = static_cast<GarmentBodyRegion>(i);
        if (std::strcmp(garmentBodyRegionKey(region), key) == 0) {
            out = region;
            return true;
        }
    }
    return false;
}
