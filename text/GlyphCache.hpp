#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>

#include "text/GlyphSdf.hpp"

// Cache identity for a generated glyph SDF. It intentionally includes every
// parameter that can change the generated geometry: the font file content, the
// glyph identity, the SDF resolution, the requested text height and the
// extrusion depth. Repeated characters (same glyph + same parameters) reuse one
// SDF instance; editing the text only generates the missing keys.
namespace text {

struct GlyphSdfKey {
    uint64_t fontHash = 0u;
    uint32_t glyphId = 0u;
    uint32_t pixelsPerEm = 0u;
    uint32_t heightMillimeters = 0u;
    uint32_t depthMillimeters = 0u;

    bool operator==(const GlyphSdfKey&) const = default;
};

struct GlyphSdfKeyHash {
    size_t operator()(const GlyphSdfKey& k) const noexcept {
        uint64_t h = k.fontHash;
        h ^= (static_cast<uint64_t>(k.glyphId) << 1) * 1099511628211ull;
        h ^= (static_cast<uint64_t>(k.pixelsPerEm) << 17) * 1099511628211ull;
        h ^= (static_cast<uint64_t>(k.heightMillimeters) << 33) * 1099511628211ull;
        h ^= (static_cast<uint64_t>(k.depthMillimeters) << 49) * 1099511628211ull;
        return static_cast<size_t>(h ^ (h >> 32));
    }
};

// Geometry-only glyph cache. It stores shared, immutable SDFs; the atlas
// packer copies their pixels into the per-frame GPU texture and layout/text
// edits never regenerate a cached glyph.
class GlyphCache {
public:
    static constexpr size_t kDefaultCapacity = 2048;

    std::shared_ptr<const GlyphSdf> get(const GlyphSdfKey& key,
                                        std::shared_ptr<const GlyphOutline> outline,
                                        uint32_t paddingPx);
    void clear();
    size_t size() const { return entries_.size(); }
    void setCapacity(size_t capacity);

private:
    void prune();
    size_t capacity_ = kDefaultCapacity;
    std::unordered_map<GlyphSdfKey, std::shared_ptr<const GlyphSdf>, GlyphSdfKeyHash> entries_;
};

} // namespace text
