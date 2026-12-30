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
    std::uint64_t nodeEmptySlabs = 0;
    std::uint64_t nodeReclaimedSlabs = 0;
    std::uint64_t nodeReservedBytes = 0;
    std::uint64_t nodeLiveBytes = 0;
    std::uint64_t nodeReclaimedBytes = 0;
    std::uint64_t childLive = 0;
    std::uint64_t childCapacity = 0;
    std::uint64_t childBlocks = 0;
    std::uint64_t childEmptySlabs = 0;
    std::uint64_t childReclaimedSlabs = 0;
    std::uint64_t childReservedBytes = 0;
    std::uint64_t childLiveBytes = 0;
    std::uint64_t childReclaimedBytes = 0;
    std::uint64_t payloadUnique = 0;
    std::uint64_t payloadLiveReferences = 0;
    std::uint64_t payloadSlots = 0;
    std::uint64_t payloadCapacitySlots = 0;
    std::uint64_t payloadSharedBytesSaved = 0;
    std::uint64_t payloadActiveSlabs = 0;
    std::uint64_t payloadEmptySlabs = 0;
    std::uint64_t payloadReclaimedSlabs = 0;
    std::uint64_t payloadReservedBytes = 0;
    std::uint64_t payloadUsedBytes = 0;
    std::uint64_t payloadReclaimedBytes = 0;
    // Aggregate current-state and reclamation diagnostics across node,
    // child-block and payload allocators.
    std::uint64_t activeSlabs = 0;
    std::uint64_t emptySlabs = 0;
    std::uint64_t reclaimedSlabs = 0;
    std::uint64_t reservedBytes = 0;
    std::uint64_t usedBytes = 0;
    std::uint64_t liveBytes = 0;
    std::uint64_t bytesReclaimed = 0;
    std::uint64_t budgetDeniedCount = 0;
    std::uint64_t allocationFailureCount = 0;
};
