#pragma once

#include <compare>
#include <cstdint>

// Deterministic content-derived version of an immutable ProgressiveNodeSet.
// primary/secondary are two domain-separated 64-bit hashes over the exact
// canonical normalized content (no time, random, pointers, counters or
// unordered iteration). Equality checks both words; structural validation and
// full base-content checks provide explicit collision handling beyond hashes.
struct ProgressiveVersion {
    std::uint64_t primary = 0;
    std::uint64_t secondary = 0;

    constexpr bool operator==(const ProgressiveVersion&) const = default;
    constexpr bool operator!=(const ProgressiveVersion& other) const {
        return !(*this == other);
    }
    constexpr bool isZero() const { return primary == 0 && secondary == 0; }
    constexpr std::strong_ordering operator<=>(const ProgressiveVersion& other) const {
        if (primary < other.primary) return std::strong_ordering::less;
        if (primary > other.primary) return std::strong_ordering::greater;
        if (secondary < other.secondary) return std::strong_ordering::less;
        if (secondary > other.secondary) return std::strong_ordering::greater;
        return std::strong_ordering::equal;
    }
};
