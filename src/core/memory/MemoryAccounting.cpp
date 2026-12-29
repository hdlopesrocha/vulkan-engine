#include "src/core/memory/MemoryAccounting.hpp"

#include <algorithm>

namespace {

constexpr std::int64_t kCount = static_cast<std::int64_t>(kMemoryCategoryCount);
constexpr std::int64_t kSubCount =
    static_cast<std::int64_t>(kMemorySubsystemCount);

std::int64_t loadSigned(const std::atomic<std::int64_t>& value) {
    return value.load(std::memory_order_relaxed);
}

std::uint64_t positive(std::int64_t value) {
    return value > 0 ? static_cast<std::uint64_t>(value) : 0ull;
}

void atomicAdd(std::atomic<std::int64_t>& target, std::int64_t delta) {
    if (delta == 0) return;
    target.fetch_add(delta, std::memory_order_relaxed);
}

void atomicMax(std::atomic<std::uint64_t>& target, std::uint64_t value) {
    std::uint64_t current = target.load(std::memory_order_relaxed);
    while (value > current &&
           !target.compare_exchange_weak(current, value,
                                         std::memory_order_relaxed)) {
    }
}

} // namespace

MemoryAccounting::MemoryAccounting() {
    for (std::size_t i = 0; i < kMemoryCategoryCount; ++i) {
        categoryAllocated_[i].store(0, std::memory_order_relaxed);
        categoryUsed_[i].store(0, std::memory_order_relaxed);
        categoryReserved_[i].store(0, std::memory_order_relaxed);
    }
    for (std::size_t i = 0; i < kMemorySubsystemCount; ++i) {
        subsystemAllocated_[i].store(0, std::memory_order_relaxed);
        subsystemUsed_[i].store(0, std::memory_order_relaxed);
        subsystemReserved_[i].store(0, std::memory_order_relaxed);
    }
}

void MemoryAccounting::applyBytes(MemoryCategory category,
                                  MemorySubsystem subsystem,
                                  MemoryRegionId region, std::int64_t allocated,
                                  std::int64_t used, std::int64_t reserved) {
    const std::size_t cat = std::min<std::size_t>(
        static_cast<std::size_t>(category), kMemoryCategoryCount - 1u);
    const std::size_t sub = std::min<std::size_t>(
        static_cast<std::size_t>(subsystem), kMemorySubsystemCount - 1u);
    atomicAdd(categoryAllocated_[cat], allocated);
    atomicAdd(categoryUsed_[cat], used);
    atomicAdd(categoryReserved_[cat], reserved);
    atomicAdd(subsystemAllocated_[sub], allocated);
    atomicAdd(subsystemUsed_[sub], used);
    atomicAdd(subsystemReserved_[sub], reserved);

    if (region != kMemoryRegionGlobal) {
        std::lock_guard<std::mutex> lock(regionMutex_);
        const RegionKey key{region, subsystem};
        auto it = regions_.find(key);
        if (it == regions_.end()) {
            it = regions_.emplace(key, Triple{}).first;
        }
        it->second.allocated += allocated;
        it->second.used += used;
        it->second.reserved += reserved;
        if (it->second.allocated <= 0 && it->second.used <= 0 &&
            it->second.reserved <= 0) {
            regions_.erase(it);
        }
    }
}

void MemoryAccounting::updatePeaks() {
    std::int64_t totalAllocated = 0;
    std::int64_t totalUsed = 0;
    for (std::size_t i = 0; i < kMemoryCategoryCount; ++i) {
        totalAllocated += loadSigned(categoryAllocated_[i]);
        totalUsed += loadSigned(categoryUsed_[i]);
    }
    if (totalAllocated > 0)
        atomicMax(peakAllocated_, static_cast<std::uint64_t>(totalAllocated));
    if (totalUsed > 0)
        atomicMax(peakUsed_, static_cast<std::uint64_t>(totalUsed));
}

void MemoryAccounting::recordAllocation(std::uint64_t allocatedBytes,
                                        std::uint64_t usedBytes,
                                        std::uint64_t reservedBytes,
                                        MemoryCategory category,
                                        MemorySubsystem subsystem,
                                        MemoryRegionId region) {
    applyBytes(category, subsystem, region,
               static_cast<std::int64_t>(allocatedBytes),
               static_cast<std::int64_t>(usedBytes),
               static_cast<std::int64_t>(reservedBytes));
    allocationCount_.fetch_add(1, std::memory_order_relaxed);
    updatePeaks();
}

