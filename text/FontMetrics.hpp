#pragma once

// Typographic metrics extracted from a font face, normalized to em units
// (1.0 = the font's em square). World placement multiplies em units by the
// requested em size in metres, so no pixel or point size ever reaches the
// scene.
namespace text {

struct FontMetrics {
    float unitsPerEm = 1000.0f;
    float ascender = 0.0f;
    float descender = 0.0f; // negative for fonts below the baseline
    float lineGap = 0.0f;
    float capHeight = 0.0f;
    float xHeight = 0.0f;

    // Natural single-line advance from the baseline to the next baseline.
    float lineHeightEm() const {
        const float h = ascender - descender + lineGap;
        return (h > 1.0e-4f) ? h : 1.2f;
    }
};

} // namespace text
