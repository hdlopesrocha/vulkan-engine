#pragma once

#include <cstdlib>

#include "src/core/memory/MemoryAllocationRequest.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"

template <typename T>
bool Allocator<T>::allocateBlock() {
    const std::size_t bytes = blockSize * sizeof(T);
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
        MemoryAdmissionResult admission = budgetController_->admit(request);
        if (!admission.admitted()) {
            ++budgetDeniedCount_;
            return false;
        }
        T* data = static_cast<T*>(std::malloc(bytes));
        if (!data) {
            admission.reservation.cancel();
            ++allocationFailureCount_;
            return false;
        }
        admission.reservation.commit(bytes, 0);
        blocks.push_back({ data, totalAllocated });
        for (size_t i = 0; i < blockSize; ++i) {
            freeList.push_back(&data[i]);
            #ifndef NDEBUG
            deallocatedSet.insert(&data[i]);
            #endif
        }
        totalAllocated += blockSize;
        return true;
    }

    T* data = static_cast<T*>(std::malloc(bytes));
    if (!data) {
        ++allocationFailureCount_;
        return false;
    }

    blocks.push_back({ data, totalAllocated });

    for (size_t i = 0; i < blockSize; ++i) {
        freeList.push_back(&data[i]);
        #ifndef NDEBUG
        deallocatedSet.insert(&data[i]);
        #endif
    }

    totalAllocated += blockSize;
    return true;
}

template <typename T>
Allocator<T>::Allocator(size_t blockSize_) : blockSize(blockSize_) {
}

template <typename T>
Allocator<T>::~Allocator() {
    // Release the full reserved capacity and any still-live logical bytes so
    // controller accounting returns to zero when the owning octree dies.
    if (budgetController_ != nullptr) {
        const std::uint64_t capacityBytes =
            static_cast<std::uint64_t>(blocks.size()) * blockSize * sizeof(T);
        const std::uint64_t liveBytes =
            static_cast<std::uint64_t>(liveSlots_) * sizeof(T);
        if (capacityBytes > 0 || liveBytes > 0) {
            budgetController_->accounting().recordDeallocation(
                capacityBytes, liveBytes, capacityBytes, memoryCategory_,
                memorySubsystem_, memoryRegion_);
        }
    }
    for (auto &b : blocks) std::free(b.data);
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
T* Allocator<T>::allocate() {
    std::unique_lock lock(mutex);
    if (freeList.empty()) {
        if (!allocateBlock()) return nullptr;
    }

    T* ptr = freeList.back();
    freeList.pop_back();

    #ifndef NDEBUG
    if (deallocatedSet.find(ptr) == deallocatedSet.end()) {
        throw std::runtime_error("Double allocate!");
    }
    deallocatedSet.erase(ptr);
    #endif
    ++liveSlots_;
    recordUsedDelta(1);
    if (budgetController_ != nullptr)
        budgetController_->accounting().recordObjectAllocation(1);
    return ptr;
}

template <typename T>
void Allocator<T>::deallocate(T* ptr) {
    if (!ptr) return;

    std::unique_lock lock(mutex);
    #ifndef NDEBUG
    if (deallocatedSet.find(ptr) != deallocatedSet.end()) {
        throw std::runtime_error("Double deallocate!");
    }
    #endif
    #ifndef NDEBUG
    // check pointer belongs to a block
    bool valid = false;
    for (auto it = blocks.rbegin(); it != blocks.rend(); ++it) {
        auto &b = *it;
        if (ptr >= b.data && ptr < b.data + blockSize) { valid = true; break; }
    }
    assert(valid && "Pointer does not belong to allocator");
    #endif
    #ifndef NDEBUG
    deallocatedSet.insert(ptr);
    #endif
    freeList.push_back(ptr);
    if (liveSlots_ > 0) {
        --liveSlots_;
        recordUsedDelta(-1);
    }
    if (budgetController_ != nullptr)
        budgetController_->accounting().recordObjectDeallocation(1);
}

template <typename T>
uint Allocator<T>::getIndex(T* ptr) {
    if (!ptr) return UINT_MAX;

    std::shared_lock lock(mutex); // multiple allowed

    for (auto it = blocks.rbegin(); it != blocks.rend(); ++it) {
        auto &b = *it;
        if (ptr >= b.data && ptr < b.data + blockSize) {
            return static_cast<uint>(b.startIndex + (ptr - b.data));
        }
    }
    throw std::runtime_error("Pointer does not belong to allocator");
}

template <typename T>
T* Allocator<T>::getFromIndex(uint index) {
    if (index == UINT_MAX) return nullptr;

    std::shared_lock lock(mutex); // multiple allowed
    uint blockIdx = index / blockSize;
    if (blockIdx >= blocks.size()) {
        throw std::runtime_error("Invalid index");
    }
    uint offset = index % blockSize;

    Block& b = blocks[blockIdx];

    T* ptr = b.data + offset;

    #ifndef NDEBUG
    if (deallocatedSet.find(ptr) != deallocatedSet.end()) {
        throw std::runtime_error("Accessing deallocated pointer");
    }
    #endif

    return ptr;
}

template <typename T>
void Allocator<T>::getFromIndices(T * nodes[8], uint indices[8]) {
    std::shared_lock lock(mutex); // multiple allowed        

    for(int i = 0 ; i < 8 ; ++i) {
        uint index = indices[i];
        if (index == UINT_MAX) {
            nodes[i] = NULL;
            continue;
        }

        uint blockIdx = index / blockSize;
        if (blockIdx >= blocks.size()) {
            throw std::runtime_error("Invalid index");
        }
        uint offset = index % blockSize;
        T* ptr = &blocks[blockIdx].data[offset];

        #ifndef NDEBUG
        if (deallocatedSet.find(ptr) != deallocatedSet.end()) {
            throw std::runtime_error("Accessing deallocated pointer");
        }
        #endif

        nodes[i] = ptr;
    }
}

template <typename T>
void Allocator<T>::reset() {
    std::unique_lock lock(mutex);
    if (budgetController_ != nullptr && liveSlots_ > 0) {
        budgetController_->accounting().recordUsedDelta(
            memoryCategory_, memorySubsystem_, memoryRegion_,
            -static_cast<std::int64_t>(liveSlots_ * sizeof(T)));
        budgetController_->accounting().recordObjectDeallocation(liveSlots_);
    }
    liveSlots_ = 0;
    freeList.clear();
    #ifndef NDEBUG
    deallocatedSet.clear();
    #endif

    for (auto it = blocks.rbegin(); it != blocks.rend(); ++it) {
        auto &b = *it;
        for (size_t i = 0; i < blockSize; ++i) {
            T* ptr = &b.data[i];
            freeList.push_back(ptr);
            #ifndef NDEBUG
            deallocatedSet.insert(ptr);
            #endif
        }
    }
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
    return totalAllocated;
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
    return blocks.size();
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
