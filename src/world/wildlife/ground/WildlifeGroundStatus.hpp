#pragma once

#include <cstdint>

// Explicit result status for a read-only world-space ground query. A failed
// query is never represented as a fabricated zero height or zero normal; every
// successful sample has status Valid and finite, normalized surface data.
enum class WildlifeGroundStatus : std::uint8_t {
    Valid = 0,
    InvalidQuery = 1,   // non-finite / unsupported X/Z input
    OutOfBounds = 2,    // outside the provider's finite supported domain
    NoSurface = 3,      // no ground crossing / missing octree node
    InvalidSurface = 4, // non-finite height, degenerate or non-upward normal
    Unavailable = 5,    // provider/backend unavailable
};

inline const char* wildlifeGroundStatusName(WildlifeGroundStatus status) {
    switch (status) {
        case WildlifeGroundStatus::Valid: return "valid";
        case WildlifeGroundStatus::InvalidQuery: return "invalid_query";
        case WildlifeGroundStatus::OutOfBounds: return "out_of_bounds";
        case WildlifeGroundStatus::NoSurface: return "no_surface";
        case WildlifeGroundStatus::InvalidSurface: return "invalid_surface";
        case WildlifeGroundStatus::Unavailable: return "unavailable";
    }
    return "unknown";
}
