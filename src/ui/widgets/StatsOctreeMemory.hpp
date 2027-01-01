#pragma once

#include <cstdint>
#include <string>

// One scene layer's octree allocator/payload-pool row for the Stats widget.
// Values come from Octree::memoryStats() for the active scene layers.
struct StatsOctreeMemory {
    std::string layerName;
    std::uint64_t nodeLive = 0;
    std::uint64_t nodeCapacity = 0;
    std::uint64_t payloadUnique = 0;
    std::uint64_t payloadLiveReferences = 0;
    std::uint64_t payloadSharedBytesSaved = 0;
    std::uint64_t reservedBytes = 0;
    std::uint64_t usedBytes = 0;
    std::uint64_t budgetDeniedCount = 0;
    std::uint64_t emptySlabs = 0;
    std::uint64_t reclaimedSlabs = 0;
};
