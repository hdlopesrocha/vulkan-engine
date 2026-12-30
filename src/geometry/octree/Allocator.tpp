#pragma once

#include <algorithm>
#include <cstdlib>
#include <new>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/mman.h>
#endif

#include "src/core/memory/MemoryAllocationRequest.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"

template <typename T>
void* Allocator<T>::allocateSlabMemory(std::size_t bytes, bool& mapped) {
    mapped = false;
#if defined(__unix__) || defined(__APPLE__)
    void* ptr = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (ptr != MAP_FAILED) {
        mapped = true;
        return ptr;
    }
#endif
    return std::malloc(bytes);
}

template <typename T>
void Allocator<T>::releaseSlabMemory(void* ptr, std::size_t bytes, bool mapped) {
    if (!ptr) return;
#if defined(__unix__) || defined(__APPLE__)
    if (mapped) {
        ::munmap(ptr, bytes);
        return;
    }
#else
    (void)bytes;
    (void)mapped;
#endif
    std::free(ptr);
}

template <typename T>
bool Allocator<T>::allocateBlock() {
    if (blockSize == 0) {
        ++allocationFailureCount_;
        return false;
    }
    const std::size_t bytes = blockSize * sizeof(T);
    MemoryAdmissionResult admission;
    bool hasAdmission = false;
    if (budgetController_ != nullptr) {
        MemoryAllocationRequest request;
        request.bytes = static_cast<std::uint64_t>(bytes);
        request.category = memoryCategory_;
        request.subsystem = memorySubsystem_;
        request.region = memoryRegion_;
        request.priority = MemoryRequestPriority::High;
        request.authoritative =
            memoryCategory_ == MemoryCategory::AuthoritativeWorld;
        request.reconstructible = false;
        request.allowDetailReduction = false;
        request.deferrable = false;
        request.description = "octree pool block";
        admission = budgetController_->admit(request);
        if (!admission.admitted()) {
            ++budgetDeniedCount_;
            return false;
        }
        hasAdmission = true;
    }

    bool mapped = false;
    void* raw = allocateSlabMemory(bytes, mapped);
    if (!raw) {
        if (hasAdmission) admission.reservation.cancel();
        ++allocationFailureCount_;
        return false;
    }

    std::size_t slot = blocks.size();
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        if (!blocks[i].active) {
            slot = i;
            break;
        }
    }
    if (slot == blocks.size()) blocks.emplace_back();

    const std::size_t start = slot * blockSize;
    if (blockSize > 0 &&
        start > static_cast<std::size_t>(UINT_MAX) -
                    static_cast<std::size_t>(blockSize - 1)) {
        releaseSlabMemory(raw, bytes, mapped);
        if (hasAdmission) admission.reservation.cancel();
        ++allocationFailureCount_;
        if (!blocks[slot].active && slot + 1 == blocks.size()) {
            blocks.pop_back();
        }
        return false;
    }

    Block& block = blocks[slot];
    block.data = static_cast<T*>(raw);
    block.startIndex = start;
    block.liveCount = 0;
    block.reservedBytes = bytes;
    block.active = true;
    block.osMapped = mapped;
    block.liveBits.assign(blockSize, 0);

    const std::uint32_t base = static_cast<std::uint32_t>(start);
    if (freeListPos.size() < start + blockSize) {
        freeListPos.resize(start + blockSize, kNoFreeListPos);
    }
    for (std::size_t i = 0; i < blockSize; ++i) {
        const std::uint32_t index = base + static_cast<std::uint32_t>(i);
        freeListPos[index] = static_cast<std::uint32_t>(freeList.size());
        freeList.push_back(index);
        #ifndef NDEBUG
        deallocatedSet.insert(&block.data[i]);
        #endif
    }
    ++activeSlabs_;
    if (hasAdmission) admission.reservation.commit(bytes, 0);
    return true;
}

template <typename T>
Allocator<T>::Allocator(size_t blockSize_) : blockSize(blockSize_) {
}

template <typename T>
Allocator<T>::~Allocator() {
    std::unique_lock lock(mutex);
    destroyLiveObjectsLocked();
    freeList.clear();
    freeListPos.clear();
    #ifndef NDEBUG
    deallocatedSet.clear();
    #endif
    releaseAllSlabsLocked(false);
}

template <typename T>
void Allocator<T>::recordUsedDelta(std::int64_t slotDelta) {
    if (budgetController_ == nullptr) return;
    const std::int64_t byteDelta =
        slotDelta * static_cast<std::int64_t>(sizeof(T));
    budgetController_->accounting().recordUsedDelta(
        memoryCategory_, memorySubsystem_, memoryRegion_, byteDelta);
}

