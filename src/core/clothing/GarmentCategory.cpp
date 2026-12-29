#include "src/core/clothing/GarmentCategory.hpp"

#include <cstring>

const char* garmentCategoryKey(GarmentCategory category) {
    switch (category) {
        case GarmentCategory::UpperBody: return "upper_body";
        case GarmentCategory::LowerBody: return "lower_body";
        case GarmentCategory::Footwear: return "footwear";
        case GarmentCategory::Accessories: return "accessories";
        case GarmentCategory::Count: break;
    }
    return "unknown";
}

const char* garmentCategoryDisplayName(GarmentCategory category) {
    switch (category) {
        case GarmentCategory::UpperBody: return "Upper Body";
        case GarmentCategory::LowerBody: return "Lower Body";
        case GarmentCategory::Footwear: return "Footwear";
        case GarmentCategory::Accessories: return "Accessories";
        case GarmentCategory::Count: break;
    }
    return "Unknown";
}

bool garmentCategoryFromKey(const char* key, GarmentCategory& out) {
    if (!key) return false;
    for (uint32_t i = 0; i < static_cast<uint32_t>(GarmentCategory::Count);
         ++i) {
        const auto category = static_cast<GarmentCategory>(i);
        if (std::strcmp(garmentCategoryKey(category), key) == 0) {
            out = category;
            return true;
        }
    }
    return false;
}
