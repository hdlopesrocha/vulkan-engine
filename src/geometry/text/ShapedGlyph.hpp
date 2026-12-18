#pragma once

#include <cstdint>

// One glyph emitted by the shaping pass. Advances/offsets are in font units
// (the font's em square), so dividing by FontMetrics::unitsPerEm yields em
// units. HarfBuzz has already applied kerning, ligatures and mark positioning.
namespace text {

struct ShapedGlyph {
    uint32_t glyphId = 0;   // FreeType/HarfBuzz glyph index
    uint32_t cluster = 0;   // byte offset into the shaped line
    float xAdvance = 0.0f;  // font units
    float yAdvance = 0.0f;  // font units
    float xOffset = 0.0f;   // font units
    float yOffset = 0.0f;   // font units
    bool isSpace = false;   // cluster starts with an ASCII src/geometry/octree/tab
};

} // namespace text
