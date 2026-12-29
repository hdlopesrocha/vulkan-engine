#pragma once

#include <cstdint>

#include "src/core/memory/MemoryCategory.hpp"
#include "src/core/memory/MemoryRegionId.hpp"
#include "src/core/memory/MemoryRequestPriority.hpp"
#include "src/core/memory/MemorySubsystem.hpp"

// Admission-control request. `bytes` is the actual/estimated charged bytes
// (allocator capacity, object storage, GPU allocation size). For reducible
// work set `minimumBytes > 0` (<= bytes) and `allowDetailReduction = true`;
// the controller then returns ReducedDetail with `detailScale` in
// MemoryAdmissionResult. `deferrable` allows the Deferred outcome instead of
// an immediate failure when memory is temporarily unavailable.
struct MemoryAllocationRequest {
    std::uint64_t bytes = 0;
    std::uint64_t minimumBytes = 0;
    MemoryCategory category = MemoryCategory::Transient;
    MemorySubsystem subsystem = MemorySubsystem::Other;
    MemoryRegionId region = kMemoryRegionGlobal;
    MemoryRequestPriority priority = MemoryRequestPriority::Normal;
    bool gpu = false;
    bool authoritative = false;
    bool reconstructible = false;
    bool allowEvictReconstructible = true;
    bool allowDetailReduction = false;
    bool deferrable = false;
    const char* description = nullptr;

    void sanitize() {
        if (minimumBytes > bytes) minimumBytes = 0;
        if (!allowDetailReduction) minimumBytes = 0;
        if (category == MemoryCategory::AuthoritativeWorld) authoritative = true;
        if (gpu) category = MemoryCategory::GpuResident;
        if (category == MemoryCategory::ReconstructibleDerived ||
            category == MemoryCategory::Transient) {
            // Transient scratch is not an evictable cache after admission;
            // only explicitly cage-like reconstructible requests mark it.
            if (category == MemoryCategory::ReconstructibleDerived)
                reconstructible = true;
        }
    }
};
