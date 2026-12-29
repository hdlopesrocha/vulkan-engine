#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "src/core/memory/MemoryCategory.hpp"
#include "src/core/memory/MemoryPressureLevel.hpp"
#include "src/core/memory/MemoryRegionId.hpp"
#include "src/core/memory/MemorySubsystem.hpp"

// Point-in-time accounting snapshot. `allocatedBytes` is the actual charged
// allocator capacity/payload bytes (including pool block slack); `usedBytes`
// is the logical live payload measured where the owner can report it;
// `reservedBytes` is the capacity held (for pools it equals allocatedBytes,
// for caches it is at least usedBytes). CPU and GPU figures are kept separate
// as well as viewable per category/subsystem/region.
struct MemoryAccountingSnapshot {
    struct Usage {
        std::uint64_t allocatedBytes = 0;
        std::uint64_t usedBytes = 0;
        std::uint64_t reservedBytes = 0;
    };
    struct CategoryUsage {
        MemoryCategory category = MemoryCategory::Transient;
        Usage usage;
    };
    struct SubsystemUsage {
        MemorySubsystem subsystem = MemorySubsystem::Other;
        Usage usage;
    };
    struct RegionUsage {
        MemoryRegionId region = kMemoryRegionGlobal;
        MemorySubsystem subsystem = MemorySubsystem::Other;
        Usage usage;
        std::uint64_t regionLimitBytes = 0;
    };
    struct CacheUsage {
        std::uint64_t id = 0;
        const char* name = nullptr;
        MemorySubsystem subsystem = MemorySubsystem::Other;
        MemoryCategory category = MemoryCategory::ReconstructibleDerived;
        std::uint64_t bytes = 0;
        std::uint64_t reclaimableBytes = 0;
        std::uint64_t entries = 0;
        std::uint64_t evictedEntries = 0;
        std::uint64_t evictedBytes = 0;
        std::uint64_t lastUseTick = 0;
    };

    std::uint64_t allocatedBytes = 0;
    std::uint64_t usedBytes = 0;
    std::uint64_t reservedBytes = 0;
    std::uint64_t cpuAllocatedBytes = 0;
    std::uint64_t gpuAllocatedBytes = 0;
    std::uint64_t peakAllocatedBytes = 0;
    std::uint64_t peakUsedBytes = 0;
    std::uint64_t allocationCount = 0;
    std::uint64_t deallocationCount = 0;
    std::uint64_t pendingAdmissionBytes = 0;
    std::uint64_t sharedBytesSaved = 0;
    std::uint64_t authoritativeBytes = 0;
    std::uint64_t reconstructibleBytes = 0;
    std::uint64_t transientBytes = 0;

    std::uint64_t cpuBudgetBytes = 0;
    std::uint64_t cpuUsableBytes = 0;
    std::uint64_t gpuBudgetBytes = 0;
    std::uint64_t gpuUsableBytes = 0;
    std::uint64_t totalEngineBudgetBytes = 0;
    MemoryPressureLevel pressure = MemoryPressureLevel::Normal;
    double pressureRatio = 0.0;
    bool hostMemoryReliable = false;
    std::uint64_t hostTotalBytes = 0;
    std::uint64_t hostAvailableBytes = 0;
    std::uint64_t processResidentBytes = 0;

    // Admission/eviction cumulative counters.
    std::uint64_t admissionGranted = 0;
    std::uint64_t admissionDeferred = 0;
    std::uint64_t admissionReduced = 0;
    std::uint64_t admissionEvicted = 0;
    std::uint64_t admissionFailed = 0;
    std::uint64_t evictionCount = 0;
    std::uint64_t evictedBytes = 0;
    std::string lastDiagnostic;

    std::array<CategoryUsage, kMemoryCategoryCount> categories{};
    std::array<SubsystemUsage, kMemorySubsystemCount> subsystems{};
    std::vector<RegionUsage> regions;
    std::vector<CacheUsage> caches;
};
