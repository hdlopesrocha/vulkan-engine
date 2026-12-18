#include "src/geometry/text/GlyphSdf.hpp"

#include <algorithm>
#include <cmath>

namespace text {
namespace {

uint16_t encode(float distance, float range) {
    const float v = glm::clamp(0.5f - distance / (2.0f * range), 0.0f, 1.0f);
    return static_cast<uint16_t>(std::lround(v * 65535.0f));
}

float decode(uint16_t value, float range) {
    const float v = static_cast<float>(value) / 65535.0f;
    return (0.5f - v) * 2.0f * range;
}

} // namespace

std::shared_ptr<const GlyphSdf> GlyphSdf::generate(
    std::shared_ptr<const GlyphOutline> outline,
    float pixelsPerEm,
    uint32_t paddingPx) {
    if (!outline || outline->empty()) return nullptr;
    const float ppem = glm::clamp(pixelsPerEm, 8.0f, 256.0f);
    const uint32_t pad = std::clamp<uint32_t>(paddingPx, 2u, 16u);
    const glm::vec2 outlineHalf = outline->halfExtent();
    if (!(outlineHalf.x >= 0.0f) || !(outlineHalf.y >= 0.0f)) return nullptr;

    const float paddingEm = static_cast<float>(pad) / ppem;
    int w = static_cast<int>(std::ceil((outlineHalf.x * 2.0f + paddingEm * 2.0f) * ppem));
    int h = static_cast<int>(std::ceil((outlineHalf.y * 2.0f + paddingEm * 2.0f) * ppem));
    w = std::clamp(w, 3, 2048);
    h = std::clamp(h, 3, 2048);

    auto sdf = std::make_shared<GlyphSdf>();
    sdf->outline_ = std::move(outline);
    sdf->width = static_cast<uint32_t>(w);
    sdf->height = static_cast<uint32_t>(h);
    sdf->pixelsPerEm = ppem;
    sdf->outlineCenterEm = sdf->outline_->center();
    // Integer pixel dimensions can shift the extents by less than one texel;
    // store the actual extents so the shader mapping matches the texels.
    sdf->halfExtentEm = glm::vec2(static_cast<float>(w), static_cast<float>(h)) /
        (2.0f * ppem);
    sdf->rangeEm = glm::length(sdf->halfExtentEm) * 1.001f + 1.0e-4f;
    sdf->pixels.resize(static_cast<size_t>(w) * static_cast<size_t>(h));

    const float invPpem = 1.0f / ppem;
    for (int y = 0; y < h; ++y) {
        const float py = (static_cast<float>(y) + 0.5f) * invPpem - sdf->halfExtentEm.y;
        for (int x = 0; x < w; ++x) {
            const float px = (static_cast<float>(x) + 0.5f) * invPpem - sdf->halfExtentEm.x;
            const float d = sdf->outline_->distance(glm::vec2(px, py) + sdf->outlineCenterEm);
            sdf->pixels[static_cast<size_t>(y) * static_cast<size_t>(w) +
                        static_cast<size_t>(x)] = encode(d, sdf->rangeEm);
        }
    }
    return sdf;
}

float GlyphSdf::sample(glm::vec2 localEm) const {
    if (width == 0 || height == 0 || pixels.empty()) return rangeEm;
    const glm::vec2 uv = (localEm + halfExtentEm) / (halfExtentEm * 2.0f);
    const float fx = glm::clamp(uv.x, 0.0f, 1.0f) * static_cast<float>(width) - 0.5f;
    const float fy = glm::clamp(uv.y, 0.0f, 1.0f) * static_cast<float>(height) - 0.5f;
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);
    const auto texel = [&](int x, int y) -> float {
        x = std::clamp(x, 0, static_cast<int>(width) - 1);
        y = std::clamp(y, 0, static_cast<int>(height) - 1);
        return decode(pixels[static_cast<size_t>(y) * static_cast<size_t>(width) +
                             static_cast<size_t>(x)], rangeEm);
    };
    const float a = texel(x0, y0);
    const float b = texel(x0 + 1, y0);
    const float c = texel(x0, y0 + 1);
    const float d = texel(x0 + 1, y0 + 1);
    return glm::mix(glm::mix(a, b, tx), glm::mix(c, d, tx), ty);
}

} // namespace text
