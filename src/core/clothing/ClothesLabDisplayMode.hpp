#pragma once

#include <cstdint>

// Viewport composition mode for garment/body diagnosis.
enum class ClothesLabDisplayMode : uint32_t {
    Normal = 0,
    GarmentOnly,
    BodyOnly,
    Count
};
const char* clothesLabDisplayModeKey(ClothesLabDisplayMode mode);
const char* clothesLabDisplayModeDisplayName(ClothesLabDisplayMode mode);
bool clothesLabDisplayModeFromKey(const char* key, ClothesLabDisplayMode& out);
