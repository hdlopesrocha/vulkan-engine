#include "src/core/clothing/ClothesLabLayerMode.hpp"

#include <cstring>

const char* clothesLabLayerModeKey(ClothesLabLayerMode mode) {
    switch (mode) {
        case ClothesLabLayerMode::FullOutfit: return "full_outfit";
        case ClothesLabLayerMode::ShowOnlySelected: return "only_selected";
        case ClothesLabLayerMode::HideInnerLayers: return "hide_inner";
        case ClothesLabLayerMode::HideOuterLayers: return "hide_outer";
        case ClothesLabLayerMode::RevealBody: return "reveal_body";
        case ClothesLabLayerMode::Count: break;
    }
    return "unknown";
}

const char* clothesLabLayerModeDisplayName(ClothesLabLayerMode mode) {
    switch (mode) {
        case ClothesLabLayerMode::FullOutfit: return "Full Outfit";
        case ClothesLabLayerMode::ShowOnlySelected: return "Only Selected Layer";
        case ClothesLabLayerMode::HideInnerLayers: return "Hide Inner Layers";
        case ClothesLabLayerMode::HideOuterLayers: return "Hide Outer Layers";
        case ClothesLabLayerMode::RevealBody: return "Reveal Body";
        case ClothesLabLayerMode::Count: break;
    }
    return "Unknown";
}

bool clothesLabLayerModeFromKey(const char* key, ClothesLabLayerMode& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(ClothesLabLayerMode::Count); ++i) {
        const auto mode = static_cast<ClothesLabLayerMode>(i);
        if (std::strcmp(clothesLabLayerModeKey(mode), key) == 0) {
            out = mode;
            return true;
        }
    }
    return false;
}
