#pragma once

#include <cstdint>

// Persistent octree node-payload deduplication counters and pool memory stats.
// This is independent of ShapeSdfCache (the per-apply transient shape
// evaluation cache).
struct OctreeNodePayloadPoolStats {
    uint64_t internCalls = 0;
    uint64_t reusableHits = 0;
    uint64_t uniquePayloads = 0;
    uint64_t liveReferences = 0;
    uint64_t payloadEntryBytes = 0;
    uint64_t sharedBytesSaved = 0;
    // Actual slab allocator capacity and live logical bytes.
    uint64_t reservedBytes = 0;
    uint64_t usedBytes = 0;
    uint64_t capacitySlots = 0;
    uint64_t liveSlots = 0;
    uint64_t budgetDeniedCount = 0;
    // Stable-slab reclamation diagnostics.
    uint64_t activeSlabs = 0;
    uint64_t emptySlabs = 0;
    uint64_t reclaimedSlabs = 0;
    uint64_t bytesReclaimed = 0;
    uint64_t allocationFailureCount = 0;
};
