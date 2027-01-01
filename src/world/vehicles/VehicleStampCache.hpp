#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

class VehicleGeometry;

// Bounded LRU cache of compiled immutable component SDFs keyed by the stable
// geometry content hash + bias. The stamper wraps cached fields with
// non-owning matrix transforms for the synchronous Octree::apply call; no
// mutable GPU or octree state is shared across threads. Memory is accounted
// by a conservative per-primitive byte estimate with a hard entry and byte
// ceiling; least-recently-used entries are evicted on insertion.
class VehicleStampCache {
public:
    struct Stats {
        uint64_t hits = 0;
        uint64_t misses = 0;
        uint64_t evictions = 0;
        size_t entries = 0;
        size_t bytes = 0;
    };

    explicit VehicleStampCache(size_t maxEntries = 256,
                               size_t maxBytes = 32u * 1024u * 1024u);
    void setLimits(size_t maxEntries, size_t maxBytes);
    std::shared_ptr<const SignedDistanceFunction> acquire(
        const VehicleGeometry& geometry, float bias, std::string* error);
    void clear();
    Stats stats() const;
    size_t maxEntries() const { return maxEntries_; }
    size_t maxBytes() const { return maxBytes_; }

private:
    struct Entry {
        std::shared_ptr<const SignedDistanceFunction> field;
        size_t bytes = 0;
        uint64_t lastUse = 0;
    };
    void evictIfNeeded();
    std::unordered_map<uint64_t, Entry> entries_;
    size_t maxEntries_ = 256;
    size_t maxBytes_ = 32u * 1024u * 1024u;
    size_t bytes_ = 0;
    uint64_t hits_ = 0;
    uint64_t misses_ = 0;
    uint64_t evictions_ = 0;
    uint64_t tick_ = 0;
};
