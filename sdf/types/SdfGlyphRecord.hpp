#pragma once

// Per-glyph record for the font-to-SDF text path. One record describes one
// unique glyph SDF: where its signed-distance texels live in the glyph atlas
// and how the glyph's local 2D coordinates map onto that rectangle.
//
// Uploaded as an array into the set=1 binding=11 SSBO (std430; array stride =
// sizeof). GLSL twin: shaders/types/SdfGlyphRecord.glsl.
//
// Local coordinates are em units relative to the glyph's outline bounding-box
// centre. localBounds spans the complete SDF texture (outline bbox plus the
// generated padding), so a point inside an instance AABB always maps into the
// atlas rectangle without clamping.
//
// Member alignment is pinned with alignas to the std430 vector rules
// (vec4 -> 16) so the layout never depends on glm packing.
#include <cstddef>

#include <glm/glm.hpp>

struct SdfGlyphRecord {
    // (u0, v0, u1, v1) normalized atlas rectangle. v grows with local +Y
    // (row 0 of the CPU atlas is the glyph's local bottom row).
    alignas(16) glm::vec4 atlasRect{0.0f};     // offset  0
    // (minX, minY, maxX, maxY) of the SDF extent in em units, relative to the
    // glyph bbox centre and including the generated distance padding.
    alignas(16) glm::vec4 localBounds{0.0f};   // offset 16
    // x = signed-distance range in em units (texture 0/1 encode -range/+range),
    // y/z = tight outline half extents in em (used for the per-glyph AABB;
    // localBounds also covers the generated distance padding), w reserved (0).
    alignas(16) glm::vec4 params{0.0f};        // offset 32
};
static_assert(sizeof(SdfGlyphRecord) == 48, "SdfGlyphRecord must be 48 bytes");
static_assert(offsetof(SdfGlyphRecord, atlasRect) == 0, "atlasRect offset");
static_assert(offsetof(SdfGlyphRecord, localBounds) == 16, "localBounds offset");
static_assert(offsetof(SdfGlyphRecord, params) == 32, "params offset");
