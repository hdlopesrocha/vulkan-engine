#pragma once

#include <cstdint>

// Persistent octree node-payload deduplication counters. This is independent
// of ShapeSdfCache (the per-apply transient shape-evaluation cache).
struct OctreeNodePayloadPoolStats {
    uint64_t internCalls = 0;
    uint64_t reusableHits = 0;
    uint64_t uniquePayloads = 0;
    uint64_t liveReferences = 0;
    uint64_t payloadEntryBytes = 0;
    uint64_t sharedBytesSaved = 0;
};
