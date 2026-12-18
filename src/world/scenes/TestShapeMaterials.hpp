#pragma once

#include <cstdint>

#include "src/core/types/TestShape.hpp"

// Sentinel meaning "no explicit test-scene material override; keep the shape's
// authored/default brush". Positive and outside any material/procedural range
// so it cannot collide with procedural negative brush indices.
inline constexpr int kNoTestMaterialOverride = 0x7fffffff;

// One material role exposed by a Test scene shape. Most shapes use one main
// texture; multi-material shapes (Grass/Sand sphere and Composite Blend)
// expose two pickers and blend both through the shared Texture Mixer.
struct TestShapeMaterialRole {
    const char* label;
    int defaultBrush;  // loaded source material index or shape-specific slot
};

// Number of material roles for a shape (0 for video-only shapes).
int testShapeMaterialRoleCount(TestShape shape);
// Role descriptor; default { "Main texture", 7 } for out-of-range indices.
TestShapeMaterialRole testShapeMaterialRole(TestShape shape, int role);
