#pragma once

#include <memory>
#include <string>
#include <vector>

#include "src/geometry/sdf/types/SdfGlyphAtlas.hpp"
#include "src/geometry/sdf/types/SdfGlyphRecord.hpp"
#include "src/geometry/text/GlyphSdf.hpp"

// Packs unique glyph SDFs into one R16_UNORM atlas and produces the matching
// SdfGlyphRecord array (same order as the input glyphs). Packing reuses the
// cached texels; it never regenerates a glyph. The atlas is grown from 512² up
// to 2048² as needed.
namespace text {

class GlyphAtlasBuilder {
public:
    static std::shared_ptr<const SdfGlyphAtlas> build(
        const std::vector<std::shared_ptr<const GlyphSdf>>& glyphs,
        std::vector<SdfGlyphRecord>& outRecords,
        std::string& error);
};

} // namespace text
