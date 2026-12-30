#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "src/core/memory/MemoryRegionId.hpp"
#include "src/geometry/octree/Allocator.hpp"
#include "src/geometry/octree/OctreeNodePayload.hpp"
#include "src/geometry/octree/OctreeNodePayloadPoolStats.hpp"

class MemoryBudgetController;

// Persistent, sharded, thread-safe shared-payload pool owned by
// OctreeAllocator. Nodes hold immutable payload pointers; editing a node
// re-interns a new payload (copy-on-write within the pool). This pool is
// deliberately separate from ShapeSdfCache, which caches per-apply SDF
// evaluations for the shape recursion.
//
// Accounting: unique payload entries live in a bounded slab allocator charged
// to the AuthoritativeWorld/SdfPayload account once per unique payload; nodes
// sharing a payload are not double-counted. Shared allocation savings are
// reported through sharedBytesSaved.
class OctreeNodePayloadPool {
public:
    OctreeNodePayloadPool();
    ~OctreeNodePayloadPool();
    OctreeNodePayloadPool(const OctreeNodePayloadPool&) = delete;
    OctreeNodePayloadPool& operator=(const OctreeNodePayloadPool&) = delete;

    // Non-owning controller reference; must outlive the pool.
    void setMemoryAccount(MemoryBudgetController* controller,
                          MemoryRegionId region = kMemoryRegionGlobal);

    const OctreeNodePayload* intern(const OctreeNodePayload& value);
    void retain(const OctreeNodePayload* payload);
    void release(const OctreeNodePayload* payload);
    void reset();
    // Releases fully empty payload slabs. Must never free a slab with a live
    // payload entry/reference; safe to call concurrently with intern/release.
    std::size_t reclaimEmptySlabs();
    OctreeNodePayloadPoolStats stats() const;

    static uint64_t hashPayload(const OctreeNodePayload& value);
    static bool payloadEqual(const OctreeNodePayload& a,
                             const OctreeNodePayload& b);

private:
    static constexpr size_t kShardCount = 16;
    static constexpr size_t kPayloadBlockSize = 256;
    struct Shard {
        mutable std::mutex mutex;
        std::unordered_map<uint64_t, std::vector<OctreeNodePayload*>> buckets;
    };
    size_t shardFor(uint64_t hash) const { return hash % kShardCount; }

    std::array<std::unique_ptr<Shard>, kShardCount> shards_{};
    Allocator<OctreeNodePayload> payloadAllocator_{kPayloadBlockSize};
    OctreeNodePayload* fallbackPayload_ = nullptr;
    MemoryBudgetController* budgetController_ = nullptr;
    MemoryRegionId region_ = kMemoryRegionGlobal;
    mutable std::mutex statsMutex_;
    uint64_t internCalls_ = 0;
    uint64_t reusableHits_ = 0;
    uint64_t uniquePayloads_ = 0;
    uint64_t liveReferences_ = 0;
};
