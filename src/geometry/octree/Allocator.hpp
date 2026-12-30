#pragma once
#include <vector>
#include <unordered_set>
#include <mutex>
#include <shared_mutex>
#include <cassert>
#include <cstdlib>
#include <climits>
#include <stdexcept>
#include <cstdint>
#include <cstddef>
#include <utility>

#include "src/core/memory/MemoryCategory.hpp"
#include "src/core/memory/MemoryRegionId.hpp"
#include "src/core/memory/MemorySubsystem.hpp"
#include "src/geometry/octree/AllocatorStats.hpp"

class MemoryBudgetController;

// Stable-slot slab allocator with non-compacting slab reclamation.
//
// Slabs occupy immutable table positions; `blockIdx = index / blockSize` and
// `startIndex = blockIdx * blockSize` remain valid while any slab in the table
// is live. Empty slabs become eligible once their live object count reaches
// zero and can be released explicitly with reclaimEmptySlabs(); the table slot
// is kept (with its original index range) for later reuse. Releases never move
// surviving slabs or rewrite their indices.
//
// Object lifetime is owned by the allocator: allocate()/emplace() construct T
// in the slot, deallocate() destroys T before returning the slot to the free
// list, and reset()/destruction destroy every still-live T before any slab
// backing storage is released.
template <typename T>
class Allocator {
private:
    struct Block {
        T* data = nullptr;
        size_t startIndex = 0;   // stable blockIdx * blockSize
        size_t liveCount = 0;    // live T objects in this slab
        std::size_t reservedBytes = 0;
        bool active = false;     // slab currently owns storage
        bool osMapped = false;   // storage came from mmap (unmap on release)
        std::vector<std::uint8_t> liveBits;
    };

    std::vector<Block> blocks;
    std::vector<std::uint32_t> freeList;
    // Position of each free slot index in freeList (UINT_MAX when allocated or
    // inactive). Enables O(blockSize) targeted slab reclamation instead of a
    // full free-list scan per released payload.
    std::vector<std::uint32_t> freeListPos;
    static constexpr std::uint32_t kNoFreeListPos = UINT_MAX;
    #ifndef NDEBUG
    std::unordered_set<T*> deallocatedSet;
    #endif
    const size_t blockSize;
    size_t liveSlots_ = 0;
    size_t activeSlabs_ = 0;
    std::uint64_t reclaimedSlabs_ = 0;
    std::uint64_t bytesReclaimed_ = 0;
    mutable std::shared_mutex mutex;

    MemoryBudgetController* budgetController_ = nullptr;
    MemoryCategory memoryCategory_ = MemoryCategory::AuthoritativeWorld;
    MemorySubsystem memorySubsystem_ = MemorySubsystem::Octree;
    MemoryRegionId memoryRegion_ = kMemoryRegionGlobal;
    std::uint64_t budgetDeniedCount_ = 0;
    std::uint64_t allocationFailureCount_ = 0;

    bool allocateBlock();
    void removeBlockFromFreeListLocked(Block& block);
    bool deallocateInternal(T* ptr, bool reclaimIfSlabEmpty);
    void recordUsedDelta(std::int64_t slotDelta);
    void recordSlabDeallocation(std::size_t bytes);
    void recordObjectDeallocation(std::uint64_t count);
    T* findActiveBlockSlot(T* ptr, std::size_t& outBlock,
                           std::size_t& outOffset) const;
    T* resolveIndexLocked(uint index) const;
    void destroyLiveObjectsLocked();
    void releaseAllSlabsLocked(bool countReclaimed);
    void releaseBlockLocked(Block& block, bool countReclaimed);
    static void* allocateSlabMemory(std::size_t bytes, bool& mapped);
    static void releaseSlabMemory(void* ptr, std::size_t bytes, bool mapped);

public:
    explicit Allocator(size_t blockSize_);

    ~Allocator();

    Allocator(const Allocator&) = delete;
    Allocator& operator=(const Allocator&) = delete;

    // -------------------
    // Alocação / Liberação
    // -------------------
    T* allocate();

    // Constructs T with explicit constructor arguments in a fresh slot.
    template <typename... Args>
    T* emplace(Args&&... args);

    void deallocate(T* ptr);

    // Deallocates T and, when that slab's live count reaches zero, releases
    // only that slab in O(blockSize) (no whole-table/free-list scan). Returns
    // true when the slab was reclaimed.
    bool deallocateAndReclaimIfSlabEmpty(T* ptr);

    // -------------------
    // Index <-> Pointer O(1)
    // -------------------
    uint getIndex(T* ptr);

    T* getFromIndex(uint index);


    void getFromIndices(T * nodes[8], uint indices[8]);

    // Destroys every live object and releases all slab storage. Table slots
    // stay reusable with their original index ranges.
    void reset();

    // Releases every active slab whose live object count is zero. Returns the
    // number of slabs reclaimed. Safe to call concurrently with allocate(),
    // deallocate() and index lookups under the allocator lock.
    std::size_t reclaimEmptySlabs();

    // Memory management integration. Safe to call before first allocation;
    // the controller is non-owning and must outlive this allocator.
    void setMemoryAccount(MemoryBudgetController* controller,
                          MemoryCategory category,
                          MemorySubsystem subsystem,
                          MemoryRegionId region = kMemoryRegionGlobal);
    void setMemoryRegion(MemoryRegionId region) { memoryRegion_ = region; }
    MemoryBudgetController* memoryController() const { return budgetController_; }

    size_t capacitySlots() const;
    size_t liveSlots() const;
    size_t freeSlots() const;
    size_t blockCount() const;
    std::size_t emptySlabCount() const;
    std::size_t reclaimedSlabCount() const;
    std::uint64_t bytesReclaimed() const;
    AllocatorStats stats() const;
    std::uint64_t budgetDeniedCount() const;
    std::uint64_t allocationFailureCount() const;
    std::size_t slotBytes() const { return sizeof(T); }
};

#include "src/geometry/octree/Allocator.tpp"
