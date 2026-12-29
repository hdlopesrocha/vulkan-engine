#include "src/core/clothing/ClothesLabDisplayMode.hpp"

#include <cstring>

const char* clothesLabDisplayModeKey(ClothesLabDisplayMode mode) {
    switch (mode) {
        case ClothesLabDisplayMode::Normal: return "normal";
        case ClothesLabDisplayMode::GarmentOnly: return "garment_only";
        case ClothesLabDisplayMode::BodyOnly: return "body_only";
        case ClothesLabDisplayMode::Count: break;
    }
    return "unknown";
}

const char* clothesLabDisplayModeDisplayName(ClothesLabDisplayMode mode) {
    switch (mode) {
        case ClothesLabDisplayMode::Normal: return "Normal Material";
        case ClothesLabDisplayMode::GarmentOnly: return "Garment Only";
        case ClothesLabDisplayMode::BodyOnly: return "Body Only";
        case ClothesLabDisplayMode::Count: break;
    }
    return "Unknown";
}

bool clothesLabDisplayModeFromKey(const char* key,
                                  ClothesLabDisplayMode& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(ClothesLabDisplayMode::Count); ++i) {
        const auto mode = static_cast<ClothesLabDisplayMode>(i);
        if (std::strcmp(clothesLabDisplayModeKey(mode), key) == 0) {
            out = mode;
            return true;
        }
    }
    return false;
}
