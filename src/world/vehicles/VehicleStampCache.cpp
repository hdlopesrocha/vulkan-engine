#include "src/world/vehicles/VehicleStampCache.hpp"
#include <cstring>

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/world/vehicles/VehicleGeometry.hpp"

namespace {

uint64_t mix(uint64_t hash, uint64_t value) {
    hash ^= value + 0x9e3779b97f4a7c15ull + (hash << 6u) + (hash >> 2u);
    return hash;
}

} // namespace

VehicleStampCache::VehicleStampCache(size_t maxEntries, size_t maxBytes)
    : maxEntries_(std::max<size_t>(maxEntries, 1)),
      maxBytes_(std::max<size_t>(maxBytes, 4096)) {}

void VehicleStampCache::setLimits(size_t maxEntries, size_t maxBytes) {
    maxEntries_ = std::max<size_t>(maxEntries, 1);
    maxBytes_ = std::max<size_t>(maxBytes, 4096);
    evictIfNeeded();
}

std::shared_ptr<const SignedDistanceFunction> VehicleStampCache::acquire(
    const VehicleGeometry& geometry, float bias, std::string* error) {
    uint32_t biasBits = 0;
    static_assert(sizeof(biasBits) == sizeof(bias));
    std::memcpy(&biasBits, &bias, sizeof(biasBits));
    const uint64_t key = mix(geometry.contentHash(), biasBits);
    ++tick_;
    auto it = entries_.find(key);
    if (it != entries_.end()) {
        it->second.lastUse = tick_;
        ++hits_;
        return it->second.field;
    }
    ++misses_;
    std::unique_ptr<SignedDistanceFunction> built = geometry.buildSdf(bias, error);
    if (!built) return nullptr;
    std::shared_ptr<const SignedDistanceFunction> shared(std::move(built));
    // Conservative accounting: each composed SDF node owns roughly this many
    // bytes (vector storage, spheres, transforms) with a small floor.
    const size_t primitives = std::max<size_t>(geometry.primitiveCount(), 1);
    const size_t bytes = std::max<size_t>(primitives * 384u + 256u, 512u);
    if (bytes > maxBytes_ || maxEntries_ == 0) {
        // Single entry larger than the whole cache: still return it for this
        // stamp, but do not retain it.
        return shared;
    }
    entries_.emplace(key, Entry{shared, bytes, tick_});
    bytes_ += bytes;
    evictIfNeeded();
    return shared;
}

void VehicleStampCache::evictIfNeeded() {
    while (!entries_.empty() &&
           (entries_.size() > maxEntries_ || bytes_ > maxBytes_)) {
        auto victim = entries_.end();
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            if (victim == entries_.end() ||
                it->second.lastUse < victim->second.lastUse)
                victim = it;
        }
        if (victim == entries_.end()) break;
        bytes_ -= std::min(bytes_, victim->second.bytes);
        entries_.erase(victim);
        ++evictions_;
    }
}

void VehicleStampCache::clear() {
    entries_.clear();
    bytes_ = 0;
    tick_ = 0;
    // Hit/miss/eviction counters remain monotonic diagnostics.
}

VehicleStampCache::Stats VehicleStampCache::stats() const {
    Stats s;
    s.hits = hits_;
    s.misses = misses_;
    s.evictions = evictions_;
    s.entries = entries_.size();
    s.bytes = bytes_;
    return s;
}
