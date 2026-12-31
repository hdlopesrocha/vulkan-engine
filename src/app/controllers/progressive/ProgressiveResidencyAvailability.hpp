#pragma once

#include <cstdint>

// Explicit residency/availability classification for one chunk source used by
// Task E. Missing/loading/stale/corrupt/unsupported sources never mean
// Empty/Solid source geometry.
enum class ProgressiveResidencyAvailability : std::uint8_t {
    ResidentExact = 0,
    PageInRequested,
    PageInLoading,
    Unloading,
    PagedOutExact,
    FailedRetryable,
    MissingRecord,
    MissingPersisted,
    CorruptPersisted,
    StaleRevision,
    UnsupportedRepresentation,
    InvalidRecord
};

inline constexpr const char* progressiveResidencyAvailabilityName(
    ProgressiveResidencyAvailability availability) {
    switch (availability) {
        case ProgressiveResidencyAvailability::ResidentExact:
            return "ResidentExact";
        case ProgressiveResidencyAvailability::PageInRequested:
            return "PageInRequested";
        case ProgressiveResidencyAvailability::PageInLoading:
            return "PageInLoading";
        case ProgressiveResidencyAvailability::Unloading:
            return "Unloading";
        case ProgressiveResidencyAvailability::PagedOutExact:
            return "PagedOutExact";
        case ProgressiveResidencyAvailability::FailedRetryable:
            return "FailedRetryable";
        case ProgressiveResidencyAvailability::MissingRecord:
            return "MissingRecord";
        case ProgressiveResidencyAvailability::MissingPersisted:
            return "MissingPersisted";
        case ProgressiveResidencyAvailability::CorruptPersisted:
            return "CorruptPersisted";
        case ProgressiveResidencyAvailability::StaleRevision:
            return "StaleRevision";
        case ProgressiveResidencyAvailability::UnsupportedRepresentation:
            return "UnsupportedRepresentation";
        case ProgressiveResidencyAvailability::InvalidRecord:
            return "InvalidRecord";
    }
    return "Unknown";
}