void MemoryAccounting::recordDeallocation(std::uint64_t allocatedBytes,
                                          std::uint64_t usedBytes,
                                          std::uint64_t reservedBytes,
                                          MemoryCategory category,
                                          MemorySubsystem subsystem,
                                          MemoryRegionId region) {
    applyBytes(category, subsystem, region,
               -static_cast<std::int64_t>(allocatedBytes),
               -static_cast<std::int64_t>(usedBytes),
               -static_cast<std::int64_t>(reservedBytes));
    deallocationCount_.fetch_add(1, std::memory_order_relaxed);
}

void MemoryAccounting::recordUsedDelta(MemoryCategory category,
                                       MemorySubsystem subsystem,
                                       MemoryRegionId region,
                                       std::int64_t deltaUsed) {
    if (deltaUsed == 0) return;
    const std::size_t cat = std::min<std::size_t>(
        static_cast<std::size_t>(category), kMemoryCategoryCount - 1u);
    const std::size_t sub = std::min<std::size_t>(
        static_cast<std::size_t>(subsystem), kMemorySubsystemCount - 1u);
    atomicAdd(categoryUsed_[cat], deltaUsed);
    atomicAdd(subsystemUsed_[sub], deltaUsed);
    if (region != kMemoryRegionGlobal) {
        std::lock_guard<std::mutex> lock(regionMutex_);
        const RegionKey key{region, subsystem};
        auto it = regions_.find(key);
        if (it == regions_.end()) {
            it = regions_.emplace(key, Triple{}).first;
        }
        it->second.used += deltaUsed;
    }
    if (deltaUsed > 0) updatePeaks();
}

void MemoryAccounting::recordObjectAllocation(std::uint64_t count) {
    allocationCount_.fetch_add(count, std::memory_order_relaxed);
}

void MemoryAccounting::recordObjectDeallocation(std::uint64_t count) {
    deallocationCount_.fetch_add(count, std::memory_order_relaxed);
}

void MemoryAccounting::recordReservation(std::uint64_t bytes, bool gpu) {
    if (gpu) pendingGpuReservation_.fetch_add(bytes, std::memory_order_relaxed);
    else pendingCpuReservation_.fetch_add(bytes, std::memory_order_relaxed);
}

void MemoryAccounting::releaseReservation(std::uint64_t bytes, bool gpu) {
    if (gpu) {
        const std::uint64_t before =
            pendingGpuReservation_.fetch_sub(bytes, std::memory_order_relaxed);
        if (before < bytes) pendingGpuReservation_.store(0, std::memory_order_relaxed);
    } else {
        const std::uint64_t before =
            pendingCpuReservation_.fetch_sub(bytes, std::memory_order_relaxed);
        if (before < bytes) pendingCpuReservation_.store(0, std::memory_order_relaxed);
    }
}

void MemoryAccounting::recordSharedBytesSaved(std::uint64_t bytes) {
    sharedBytesSaved_.fetch_add(bytes, std::memory_order_relaxed);
}

