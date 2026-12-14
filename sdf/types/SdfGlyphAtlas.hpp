#pragma once

// CPU-side glyph SDF atlas uploaded to the SDF raymarcher (set=1 binding=12,
// sampler2D). One atlas is shared by every text object in a merged SDF scene;
// the per-glyph records (SdfGlyphRecord) point into it.
//
// Format: VK_FORMAT_R16_UNORM, single channel. Each texel stores
//   0.5 - distance / (2 * range)
// clamped to [0,1], where `range` is the glyph record's params.x in em units.
// Row 0 is the local bottom row of every glyph (the shader's v coordinate maps
// local +Y to increasing v).
#include <cstdint>
#include <vector>

struct SdfGlyphAtlas {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint16_t> pixels; // width * height, row-major, row 0 = bottom
    // Monotonic content revision. The renderer re-uploads a slot's atlas when
    // its revision differs from the one already staged for that slot.
    uint64_t revision = 0u;
};
