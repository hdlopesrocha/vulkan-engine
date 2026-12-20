#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "src/geometry/octree/OctreeNodePayload.hpp"
#include "src/geometry/octree/OctreeNodePayloadPoolStats.hpp"

// Persistent, sharded, thread-safe shared-payload pool owned by
// OctreeAllocator. Nodes hold immutable payload pointers; editing a node
// re-interns a new payload (copy-on-write within the pool). This pool is
// deliberately separate from ShapeSdfCache, which caches per-apply SDF
// evaluations for the shape recursion.
class OctreeNodePayloadPool {
public:
    OctreeNodePayloadPool() = default;
    ~OctreeNodePayloadPool();
    OctreeNodePayloadPool(const OctreeNodePayloadPool&) = delete;
    OctreeNodePayloadPool& operator=(const OctreeNodePayloadPool&) = delete;

    const OctreeNodePayload* intern(const OctreeNodePayload& value);
    void retain(const OctreeNodePayload* payload);
    void release(const OctreeNodePayload* payload);
    void reset();
    OctreeNodePayloadPoolStats stats() const;

    static uint64_t hashPayload(const OctreeNodePayload& value);
    static bool payloadEqual(const OctreeNodePayload& a,
                             const OctreeNodePayload& b);

private:
    static constexpr size_t kShardCount = 16;
    struct Shard {
        mutable std::mutex mutex;
        std::unordered_map<uint64_t, std::vector<OctreeNodePayload*>> buckets;
    };
    size_t shardFor(uint64_t hash) const { return hash % kShardCount; }

    std::array<std::unique_ptr<Shard>, kShardCount> shards_{};
    mutable std::mutex statsMutex_;
    uint64_t internCalls_ = 0;
    uint64_t reusableHits_ = 0;
    uint64_t uniquePayloads_ = 0;
    uint64_t liveReferences_ = 0;
};
