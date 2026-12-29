#include "src/core/clothing/GarmentFabricFamily.hpp"

#include <cstring>

const char* garmentFabricFamilyKey(GarmentFabricFamily family) {
    switch (family) {
        case GarmentFabricFamily::Cotton: return "cotton";
        case GarmentFabricFamily::Denim: return "denim";
        case GarmentFabricFamily::Wool: return "wool";
        case GarmentFabricFamily::Leather: return "leather";
        case GarmentFabricFamily::Linen: return "linen";
        case GarmentFabricFamily::Polyester: return "polyester";
        case GarmentFabricFamily::Knitted: return "knitted";
        case GarmentFabricFamily::Rubber: return "rubber";
        case GarmentFabricFamily::Count: break;
    }
    return "unknown";
}

const char* garmentFabricFamilyDisplayName(GarmentFabricFamily family) {
    switch (family) {
        case GarmentFabricFamily::Cotton: return "Cotton";
        case GarmentFabricFamily::Denim: return "Denim";
        case GarmentFabricFamily::Wool: return "Wool";
        case GarmentFabricFamily::Leather: return "Leather";
        case GarmentFabricFamily::Linen: return "Linen";
        case GarmentFabricFamily::Polyester: return "Polyester";
        case GarmentFabricFamily::Knitted: return "Knitted Fabric";
        case GarmentFabricFamily::Rubber: return "Rubber / Footwear";
        case GarmentFabricFamily::Count: break;
    }
    return "Unknown";
}

bool garmentFabricFamilyFromKey(const char* key, GarmentFabricFamily& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(GarmentFabricFamily::Count); ++i) {
        const auto family = static_cast<GarmentFabricFamily>(i);
        if (std::strcmp(garmentFabricFamilyKey(family), key) == 0) {
            out = family;
            return true;
        }
    }
    return false;
}
