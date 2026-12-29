#include "src/core/memory/GpuMemoryAccounting.hpp"

#include <algorithm>

void GpuMemoryAccounting::recordAllocation(std::uint64_t handle,
                                           GpuResourceKind kind,
                                           std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::size_t index = std::min<std::size_t>(
        static_cast<std::size_t>(kind), kGpuResourceKindCount - 1u);
    auto [it, inserted] = entries_.try_emplace(handle);
    if (!inserted) {
        // Replacing a live handle: subtract the previous usage first so
        // double-recording the same resource cannot double-count bytes.
        const std::size_t oldIndex = std::min<std::size_t>(
            static_cast<std::size_t>(it->second.kind), kGpuResourceKindCount - 1u);
        if (kinds_[oldIndex].allocatedBytes >= it->second.bytes)
            kinds_[oldIndex].allocatedBytes -= it->second.bytes;
        if (kinds_[oldIndex].liveCount > 0) --kinds_[oldIndex].liveCount;
        if (it->second.pendingDestroy &&
            pendingDestructionBytes_ >= it->second.bytes)
            pendingDestructionBytes_ -= it->second.bytes;
    }
    it->second = Entry{kind, bytes, false, 0};
    kinds_[index].allocatedBytes += bytes;
    kinds_[index].liveCount += 1;
    ++allocationCount_;
}

bool GpuMemoryAccounting::recordDeallocation(std::uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(handle);
    if (it == entries_.end()) return false;
    const std::size_t index = std::min<std::size_t>(
        static_cast<std::size_t>(it->second.kind), kGpuResourceKindCount - 1u);
    if (kinds_[index].allocatedBytes >= it->second.bytes)
        kinds_[index].allocatedBytes -= it->second.bytes;
    if (kinds_[index].liveCount > 0) --kinds_[index].liveCount;
    if (it->second.pendingDestroy &&
        pendingDestructionBytes_ >= it->second.bytes)
        pendingDestructionBytes_ -= it->second.bytes;
    entries_.erase(it);
    ++deallocationCount_;
    return true;
}

bool GpuMemoryAccounting::markDeferredDestroy(std::uint64_t handle,
                                              std::uint64_t fenceSerial) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(handle);
    if (it == entries_.end()) return false;
    if (it->second.pendingDestroy) {
        it->second.fenceSerial = fenceSerial;
        return true;
    }
    it->second.pendingDestroy = true;
    it->second.fenceSerial = fenceSerial;
    pendingDestructionBytes_ += it->second.bytes;
    return true;
}

bool GpuMemoryAccounting::completeDeferredDestroy(std::uint64_t handle) {
    return recordDeallocation(handle);
}

void GpuMemoryAccounting::recordDeferredDestroyBytes(std::uint64_t bytes,
                                                     std::uint64_t /*fenceSerial*/) {
    std::lock_guard<std::mutex> lock(mutex_);
    // Untracked deferred resources (e.g. raw Vulkan handles) are accounted
    // under the staging/temp bucket only for pending bytes so budgets do not
    // assume they are gone before the fence signals.
    pendingDestructionBytes_ += bytes;
}

void GpuMemoryAccounting::completeDeferredDestroyBytes(std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    pendingDestructionBytes_ =
        pendingDestructionBytes_ >= bytes ? pendingDestructionBytes_ - bytes : 0;
}

void GpuMemoryAccounting::setDriverHeapBudget(std::uint64_t usageBytes,
                                              std::uint64_t budgetBytes,
                                              std::uint64_t sizeBytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    driverHeapUsageBytes_ = usageBytes;
    driverHeapBudgetBytes_ = budgetBytes;
    driverHeapSizeBytes_ = sizeBytes;
    driverBudgetKnown_ = budgetBytes > 0 || sizeBytes > 0;
}

void GpuMemoryAccounting::setStaging(std::uint64_t capacityBytes,
                                     std::uint64_t inUseBytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    stagingCapacityBytes_ = capacityBytes;
    stagingInUseBytes_ = std::min(inUseBytes, capacityBytes);
}

void GpuMemoryAccounting::setUploadsInFlight(std::uint32_t count) {
    std::lock_guard<std::mutex> lock(mutex_);
    uploadsInFlight_ = count;
}

GpuMemoryAccounting::Snapshot GpuMemoryAccounting::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Snapshot out;
    out.kinds = {};
    for (std::size_t i = 0; i < kGpuResourceKindCount; ++i) {
        auto& entry = out.kinds[i];
        entry.allocatedBytes = kinds_[i].allocatedBytes;
        entry.liveCount = kinds_[i].liveCount;
    }
    // Pending destruction bytes are reported in total and added to the kind
    // breakdown of resources waiting on fences.
    for (const auto& [handle, entry] : entries_) {
        (void)handle;
        if (entry.pendingDestroy) {
            const std::size_t index = std::min<std::size_t>(
                static_cast<std::size_t>(entry.kind), kGpuResourceKindCount - 1u);
            out.kinds[index].pendingDestructionBytes += entry.bytes;
            out.pendingDestructionBytes += entry.bytes;
            out.trackedAllocatedBytes += entry.bytes;
        } else {
            out.trackedAllocatedBytes += entry.bytes;
        }
        ++out.liveResourceCount;
    }
    // `pendingDestructionBytes_` can include untracked deferred bytes.
    if (pendingDestructionBytes_ > out.pendingDestructionBytes)
        out.pendingDestructionBytes = pendingDestructionBytes_;
    out.allocationCount = allocationCount_;
    out.deallocationCount = deallocationCount_;
    out.driverHeapUsageBytes = driverHeapUsageBytes_;
    out.driverHeapBudgetBytes = driverHeapBudgetBytes_;
    out.driverHeapSizeBytes = driverHeapSizeBytes_;
    out.driverBudgetKnown = driverBudgetKnown_;
    out.stagingCapacityBytes = stagingCapacityBytes_;
    out.stagingInUseBytes = stagingInUseBytes_;
    out.uploadsInFlight = uploadsInFlight_;
    return out;
}

std::uint64_t GpuMemoryAccounting::pendingDestructionBytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pendingDestructionBytes_;
}

void GpuMemoryAccounting::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.clear();
    for (auto& usage : kinds_) usage = Usage{};
    allocationCount_ = 0;
    deallocationCount_ = 0;
    pendingDestructionBytes_ = 0;
    driverHeapUsageBytes_ = 0;
    driverHeapBudgetBytes_ = 0;
    driverHeapSizeBytes_ = 0;
    driverBudgetKnown_ = false;
    stagingCapacityBytes_ = 0;
    stagingInUseBytes_ = 0;
    uploadsInFlight_ = 0;
}
