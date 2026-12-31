#pragma once

#include <cstdint>

// Public diagnostic phase of a manager-owned pending page-out request.
// ReadyToDetach is entered after the provider returns Ready; the manager still
// revalidates ledger/header/tree generations before calling detachLocked.
enum class ChunkPageOutPhase : std::uint8_t {
    None = 0,
    Preparing,
    ReadyToDetach
};

inline constexpr const char* chunkPageOutPhaseName(ChunkPageOutPhase phase) {
    switch (phase) {
        case ChunkPageOutPhase::None: return "None";
        case ChunkPageOutPhase::Preparing: return "Preparing";
        case ChunkPageOutPhase::ReadyToDetach: return "ReadyToDetach";
    }
    return "Unknown";
}
