#pragma once

#include <cstdint>

// Explicit readiness category supplied as cell input. It is a value only: the
// evaluator never looks up or mutates residency, renderer or GPU state. The
// numeric order is the readiness/work-class priority band (lower = preferred:
// ready/cheap to complete before waiting/unavailable). Mapping from existing
// engine concepts (documentation-only, no dependency):
//   GpuPublished    = exact content in a published raymarch table revision
//   StagedForGpu    = exact CPU data staged for derive/upload/publication
//   CpuResident     = ChunkResidencyState::Resident exact CPU chunk
//   DiskPersisted   = PagedOut exact persisted chunk available for page-in
//   Loading         = ChunkResidencyState::Loading / paging in progress
//   Unloading       = ChunkResidencyState::Unloading / pending detach
//   Unavailable     = missing/failed/unregistered/no exact data
//   CapPruned       = surface child pruned by the raymarch node/table cap
enum class CellReadiness : std::uint8_t {
    GpuPublished = 0,
    StagedForGpu = 1,
    CpuResident = 2,
    DiskPersisted = 3,
    Loading = 4,
    Unloading = 5,
    Unavailable = 6,
    CapPruned = 7
};

inline constexpr const char* cellReadinessName(CellReadiness readiness) {
    switch (readiness) {
        case CellReadiness::GpuPublished: return "GpuPublished";
        case CellReadiness::StagedForGpu: return "StagedForGpu";
        case CellReadiness::CpuResident: return "CpuResident";
        case CellReadiness::DiskPersisted: return "DiskPersisted";
        case CellReadiness::Loading: return "Loading";
        case CellReadiness::Unloading: return "Unloading";
        case CellReadiness::Unavailable: return "Unavailable";
        case CellReadiness::CapPruned: return "CapPruned";
    }
    return "Unknown";
}
