#pragma once

#include <cstdint>

// Octree allocator/payload memory statistics. `reservedBytes` is the actual
// slab capacity reserved by the node, child-block and payload allocators;
// `usedBytes` is the live logical object storage. `budgetDeniedCount` counts
// block-growth admissions denied by the memory budget controller.
struct OctreeMemoryStats {
    std::uint64_t nodeLive = 0;
    std::uint64_t nodeCapacity = 0;
    std::uint64_t nodeBlocks = 0;
    std::uint64_t childLive = 0;
    std::uint64_t childCapacity = 0;
    std::uint64_t childBlocks = 0;
    std::uint64_t payloadUnique = 0;
    std::uint64_t payloadLiveReferences = 0;
    std::uint64_t payloadSlots = 0;
    std::uint64_t payloadCapacitySlots = 0;
    std::uint64_t payloadSharedBytesSaved = 0;
    std::uint64_t reservedBytes = 0;
    std::uint64_t usedBytes = 0;
    std::uint64_t budgetDeniedCount = 0;
    std::uint64_t allocationFailureCount = 0;
};
