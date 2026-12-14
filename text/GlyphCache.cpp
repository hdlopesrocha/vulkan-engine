#include "GlyphCache.hpp"

namespace text {

std::shared_ptr<const GlyphSdf> GlyphCache::get(const GlyphSdfKey& key,
                                               std::shared_ptr<const GlyphOutline> outline,
                                               uint32_t paddingPx) {
    auto it = entries_.find(key);
    if (it != entries_.end()) return it->second;
    std::shared_ptr<const GlyphSdf> sdf = GlyphSdf::generate(
        std::move(outline), static_cast<float>(key.pixelsPerEm), paddingPx);
    if (sdf) {
        entries_.emplace(key, sdf);
        prune();
    }
    return sdf;
}

void GlyphCache::clear() { entries_.clear(); }

void GlyphCache::setCapacity(size_t capacity) {
    capacity_ = capacity;
    prune();
}

void GlyphCache::prune() {
    if (entries_.size() <= capacity_) return;
    for (auto it = entries_.begin(); it != entries_.end() && entries_.size() > capacity_;) {
        // use_count()==1 means the cache is the last owner: no live text
        // object references this glyph, so it is safe to evict.
        if (it->second.use_count() == 1) it = entries_.erase(it);
        else ++it;
    }
    // Everything is live: keep the required entries rather than dropping
    // geometry the current text still renders.
}

} // namespace text
