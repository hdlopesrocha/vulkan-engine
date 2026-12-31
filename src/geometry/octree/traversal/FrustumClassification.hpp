#pragma once

#include <cstdint>

// Conservative AABB-vs-frustum classification. Numeric order is also the
// visibility priority band (lower is higher priority): Inside = 0,
// Intersecting = 1, Outside = 2. Touching a frustum plane classifies as
// Intersecting, never Outside. Outside is a priority classification only; it
// never deletes or prevents evaluation of a cell.
enum class FrustumClassification : std::uint8_t {
    Inside = 0,
    Intersecting = 1,
    Outside = 2
};

inline constexpr const char* frustumClassificationName(
    FrustumClassification classification) {
    switch (classification) {
        case FrustumClassification::Inside: return "Inside";
        case FrustumClassification::Intersecting: return "Intersecting";
        case FrustumClassification::Outside: return "Outside";
    }
    return "Unknown";
}