void MemoryAccounting::fillSnapshot(MemoryAccountingSnapshot& out) const {
    out.categories = {};
    out.subsystems = {};
    for (std::size_t i = 0; i < kMemoryCategoryCount; ++i) {
        const std::uint64_t allocated = positive(loadSigned(categoryAllocated_[i]));
        const std::uint64_t used = positive(loadSigned(categoryUsed_[i]));
        const std::uint64_t reserved = positive(loadSigned(categoryReserved_[i]));
        auto& entry = out.categories[i];
        entry.category = static_cast<MemoryCategory>(i);
        entry.usage.allocatedBytes = allocated;
        entry.usage.usedBytes = used;
        entry.usage.reservedBytes = reserved;
    }
    for (std::size_t i = 0; i < kMemorySubsystemCount; ++i) {
        const std::uint64_t allocated = positive(loadSigned(subsystemAllocated_[i]));
        const std::uint64_t used = positive(loadSigned(subsystemUsed_[i]));
        const std::uint64_t reserved = positive(loadSigned(subsystemReserved_[i]));
        auto& entry = out.subsystems[i];
        entry.subsystem = static_cast<MemorySubsystem>(i);
        entry.usage.allocatedBytes = allocated;
        entry.usage.usedBytes = used;
        entry.usage.reservedBytes = reserved;
    }

    out.allocatedBytes = 0;
    out.usedBytes = 0;
    out.reservedBytes = 0;
    for (const auto& entry : out.categories) {
        out.allocatedBytes += entry.usage.allocatedBytes;
        out.usedBytes += entry.usage.usedBytes;
        out.reservedBytes += entry.usage.reservedBytes;
    }
    out.gpuAllocatedBytes =
        out.categories[static_cast<std::size_t>(MemoryCategory::GpuResident)]
            .usage.allocatedBytes;
    out.cpuAllocatedBytes = out.allocatedBytes >= out.gpuAllocatedBytes
                                ? out.allocatedBytes - out.gpuAllocatedBytes
                                : 0;
    out.authoritativeBytes =
        out.categories[static_cast<std::size_t>(
                           MemoryCategory::AuthoritativeWorld)]
            .usage.allocatedBytes;
    out.reconstructibleBytes =
        out.categories[static_cast<std::size_t>(
                           MemoryCategory::ReconstructibleDerived)]
            .usage.allocatedBytes;
    out.transientBytes =
        out.categories[static_cast<std::size_t>(MemoryCategory::Transient)]
            .usage.allocatedBytes;
    out.peakAllocatedBytes = peakAllocated_.load(std::memory_order_relaxed);
    out.peakUsedBytes = peakUsed_.load(std::memory_order_relaxed);
    out.allocationCount = allocationCount_.load(std::memory_order_relaxed);
    out.deallocationCount = deallocationCount_.load(std::memory_order_relaxed);
    out.pendingAdmissionBytes =
        pendingCpuReservation_.load(std::memory_order_relaxed) +
        pendingGpuReservation_.load(std::memory_order_relaxed);
    out.sharedBytesSaved = sharedBytesSaved_.load(std::memory_order_relaxed);

    out.regions.clear();
    {
        std::lock_guard<std::mutex> lock(regionMutex_);
        out.regions.reserve(regions_.size());
        for (const auto& [key, triple] : regions_) {
            MemoryAccountingSnapshot::RegionUsage usage;
            usage.region = key.region;
            usage.subsystem = key.subsystem;
            usage.usage.allocatedBytes = positive(triple.allocated);
            usage.usage.usedBytes = positive(triple.used);
            usage.usage.reservedBytes = positive(triple.reserved);
            out.regions.push_back(usage);
        }
    }
}

void MemoryAccounting::resetPeaks() {
    std::uint64_t allocated = 0;
    std::uint64_t used = 0;
    for (std::size_t i = 0; i < kMemoryCategoryCount; ++i) {
        allocated += positive(loadSigned(categoryAllocated_[i]));
        used += positive(loadSigned(categoryUsed_[i]));
    }
    peakAllocated_.store(allocated, std::memory_order_relaxed);
    peakUsed_.store(used, std::memory_order_relaxed);
}

std::uint64_t MemoryAccounting::categoryAllocated(MemoryCategory category) const {
    const std::size_t index =
        std::min<std::size_t>(static_cast<std::size_t>(category),
                              kMemoryCategoryCount - 1u);
    return positive(categoryAllocated_[index].load(std::memory_order_relaxed));
}

std::uint64_t MemoryAccounting::subsystemAllocated(
    MemorySubsystem subsystem) const {
    const std::size_t index =
        std::min<std::size_t>(static_cast<std::size_t>(subsystem),
                              kMemorySubsystemCount - 1u);
    return positive(subsystemAllocated_[index].load(std::memory_order_relaxed));
}

std::uint64_t MemoryAccounting::totalAllocated() const {
    std::uint64_t total = 0;
    for (std::size_t i = 0; i < kMemoryCategoryCount; ++i)
        total += positive(categoryAllocated_[i].load(std::memory_order_relaxed));
    return total;
}

std::uint64_t MemoryAccounting::gpuAllocated() const {
    return categoryAllocated(MemoryCategory::GpuResident);
}

std::uint64_t MemoryAccounting::cpuAllocated() const {
    const std::uint64_t total = totalAllocated();
    const std::uint64_t gpu = gpuAllocated();
    return total >= gpu ? total - gpu : 0;
}

std::uint64_t MemoryAccounting::pendingReservationBytes(bool gpu) const {
    return gpu ? pendingGpuReservation_.load(std::memory_order_relaxed)
               : pendingCpuReservation_.load(std::memory_order_relaxed);
}

std::uint64_t MemoryAccounting::regionAllocated(
    MemoryRegionId region, MemorySubsystem subsystem) const {
    if (region == kMemoryRegionGlobal) return 0;
    std::lock_guard<std::mutex> lock(regionMutex_);
    const RegionKey key{region, subsystem};
    auto it = regions_.find(key);
    if (it == regions_.end()) return 0;
    return positive(it->second.allocated);
}

std::uint64_t MemoryAccounting::allocationCount() const {
    return allocationCount_.load(std::memory_order_relaxed);
}

std::uint64_t MemoryAccounting::deallocationCount() const {
    return deallocationCount_.load(std::memory_order_relaxed);
}
