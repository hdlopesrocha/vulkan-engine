#pragma once

#include <cstdint>

#include "src/core/types/BrushMode.hpp"

// Brush-index bit encoding.
//
// The octree still stores one int per vertex. The most significant bit marks a
// procedural texture lookup: the low 31 bits are the base/brush index, so
// `makeProceduralBrush(i)` selects the generated counterpart of material i
// while keeping existing loaded-texture indices (MSB clear) unchanged.
// BrushMap reserves a high range (kProceduralBrushMapOffset + baseMaterial)
// for the generator's base-material -> procedural cache-layer table.
inline constexpr uint32_t kProceduralBrushBit = 0x80000000u;
inline constexpr uint32_t kBrushBaseMask = 0x7fffffffu;
inline constexpr uint32_t kProceduralBrushMapOffset = 4096u;
inline constexpr uint32_t kProceduralExtraPoolLayers = 10u;


inline constexpr bool isProceduralBrush(int brush) {
    return brush != DISCARD_BRUSH_INDEX &&
           (static_cast<uint32_t>(brush) & kProceduralBrushBit) != 0u;
}

inline constexpr int brushBaseIndex(int brush) {
    return static_cast<int>(static_cast<uint32_t>(brush) & kBrushBaseMask);
}

inline constexpr int makeProceduralBrush(int base) {
    return static_cast<int>(static_cast<uint32_t>(base) | kProceduralBrushBit);
}

// Reserved procedural base used by the Procedural Texture Lab composition.
// MyApp pads the material table so material slot 253 is a valid lab fallback
// material; the lab composition itself lives in the GPU lab table bound at
// set 0 binding 46 and is routed by this base in shaders.
inline constexpr uint32_t kLabBrushBase = 253u;
inline constexpr int makeLabBrush() {
    return makeProceduralBrush(static_cast<int>(kLabBrushBase));
}
inline constexpr bool isLabBrush(int brush) {
    return isProceduralBrush(brush) &&
           static_cast<uint32_t>(brushBaseIndex(brush)) == kLabBrushBase;
}

// True for painted brushes, including negative procedural indices, while
// excluding the DISCARD sentinel (-1).
inline constexpr bool isValidBrush(int brush) {
    return brush != DISCARD_BRUSH_INDEX &&
           (brush >= 0 || isProceduralBrush(brush));
}
