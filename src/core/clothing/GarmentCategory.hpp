#pragma once

#include <cstdint>

// Stable top-level garment category identifiers. Values append only; string
// keys are the persistent names used in documents.
enum class GarmentCategory : uint32_t {
    UpperBody = 0,
    LowerBody,
    Footwear,
    Accessories,
    Count
};

const char* garmentCategoryKey(GarmentCategory category);
const char* garmentCategoryDisplayName(GarmentCategory category);
bool garmentCategoryFromKey(const char* key, GarmentCategory& out);
