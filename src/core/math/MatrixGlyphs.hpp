#pragma once

#include <cstdint>

// Compact deterministic 8x8 bitmap alphabet shared by the visible digital-rain
// glyphs and the alpha-tested glyph shadow pass. Covers Katakana, Latin
// uppercase letters, digits, mathematical and programming symbols. The bitmap
// table mirrors shaders/includes/matrix/MatrixGlyphs.glsl.
class MatrixGlyphs {
public:
    static uint32_t glyphCount();
    static const char* glyphName(uint32_t glyph);
    static const char* glyphCategory(uint32_t glyph);
    static uint8_t glyphRow(uint32_t glyph, uint32_t row);
    static bool pixel(uint32_t glyph, uint32_t col, uint32_t row);

    static uint32_t hashU32(uint32_t x);
    static uint32_t selectCharacter(uint32_t seed, uint32_t streamId,
                                    uint32_t charIndex, uint32_t timeIndex);
};
