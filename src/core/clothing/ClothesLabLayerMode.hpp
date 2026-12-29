#pragma once

#include <cstdint>

// Transient layer-isolation modes for garment inspection; they never modify
// saved outfit definitions.
enum class ClothesLabLayerMode : uint32_t {
    FullOutfit = 0,
    ShowOnlySelected,
    HideInnerLayers,
    HideOuterLayers,
    RevealBody,
    Count
};
const char* clothesLabLayerModeKey(ClothesLabLayerMode mode);
const char* clothesLabLayerModeDisplayName(ClothesLabLayerMode mode);
bool clothesLabLayerModeFromKey(const char* key, ClothesLabLayerMode& out);
