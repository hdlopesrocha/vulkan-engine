#include "src/geometry/text/GlyphAtlas.hpp"

#include <algorithm>
#include <cstring>
#include <numeric>

namespace text {
namespace {

constexpr uint32_t kMinSize = 512u;
constexpr uint32_t kMaxSize = 2048u;
constexpr uint32_t kGap = 1u;

uint64_t hashAtlas(uint32_t width, uint32_t height,
                   const std::vector<SdfGlyphRecord>& records,
                   const std::vector<uint16_t>& pixels) {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&h](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    const auto mixFloat = [&h](float value) {
        uint32_t bits = 0u;
        std::memcpy(&bits, &value, sizeof(bits));
        h ^= bits;
        h *= 1099511628211ull;
    };
    mix(width);
    mix(height);
    for (const SdfGlyphRecord& r : records) {
        for (int i = 0; i < 4; ++i) mixFloat(r.atlasRect[i]);
        for (int i = 0; i < 4; ++i) mixFloat(r.localBounds[i]);
        for (int i = 0; i < 4; ++i) mixFloat(r.params[i]);
    }
    for (uint16_t p : pixels) mix(p);
    return h;
}

} // namespace

std::shared_ptr<const SdfGlyphAtlas> GlyphAtlasBuilder::build(
    const std::vector<std::shared_ptr<const GlyphSdf>>& glyphs,
    std::vector<SdfGlyphRecord>& outRecords,
    std::string& error) {
    outRecords.clear();
    error.clear();
    if (glyphs.empty()) return nullptr;

    size_t area = 0;
    for (const auto& g : glyphs) {
        if (!g || g->width == 0 || g->height == 0) {
            error = "glyph SDF is empty";
            return nullptr;
        }
        area += static_cast<size_t>(g->width + kGap) *
                static_cast<size_t>(g->height + kGap);
    }

    uint32_t size = kMinSize;
    while (size < kMaxSize && area > static_cast<size_t>(size) * size * 3u / 4u) {
        size *= 2u;
    }

    // Pack by descending height (shelf packing), but keep record order equal to
    // the input order.
    std::vector<uint32_t> order(glyphs.size());
    std::iota(order.begin(), order.end(), 0u);
    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
        if (glyphs[a]->height != glyphs[b]->height)
            return glyphs[a]->height > glyphs[b]->height;
        return glyphs[a]->width > glyphs[b]->width;
    });

    const auto tryPack = [&](uint32_t atlasSize, std::vector<glm::uvec2>& place) -> bool {
        place.assign(glyphs.size(), glm::uvec2(0u));
        uint32_t x = 0u;
        uint32_t y = 0u;
        uint32_t rowHeight = 0u;
        for (uint32_t index : order) {
            const uint32_t w = glyphs[index]->width;
            const uint32_t h = glyphs[index]->height;
            if (w > atlasSize || h > atlasSize) return false;
            if (x + w > atlasSize) {
                x = 0u;
                y += rowHeight + kGap;
                rowHeight = 0u;
            }
            if (y + h > atlasSize) return false;
            place[index] = glm::uvec2(x, y);
            x += w + kGap;
            rowHeight = std::max(rowHeight, h);
        }
        return true;
    };

    std::vector<glm::uvec2> placement;
    while (size <= kMaxSize && !tryPack(size, placement)) {
        if (size == kMaxSize) {
            error = "glyph atlas exceeds 2048x2048; reduce the text size or font";
            return nullptr;
        }
        size *= 2u;
    }
    if (placement.empty()) {
        error = "glyph atlas packing failed";
        return nullptr;
    }

    auto atlas = std::make_shared<SdfGlyphAtlas>();
    atlas->width = size;
    atlas->height = size;
    // 0 decodes to +range (outside), the correct empty-space value.
    atlas->pixels.assign(static_cast<size_t>(size) * size, 0u);

    outRecords.reserve(glyphs.size());
    for (size_t i = 0; i < glyphs.size(); ++i) {
        const GlyphSdf& g = *glyphs[i];
        const glm::uvec2 p = placement[i];
        for (uint32_t row = 0; row < g.height; ++row) {
            const uint16_t* src = g.pixels.data() +
                static_cast<size_t>(row) * static_cast<size_t>(g.width);
            uint16_t* dst = atlas->pixels.data() +
                static_cast<size_t>(p.y + row) * static_cast<size_t>(size) + p.x;
            std::memcpy(dst, src, static_cast<size_t>(g.width) * sizeof(uint16_t));
        }

        SdfGlyphRecord record;
        record.atlasRect = glm::vec4(
            static_cast<float>(p.x) / static_cast<float>(size),
            static_cast<float>(p.y) / static_cast<float>(size),
            static_cast<float>(p.x + g.width) / static_cast<float>(size),
            static_cast<float>(p.y + g.height) / static_cast<float>(size));
        record.localBounds = glm::vec4(
            -g.halfExtentEm.x, -g.halfExtentEm.y,
            g.halfExtentEm.x, g.halfExtentEm.y);
        const glm::vec2 outlineHalf = g.outline() ? g.outline()->halfExtent() : glm::vec2(0.0f);
        record.params = glm::vec4(g.rangeEm, outlineHalf.x, outlineHalf.y, 0.0f);
        outRecords.push_back(record);
    }

    atlas->revision = hashAtlas(atlas->width, atlas->height, outRecords, atlas->pixels);
    return atlas;
}

} // namespace text
