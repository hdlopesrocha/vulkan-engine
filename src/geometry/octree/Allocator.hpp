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

#include "src/core/memory/MemoryCategory.hpp"
#include "src/core/memory/MemoryRegionId.hpp"
#include "src/core/memory/MemorySubsystem.hpp"

class MemoryBudgetController;

template <typename T>
class Allocator {
private:
    struct Block {
        T* data;          // ponteiro para os elementos
        size_t startIndex; // índice global do primeiro elemento deste bloco
    };

    std::vector<Block> blocks;
    std::vector<T*> freeList;
    #ifndef NDEBUG
    std::unordered_set<T*> deallocatedSet;
    #endif
    const size_t blockSize;
    size_t totalAllocated = 0;
    size_t liveSlots_ = 0;
    mutable std::shared_mutex mutex;

    MemoryBudgetController* budgetController_ = nullptr;
    MemoryCategory memoryCategory_ = MemoryCategory::AuthoritativeWorld;
    MemorySubsystem memorySubsystem_ = MemorySubsystem::Octree;
    MemoryRegionId memoryRegion_ = kMemoryRegionGlobal;
    std::uint64_t budgetDeniedCount_ = 0;
    std::uint64_t allocationFailureCount_ = 0;

    bool allocateBlock();
    void recordUsedDelta(std::int64_t slotDelta);

public:
    Allocator(size_t blockSize_);

    ~Allocator();

    // -------------------
    // Alocação / Liberação
    // -------------------
    T* allocate();

    void deallocate(T* ptr);

    // -------------------
    // Index <-> Pointer O(1)
    // -------------------
    uint getIndex(T* ptr);

    T* getFromIndex(uint index);


    void getFromIndices(T * nodes[8], uint indices[8]);

    void reset();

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
    std::uint64_t budgetDeniedCount() const;
    std::uint64_t allocationFailureCount() const;
    std::size_t slotBytes() const { return sizeof(T); }
};

#include "src/geometry/octree/Allocator.tpp"
