#pragma once

#include <cstdint>

#include "src/geometry/procedural/ProceduralTextureFamily.hpp"

// Named catalogue for the 113 source textures in src/world/scenes/SceneMaterialTable.
// The order matches sceneTextureTriples(): index 0 = Wall_Stone_010 ...
// index 112 = Azulejos_002. The table is Vulkan-free so the CPU test, widget,
// GPU generator and test-shape material picker share one source of truth.
inline constexpr uint32_t kProceduralTextureBaseCount = 113u;

struct ProceduralTextureInfo {
    const char* name;
    ProceduralTextureFamily family;
    uint32_t defaultSubtype;
};

// nullptr when baseIndex is out of range.
const ProceduralTextureInfo* proceduralTextureInfo(uint32_t baseIndex);
const char* proceduralTextureMaterialName(uint32_t baseIndex);