template <typename T>
void Allocator<T>::recordSlabDeallocation(std::size_t bytes) {
    if (budgetController_ == nullptr) return;
    const std::uint64_t amount = static_cast<std::uint64_t>(bytes);
    budgetController_->accounting().recordDeallocation(
        amount, 0, amount, memoryCategory_, memorySubsystem_, memoryRegion_);
}

template <typename T>
void Allocator<T>::recordObjectDeallocation(std::uint64_t count) {
    if (budgetController_ == nullptr) return;
    budgetController_->accounting().recordObjectDeallocation(count);
}

template <typename T>
T* Allocator<T>::allocate() {
    return emplace();
}

template <typename T>
template <typename... Args>
T* Allocator<T>::emplace(Args&&... args) {
    std::unique_lock lock(mutex);
    if (freeList.empty()) {
        if (!allocateBlock()) return nullptr;
    }
    if (freeList.empty()) return nullptr;

    const std::uint32_t index = freeList.back();
    const std::size_t blockIdx = static_cast<std::size_t>(index) / blockSize;
    const std::size_t offset = static_cast<std::size_t>(index) % blockSize;
    Block& block = blocks[blockIdx];
    if (!block.active || block.data == nullptr || offset >= blockSize ||
        block.liveBits[offset] != 0) {
        throw std::runtime_error("Allocator free list is inconsistent");
    }
    T* ptr = &block.data[offset];
    #ifndef NDEBUG
    if (deallocatedSet.find(ptr) == deallocatedSet.end()) {
        throw std::runtime_error("Double allocate!");
    }
    #endif
    ::new (static_cast<void*>(ptr)) T(std::forward<Args>(args)...);

    freeList.pop_back();
    if (index < freeListPos.size()) freeListPos[index] = kNoFreeListPos;
    block.liveBits[offset] = 1;
    ++block.liveCount;
    ++liveSlots_;
    #ifndef NDEBUG
    deallocatedSet.erase(ptr);
    #endif
    recordUsedDelta(1);
    if (budgetController_ != nullptr)
        budgetController_->accounting().recordObjectAllocation(1);
    return ptr;
}

template <typename T>
T* Allocator<T>::findActiveBlockSlot(T* ptr, std::size_t& outBlock,
                                      std::size_t& outOffset) const {
    if (!ptr) return nullptr;
    const std::uintptr_t address = reinterpret_cast<std::uintptr_t>(ptr);
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const Block& block = blocks[i];
        if (!block.active || !block.data) continue;
        const std::uintptr_t begin =
            reinterpret_cast<std::uintptr_t>(block.data);
        const std::uintptr_t end = begin + block.reservedBytes;
        if (address >= begin && address < end) {
            const std::uintptr_t diff = address - begin;
            if (diff % sizeof(T) != 0) return nullptr;
            const std::size_t offset = static_cast<std::size_t>(diff / sizeof(T));
            if (offset >= blockSize) return nullptr;
            outBlock = i;
            outOffset = offset;
            return ptr;
        }
    }
    return nullptr;
}

template <typename T>
void Allocator<T>::deallocate(T* ptr) {
    (void)deallocateInternal(ptr, false);
}

template <typename T>
bool Allocator<T>::deallocateAndReclaimIfSlabEmpty(T* ptr) {
    return deallocateInternal(ptr, true);
}

template <typename T>
bool Allocator<T>::deallocateInternal(T* ptr, bool reclaimIfSlabEmpty) {
    if (!ptr) return false;

    std::unique_lock lock(mutex);
    std::size_t blockIdx = 0;
    std::size_t offset = 0;
    if (!findActiveBlockSlot(ptr, blockIdx, offset)) {
        throw std::runtime_error("Pointer does not belong to allocator");
    }
    Block& block = blocks[blockIdx];
    if (offset >= block.liveBits.size() || block.liveBits[offset] == 0 ||
        block.liveCount == 0) {
        throw std::runtime_error("Double deallocate!");
    }
    #ifndef NDEBUG
    if (deallocatedSet.find(ptr) != deallocatedSet.end()) {
        throw std::runtime_error("Double deallocate!");
    }
    #endif

    ptr->~T();
    block.liveBits[offset] = 0;
    --block.liveCount;
    if (liveSlots_ > 0) --liveSlots_;
    const std::size_t startIndex = block.startIndex;
    const std::uint32_t index =
        static_cast<std::uint32_t>(startIndex + offset);
    if (index < freeListPos.size()) {
        freeListPos[index] = static_cast<std::uint32_t>(freeList.size());
    }
    freeList.push_back(index);
    #ifndef NDEBUG
    deallocatedSet.insert(ptr);
    #endif
    recordUsedDelta(-1);
    recordObjectDeallocation(1);

    if (reclaimIfSlabEmpty && block.liveCount == 0) {
        removeBlockFromFreeListLocked(block);
        #ifndef NDEBUG
        if (block.data) {
            for (std::size_t i = 0; i < blockSize; ++i) {
                deallocatedSet.erase(&block.data[i]);
            }
        }
        #endif
        releaseBlockLocked(block, true);
        return true;
    }
    return false;
}

