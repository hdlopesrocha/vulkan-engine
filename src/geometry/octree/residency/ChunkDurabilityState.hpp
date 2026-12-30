#pragma once

#include <cstdint>

// Durability dimension of a packed chunk record. CleanPersisted means a
// validated durable file exists at the current live revision; Dirty/Saving
// never authorize page-out.
enum class ChunkDurabilityState : std::uint8_t {
    NeverPersisted = 0,
    Dirty,
    Saving,
    CleanPersisted
};

inline constexpr const char* chunkDurabilityStateName(
    ChunkDurabilityState state) {
    switch (state) {
        case ChunkDurabilityState::NeverPersisted: return "NeverPersisted";
        case ChunkDurabilityState::Dirty: return "Dirty";
        case ChunkDurabilityState::Saving: return "Saving";
        case ChunkDurabilityState::CleanPersisted: return "CleanPersisted";
    }
    return "Unknown";
}
