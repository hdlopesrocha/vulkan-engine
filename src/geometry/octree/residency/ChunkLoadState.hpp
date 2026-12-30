#pragma once

#include <cstdint>

// Pager-side load operation state. This is not a residency state: live
// memory paging (Resident/PagedOut) is deliberately deferred to a later phase.
enum class ChunkLoadState : std::uint8_t {
    Idle = 0,
    Queued = 1,
    Loading = 2,
    Completed = 3,
    Failed = 4
};

inline constexpr const char* chunkLoadStateName(ChunkLoadState state) {
    switch (state) {
        case ChunkLoadState::Idle: return "Idle";
        case ChunkLoadState::Queued: return "Queued";
        case ChunkLoadState::Loading: return "Loading";
        case ChunkLoadState::Completed: return "Completed";
        case ChunkLoadState::Failed: return "Failed";
    }
    return "Unknown";
}
