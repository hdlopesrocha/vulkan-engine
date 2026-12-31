#pragma once

#include <cstdint>

// CPU-only external-consumer gate result for an asynchronous page-out request.
// A provider must never block: Pending means the manager retains the
// Unloading reservation and polls again on a later bounded maintenance pass.
enum class ChunkQuiescenceStatus : std::uint8_t {
    Ready = 0,
    Pending,
    Refused
};

inline constexpr const char* chunkQuiescenceStatusName(
    ChunkQuiescenceStatus status) {
    switch (status) {
        case ChunkQuiescenceStatus::Ready: return "Ready";
        case ChunkQuiescenceStatus::Pending: return "Pending";
        case ChunkQuiescenceStatus::Refused: return "Refused";
    }
    return "Unknown";
}
