#pragma once

#include <glm/glm.hpp>

// Unscaled glyph layout metrics in em units. The bearing is the offset from
// the pen position to the glyph bitmap/outline box: x to the left edge, y to
// the top edge (font Y up). size is the glyph box extent.
namespace text {

struct GlyphMetrics {
    float advanceEm = 0.0f;
    glm::vec2 bearingEm{0.0f};
    glm::vec2 sizeEm{0.0f};
};

} // namespace text