template <typename T>
T* Allocator<T>::resolveIndexLocked(uint index) const {
    if (index == UINT_MAX) return nullptr;
    if (blockSize == 0) throw std::runtime_error("Invalid index");
    const std::size_t blockIdx = static_cast<std::size_t>(index) / blockSize;
    if (blockIdx >= blocks.size()) {
        throw std::runtime_error("Invalid index");
    }
    const Block& block = blocks[blockIdx];
    if (!block.active || block.data == nullptr) {
        throw std::runtime_error("Accessing released allocator slab");
    }
    const std::size_t offset = static_cast<std::size_t>(index) % blockSize;
    if (offset >= blockSize || offset >= block.liveBits.size() ||
        block.liveBits[offset] == 0) {
        throw std::runtime_error("Accessing deallocated pointer");
    }
    T* ptr = &block.data[offset];
    #ifndef NDEBUG
    if (deallocatedSet.find(ptr) != deallocatedSet.end()) {
        throw std::runtime_error("Accessing deallocated pointer");
    }
    #endif
    return ptr;
}

template <typename T>
uint Allocator<T>::getIndex(T* ptr) {
    if (!ptr) return UINT_MAX;

    std::shared_lock lock(mutex);
    std::size_t blockIdx = 0;
    std::size_t offset = 0;
    if (!findActiveBlockSlot(ptr, blockIdx, offset)) {
        throw std::runtime_error("Pointer does not belong to allocator");
    }
    const Block& block = blocks[blockIdx];
    if (offset >= block.liveBits.size() || block.liveBits[offset] == 0) {
        throw std::runtime_error("Pointer is not a live allocation");
    }
    const std::size_t index = block.startIndex + offset;
    if (index > static_cast<std::size_t>(UINT_MAX)) {
        throw std::runtime_error("Allocator index overflow");
    }
    return static_cast<uint>(index);
}

template <typename T>
T* Allocator<T>::getFromIndex(uint index) {
    if (index == UINT_MAX) return nullptr;

    std::shared_lock lock(mutex);
    return resolveIndexLocked(index);
}

template <typename T>
void Allocator<T>::getFromIndices(T * nodes[8], uint indices[8]) {
    std::shared_lock lock(mutex);
    T* resolved[8] = {nullptr, nullptr, nullptr, nullptr,
                      nullptr, nullptr, nullptr, nullptr};
    for (int i = 0; i < 8; ++i) {
        resolved[i] = resolveIndexLocked(indices[i]);
    }
    for (int i = 0; i < 8; ++i) nodes[i] = resolved[i];
}

template <typename T>
void Allocator<T>::removeBlockFromFreeListLocked(Block& block) {
    if (blockSize == 0) return;
    const std::size_t start = block.startIndex;
    for (std::size_t i = 0; i < blockSize; ++i) {
        const std::size_t index = start + i;
        if (index >= freeListPos.size()) continue;
        const std::uint32_t pos = freeListPos[index];
        if (pos == kNoFreeListPos) continue;
        const std::uint32_t last = freeList.back();
        freeList[pos] = last;
        if (last < freeListPos.size()) freeListPos[last] = pos;
        freeList.pop_back();
        freeListPos[index] = kNoFreeListPos;
    }
}

template <typename T>
void Allocator<T>::destroyLiveObjectsLocked() {
    if (liveSlots_ == 0) return;
    std::uint64_t destroyed = 0;
    for (Block& block : blocks) {
        if (!block.active || !block.data) continue;
        for (std::size_t i = 0; i < block.liveBits.size(); ++i) {
            if (block.liveBits[i] == 0) continue;
            T* ptr = &block.data[i];
            ptr->~T();
            block.liveBits[i] = 0;
            ++destroyed;
        }
        block.liveCount = 0;
    }
    if (destroyed > 0) {
        recordUsedDelta(-static_cast<std::int64_t>(
            destroyed * static_cast<std::uint64_t>(sizeof(T))));
        recordObjectDeallocation(destroyed);
    }
    liveSlots_ = 0;
}

template <typename T>
void Allocator<T>::releaseBlockLocked(Block& block, bool countReclaimed) {
    if (!block.active) return;
    const std::size_t bytes = block.reservedBytes;
    releaseSlabMemory(block.data, bytes, block.osMapped);
    recordSlabDeallocation(bytes);
    block.data = nullptr;
    block.active = false;
    block.osMapped = false;
    block.liveCount = 0;
    block.reservedBytes = 0;
    block.liveBits.clear();
    if (activeSlabs_ > 0) --activeSlabs_;
    if (countReclaimed) {
        ++reclaimedSlabs_;
        bytesReclaimed_ += static_cast<std::uint64_t>(bytes);
    }
}

