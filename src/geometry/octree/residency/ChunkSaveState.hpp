#pragma once

#include <cstdint>

enum class ChunkSaveState : std::uint8_t {
    Clean = 0,
    Dirty = 1,
    Queued = 2,
    Saving = 3,
    Failed = 4
};

inline constexpr const char* chunkSaveStateName(ChunkSaveState state) {
    switch (state) {
        case ChunkSaveState::Clean: return "Clean";
        case ChunkSaveState::Dirty: return "Dirty";
        case ChunkSaveState::Queued: return "Queued";
        case ChunkSaveState::Saving: return "Saving";
        case ChunkSaveState::Failed: return "Failed";
    }
    return "Unknown";
}
