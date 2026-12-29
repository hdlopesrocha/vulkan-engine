#include "src/core/clothing/GarmentFitProfile.hpp"

#include <cstring>

const char* garmentFitProfileKey(GarmentFitProfile profile) {
    switch (profile) {
        case GarmentFitProfile::Fitted: return "fitted";
        case GarmentFitProfile::Regular: return "regular";
        case GarmentFitProfile::Loose: return "loose";
        case GarmentFitProfile::Oversized: return "oversized";
        case GarmentFitProfile::Count: break;
    }
    return "unknown";
}

const char* garmentFitProfileDisplayName(GarmentFitProfile profile) {
    switch (profile) {
        case GarmentFitProfile::Fitted: return "Fitted";
        case GarmentFitProfile::Regular: return "Regular";
        case GarmentFitProfile::Loose: return "Loose";
        case GarmentFitProfile::Oversized: return "Oversized";
        case GarmentFitProfile::Count: break;
    }
    return "Unknown";
}

bool garmentFitProfileFromKey(const char* key, GarmentFitProfile& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(GarmentFitProfile::Count); ++i) {
        const auto profile = static_cast<GarmentFitProfile>(i);
        if (std::strcmp(garmentFitProfileKey(profile), key) == 0) {
            out = profile;
            return true;
        }
    }
    return false;
}
