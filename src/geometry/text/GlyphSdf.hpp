#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/text/GlyphOutline.hpp"

// One glyph's single-channel signed distance field, generated from the
// original vector outline. Pixels are R16_UNORM values in [0,1] encoding
//   0.5 - distance / (2 * rangeEm)
// with row 0 at the glyph's local bottom. The field is centered on the glyph
// outline's bounding-box centre and covers the outline plus `paddingPx` of
// distance padding on every side; `halfExtentEm` is that full extent.
//
// This is an SDF, not a rasterized glyph: every texel is the exact signed
// distance to the line/quadratic/cubic outline, and the vector outline stays
// available for the CPU SDF path.
namespace text {

class GlyphSdf {
public:
    static std::shared_ptr<const GlyphSdf> generate(
        std::shared_ptr<const GlyphOutline> outline,
        float pixelsPerEm,
        uint32_t paddingPx);

    uint32_t width = 0;
    uint32_t height = 0;
    float pixelsPerEm = 64.0f;
    // Full local extent (outline bbox + padding) and bbox centre in em units.
    glm::vec2 halfExtentEm{0.0f};
    glm::vec2 outlineCenterEm{0.0f};
    // Maximum encoded distance, em units.
    float rangeEm = 0.0f;
    std::vector<uint16_t> pixels;

    const std::shared_ptr<const GlyphOutline>& outline() const { return outline_; }

    // Bilinear sample at a local point relative to the glyph centre (em).
    // Mirrors the shader's atlas read; used by CPU tests/validation.
    float sample(glm::vec2 localEm) const;

private:
    std::shared_ptr<const GlyphOutline> outline_;
};

} // namespace text
