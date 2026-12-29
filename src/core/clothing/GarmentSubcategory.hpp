#pragma once

#include <cstdint>

#include "src/core/clothing/GarmentCategory.hpp"

// Stable browsing subcategory identifiers. Values append only; the UI groups
// entries by these keys and the string keys are persisted in documents.
enum class GarmentSubcategory : uint32_t {
    TShirt = 0,
    Shirt,
    Sweater,
    Hoodie,
    Sweatshirt,
    Jacket,
    Coat,
    Shorts,
    Trousers,
    Sneakers,
    CasualShoes,
    FormalShoes,
    Boots,
    Hat,
    Cap,
    Belt,
    Gloves,
    Scarf,
    Count
};

const char* garmentSubcategoryKey(GarmentSubcategory subcategory);
const char* garmentSubcategoryDisplayName(GarmentSubcategory subcategory);
bool garmentSubcategoryFromKey(const char* key, GarmentSubcategory& out);
GarmentCategory garmentCategoryForSubcategory(GarmentSubcategory subcategory);
