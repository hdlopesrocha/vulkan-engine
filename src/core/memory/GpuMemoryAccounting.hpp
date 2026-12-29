#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <unordered_map>

#include "src/core/memory/GpuResourceKind.hpp"

// Standalone GPU-resource accounting for the existing Vulkan/VMA path. It is
// deliberately independent from CPU accounting: driver heap usage/budget from
// VMA (or VK_EXT_memory_budget) plus tracked resource kinds, staging, pending
// deferred destruction and in-flight uploads. It never allocates or frees
// Vulkan resources; it only records lifetimes that the owning Vulkan code
// controls, and admission checks use its pending destruction bytes to avoid
// assuming memory is free before the fence has signalled.
class GpuMemoryAccounting {
public:
    struct Usage {
        std::uint64_t allocatedBytes = 0;
        std::uint64_t pendingDestructionBytes = 0;
        std::uint64_t liveCount = 0;
    };
    struct Snapshot {
        std::uint64_t trackedAllocatedBytes = 0;
        std::uint64_t pendingDestructionBytes = 0;
        std::uint64_t liveResourceCount = 0;
        std::uint64_t allocationCount = 0;
        std::uint64_t deallocationCount = 0;
        std::uint64_t driverHeapUsageBytes = 0;
        std::uint64_t driverHeapBudgetBytes = 0;
        std::uint64_t driverHeapSizeBytes = 0;
        bool driverBudgetKnown = false;
        std::uint64_t stagingCapacityBytes = 0;
        std::uint64_t stagingInUseBytes = 0;
        std::uint32_t uploadsInFlight = 0;
        std::array<Usage, kGpuResourceKindCount> kinds{};
    };

    struct PendingRecord {
        GpuResourceKind kind = GpuResourceKind::Other;
        std::uint64_t bytes = 0;
        std::uint64_t fenceSerial = 0;
    };

    void recordAllocation(std::uint64_t handle, GpuResourceKind kind,
                          std::uint64_t bytes);
    bool recordDeallocation(std::uint64_t handle);
    // Marks a tracked handle as waiting for a fence; its bytes stay counted in
    // pendedDestructionBytes (and within allocatedBytes) until
    // completeDeferredDestroy() is called after the fence signals.
    bool markDeferredDestroy(std::uint64_t handle, std::uint64_t fenceSerial);
    bool completeDeferredDestroy(std::uint64_t handle);
    void recordDeferredDestroyBytes(std::uint64_t bytes, std::uint64_t fenceSerial);
    void completeDeferredDestroyBytes(std::uint64_t bytes);

    void setDriverHeapBudget(std::uint64_t usageBytes,
                             std::uint64_t budgetBytes,
                             std::uint64_t sizeBytes);
    void setStaging(std::uint64_t capacityBytes,
                    std::uint64_t inUseBytes);
    void setUploadsInFlight(std::uint32_t count);

    Snapshot snapshot() const;
    std::uint64_t pendingDestructionBytes() const;
    void reset();

private:
    struct Entry {
        GpuResourceKind kind = GpuResourceKind::Other;
        std::uint64_t bytes = 0;
        bool pendingDestroy = false;
        std::uint64_t fenceSerial = 0;
    };
    mutable std::mutex mutex_;
    std::unordered_map<std::uint64_t, Entry> entries_;
    std::array<Usage, kGpuResourceKindCount> kinds_{};
    std::uint64_t allocationCount_ = 0;
    std::uint64_t deallocationCount_ = 0;
    std::uint64_t pendingDestructionBytes_ = 0;
    std::uint64_t driverHeapUsageBytes_ = 0;
    std::uint64_t driverHeapBudgetBytes_ = 0;
    std::uint64_t driverHeapSizeBytes_ = 0;
    bool driverBudgetKnown_ = false;
    std::uint64_t stagingCapacityBytes_ = 0;
    std::uint64_t stagingInUseBytes_ = 0;
    std::uint32_t uploadsInFlight_ = 0;
};
