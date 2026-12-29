#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <unordered_map>

#include "src/core/memory/MemoryAccountingSnapshot.hpp"
#include "src/core/memory/MemoryCategory.hpp"
#include "src/core/memory/MemoryRegionId.hpp"
#include "src/core/memory/MemorySubsystem.hpp"

// Thread-safe low-overhead accounting store. Hot paths update fixed atomic
// category/subsystem slots; the per-region map is only touched when a region is
// supplied (streaming/geology region buffers), never per octree node.
class MemoryAccounting {
public:
    MemoryAccounting();

    MemoryAccounting(const MemoryAccounting&) = delete;
    MemoryAccounting& operator=(const MemoryAccounting&) = delete;

    // Actual charged bytes (allocated/reserved capacity). `used` is optional
    // logical live bytes; `allocationCount` is bumped once per call.
    void recordAllocation(std::uint64_t allocatedBytes,
                          std::uint64_t usedBytes,
                          std::uint64_t reservedBytes,
                          MemoryCategory category,
                          MemorySubsystem subsystem,
                          MemoryRegionId region = kMemoryRegionGlobal);
    void recordDeallocation(std::uint64_t allocatedBytes,
                            std::uint64_t usedBytes,
                            std::uint64_t reservedBytes,
                            MemoryCategory category,
                            MemorySubsystem subsystem,
                            MemoryRegionId region = kMemoryRegionGlobal);

    // Logical used bytes change inside an already-reserved pool/cache.
    void recordUsedDelta(MemoryCategory category, MemorySubsystem subsystem,
                         MemoryRegionId region, std::int64_t deltaUsed);

    // Logical object allocation/deallocation events without changing bytes
    // (pool slot acquire/release). Bytes are already charged at pool grow.
    void recordObjectAllocation(std::uint64_t count = 1);
    void recordObjectDeallocation(std::uint64_t count = 1);

    // Admission reservations (bytes pending commit/cancel), counted separately
    // from committed allocations by the controller.
    void recordReservation(std::uint64_t bytes, bool gpu);
    void releaseReservation(std::uint64_t bytes, bool gpu);

    void recordSharedBytesSaved(std::uint64_t bytes);

    void fillSnapshot(MemoryAccountingSnapshot& out) const;
    void resetPeaks();

    std::uint64_t categoryAllocated(MemoryCategory category) const;
    std::uint64_t subsystemAllocated(MemorySubsystem subsystem) const;
    std::uint64_t totalAllocated() const;
    std::uint64_t gpuAllocated() const;
    std::uint64_t cpuAllocated() const;
    std::uint64_t pendingReservationBytes(bool gpu) const;
    std::uint64_t regionAllocated(MemoryRegionId region,
                                  MemorySubsystem subsystem) const;
    std::uint64_t allocationCount() const;
    std::uint64_t deallocationCount() const;

private:
    struct Triple {
        std::int64_t allocated = 0;
        std::int64_t used = 0;
        std::int64_t reserved = 0;
    };
    struct RegionKey {
        MemoryRegionId region = kMemoryRegionGlobal;
        MemorySubsystem subsystem = MemorySubsystem::Other;
        bool operator==(const RegionKey& other) const {
            return region == other.region && subsystem == other.subsystem;
        }
    };
    struct RegionKeyHash {
        std::size_t operator()(const RegionKey& key) const {
            std::uint64_t h = key.region;
            h ^= static_cast<std::uint64_t>(key.subsystem) * 1099511628211ull;
            h ^= h >> 29;
            h *= 0xbf58476d1ce4e5b9ull;
            return static_cast<std::size_t>(h ^ (h >> 31));
        }
    };

    std::array<std::atomic<std::int64_t>, kMemoryCategoryCount> categoryAllocated_{};
    std::array<std::atomic<std::int64_t>, kMemoryCategoryCount> categoryUsed_{};
    std::array<std::atomic<std::int64_t>, kMemoryCategoryCount> categoryReserved_{};
    std::array<std::atomic<std::int64_t>, kMemorySubsystemCount> subsystemAllocated_{};
    std::array<std::atomic<std::int64_t>, kMemorySubsystemCount> subsystemUsed_{};
    std::array<std::atomic<std::int64_t>, kMemorySubsystemCount> subsystemReserved_{};

    mutable std::mutex regionMutex_;
    std::unordered_map<RegionKey, Triple, RegionKeyHash> regions_;

    std::atomic<std::uint64_t> peakAllocated_{0};
    std::atomic<std::uint64_t> peakUsed_{0};
    std::atomic<std::uint64_t> allocationCount_{0};
    std::atomic<std::uint64_t> deallocationCount_{0};
    std::atomic<std::uint64_t> pendingCpuReservation_{0};
    std::atomic<std::uint64_t> pendingGpuReservation_{0};
    std::atomic<std::uint64_t> sharedBytesSaved_{0};

    void applyBytes(MemoryCategory category, MemorySubsystem subsystem,
                    MemoryRegionId region, std::int64_t allocated,
                    std::int64_t used, std::int64_t reserved);
    void updatePeaks();
};
