#pragma once

#include <cstdint>

// Explicit CPU-side progressive representation lifecycle state. Published
// means the current immutable node set is eligible/current in this model; no
// GPU publication, synchronization or renderer frame-slot transition occurs.
// Retired describes a superseded immutable snapshot retained for prior owners.
enum class ProgressiveRepresentationState : std::uint8_t {
    CoarseValid = 0,
    DetailWanted = 1,
    DataUnavailable = 2,
    Staged = 3,
    Eligible = 4,
    Published = 5,
    Retired = 6,
    Rejected = 7
};

inline constexpr const char* progressiveRepresentationStateName(
    ProgressiveRepresentationState state) {
    switch (state) {
        case ProgressiveRepresentationState::CoarseValid: return "CoarseValid";
        case ProgressiveRepresentationState::DetailWanted:
            return "DetailWanted";
        case ProgressiveRepresentationState::DataUnavailable:
            return "DataUnavailable";
        case ProgressiveRepresentationState::Staged: return "Staged";
        case ProgressiveRepresentationState::Eligible: return "Eligible";
        case ProgressiveRepresentationState::Published: return "Published";
        case ProgressiveRepresentationState::Retired: return "Retired";
        case ProgressiveRepresentationState::Rejected: return "Rejected";
    }
    return "Unknown";
}