template <typename T>
void Allocator<T>::releaseAllSlabsLocked(bool countReclaimed) {
    for (Block& block : blocks) {
        if (block.active) releaseBlockLocked(block, countReclaimed);
    }
}

template <typename T>
void Allocator<T>::reset() {
    std::unique_lock lock(mutex);
    destroyLiveObjectsLocked();
    freeList.clear();
    freeListPos.clear();
    #ifndef NDEBUG
    deallocatedSet.clear();
    #endif
    releaseAllSlabsLocked(true);
}

template <typename T>
std::size_t Allocator<T>::reclaimEmptySlabs() {
    std::unique_lock lock(mutex);
    std::size_t reclaimed = 0;
    for (std::size_t blockIdx = 0; blockIdx < blocks.size(); ++blockIdx) {
        Block& block = blocks[blockIdx];
        if (!block.active || block.liveCount != 0) continue;
        removeBlockFromFreeListLocked(block);
        #ifndef NDEBUG
        if (block.data) {
            for (std::size_t i = 0; i < blockSize; ++i) {
                deallocatedSet.erase(&block.data[i]);
            }
        }
        #endif
        releaseBlockLocked(block, true);
        ++reclaimed;
    }
    return reclaimed;
}

template <typename T>
void Allocator<T>::setMemoryAccount(MemoryBudgetController* controller,
                                    MemoryCategory category,
                                    MemorySubsystem subsystem,
                                    MemoryRegionId region) {
    std::unique_lock lock(mutex);
    budgetController_ = controller;
    memoryCategory_ = category;
    memorySubsystem_ = subsystem;
    memoryRegion_ = region;
}

template <typename T>
size_t Allocator<T>::capacitySlots() const {
    std::shared_lock lock(mutex);
    return activeSlabs_ * blockSize;
}

template <typename T>
size_t Allocator<T>::liveSlots() const {
    std::shared_lock lock(mutex);
    return liveSlots_;
}

template <typename T>
size_t Allocator<T>::freeSlots() const {
    std::shared_lock lock(mutex);
    return freeList.size();
}

template <typename T>
size_t Allocator<T>::blockCount() const {
    std::shared_lock lock(mutex);
    return activeSlabs_;
}

template <typename T>
std::size_t Allocator<T>::emptySlabCount() const {
    std::shared_lock lock(mutex);
    std::size_t count = 0;
    for (const Block& block : blocks) {
        if (block.active && block.liveCount == 0) ++count;
    }
    return count;
}

template <typename T>
std::size_t Allocator<T>::reclaimedSlabCount() const {
    std::shared_lock lock(mutex);
    return static_cast<std::size_t>(reclaimedSlabs_);
}

template <typename T>
std::uint64_t Allocator<T>::bytesReclaimed() const {
    std::shared_lock lock(mutex);
    return bytesReclaimed_;
}

template <typename T>
AllocatorStats Allocator<T>::stats() const {
    std::shared_lock lock(mutex);
    AllocatorStats result;
    result.tableSlots = static_cast<std::uint64_t>(blocks.size());
    result.activeSlabs = static_cast<std::uint64_t>(activeSlabs_);
    result.reclaimedSlabs = reclaimedSlabs_;
    result.capacitySlots =
        static_cast<std::uint64_t>(activeSlabs_) *
        static_cast<std::uint64_t>(blockSize);
    result.liveSlots = static_cast<std::uint64_t>(liveSlots_);
    result.freeSlots = static_cast<std::uint64_t>(freeList.size());
    result.bytesReclaimed = bytesReclaimed_;
    result.budgetDeniedCount = budgetDeniedCount_;
    result.allocationFailureCount = allocationFailureCount_;
    result.blockSizeSlots = static_cast<std::uint64_t>(blockSize);
    result.slotBytes = static_cast<std::uint64_t>(sizeof(T));
    for (const Block& block : blocks) {
        if (!block.active) continue;
        result.reservedBytes +=
            static_cast<std::uint64_t>(block.reservedBytes);
        if (block.liveCount == 0) ++result.emptySlabs;
    }
    result.liveBytes =
        static_cast<std::uint64_t>(liveSlots_) *
        static_cast<std::uint64_t>(sizeof(T));
    return result;
}

template <typename T>
std::uint64_t Allocator<T>::budgetDeniedCount() const {
    std::shared_lock lock(mutex);
    return budgetDeniedCount_;
}

template <typename T>
std::uint64_t Allocator<T>::allocationFailureCount() const {
    std::shared_lock lock(mutex);
    return allocationFailureCount_;
}
