#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "text/FontMetrics.hpp"
#include "text/GlyphMetrics.hpp"
#include "text/GlyphOutline.hpp"
#include "text/ShapedGlyph.hpp"

// A loaded TrueType/OpenType face. FreeType extracts the original vector
// outlines (lines, quadratic and cubic Béziers) without rasterizing them;
// HarfBuzz performs shaping (Unicode mapping, ligatures, kerning, mark
// positioning). Font units are normalized to em units (1.0 = em square) before
// they leave this class, so callers work in typographic units only.
//
// One instance owns one FT_Library/FT_Face and one HB face/font. It is not
// thread-safe; the text builder uses it from the main/render thread.
namespace text {

class FontFace {
public:
    FontFace();
    ~FontFace();

    FontFace(const FontFace&) = delete;
    FontFace& operator=(const FontFace&) = delete;

    // Resolves `path` against "", "bin/" and "../" (same convention as the SVG
    // loader), reads the file, and creates the FreeType + HarfBuzz handles.
    bool load(const std::string& path, std::string& error);
    void unload();
    bool loaded() const;

    const std::string& resolvedPath() const;
    // FNV-1a over the font bytes: the stable cache identity for this file.
    uint64_t fontHash() const;
    const FontMetrics& metrics() const;

    // Shapes one line of UTF-8. Advances/offsets are returned in font units;
    // divide by metrics().unitsPerEm for em units. Errors are shaping/runtime
    // failures, not "empty line" (an empty line returns true with no glyphs).
    bool shapeLine(std::string_view utf8, std::vector<ShapedGlyph>& out,
                   std::string& error) const;

    // Original vector outline of one glyph, normalized to em units.
    bool glyphOutline(uint32_t glyphId, GlyphOutline& out,
                      std::string& error) const;

    float glyphAdvanceEm(uint32_t glyphId) const;
    // Unscaled advance + horizontal/vertical bearings + glyph box extent.
    bool glyphMetrics(uint32_t glyphId, GlyphMetrics& out,
                      std::string& error) const;
    // Unscaled kerning pair (em units), exposed for callers that want to
    // inspect the font's legacy `kern` table. Shaping already applies kerning.
    float kerningEm(uint32_t leftGlyph, uint32_t rightGlyph) const;
    uint32_t glyphIndex(uint32_t codepoint) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace text
