#pragma once

#include <cstdint>

// Snapshot of one slab allocator's stable block table and memory state.
// `reservedBytes` is the logical capacity of active slabs (slab bytes still
// owned by the allocator); `liveBytes` is the logical object storage for live
// slots. Logical free slots (`freeSlots`) are not the same thing as OS-returned
// pages: `reclaimedSlabs` and `bytesReclaimed` count slabs whose backing storage
// has actually been released by the allocator.
struct AllocatorStats {
    std::uint64_t tableSlots = 0;
    std::uint64_t activeSlabs = 0;
    std::uint64_t emptySlabs = 0;
    std::uint64_t reclaimedSlabs = 0;
    std::uint64_t capacitySlots = 0;
    std::uint64_t liveSlots = 0;
    std::uint64_t freeSlots = 0;
    std::uint64_t reservedBytes = 0;
    std::uint64_t liveBytes = 0;
    std::uint64_t bytesReclaimed = 0;
    std::uint64_t budgetDeniedCount = 0;
    std::uint64_t allocationFailureCount = 0;
    std::uint64_t blockSizeSlots = 0;
    std::uint64_t slotBytes = 0;
};
