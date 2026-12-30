#pragma once

#include <cstdint>

// Residency dimension of a persisted chunk. Storage persistence/dirtiness is
// tracked independently by ChunkDurabilityState; a chunk can be Resident and
// Dirty, or PagedOut and CleanPersisted, etc.
enum class ChunkResidencyState : std::uint8_t {
    Resident = 0,
    Unloading,
    PagedOut,
    Loading,
    Failed
};

inline constexpr const char* chunkResidencyStateName(
    ChunkResidencyState state) {
    switch (state) {
        case ChunkResidencyState::Resident: return "Resident";
        case ChunkResidencyState::Unloading: return "Unloading";
        case ChunkResidencyState::PagedOut: return "PagedOut";
        case ChunkResidencyState::Loading: return "Loading";
        case ChunkResidencyState::Failed: return "Failed";
    }
    return "Unknown";
}
