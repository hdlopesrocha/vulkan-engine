#pragma once

#include <compare>
#include <cstdint>

// Inclusive half-open? No: inclusive Morton code range [first, last] in a
// fixed-depth ordering code space. `valid()` is false only for the default
// empty interval; invalid intervals contain nothing.
class MortonInterval {
public:
    constexpr MortonInterval() = default;

    static constexpr MortonInterval fromInclusive(std::uint64_t first,
                                                  std::uint64_t last) {
        MortonInterval interval;
        interval.first_ = first;
        interval.last_ = last;
        return interval;
    }

    static constexpr MortonInterval empty() { return MortonInterval(); }

    constexpr std::uint64_t first() const { return first_; }
    constexpr std::uint64_t last() const { return last_; }
    constexpr bool valid() const { return first_ <= last_; }
    constexpr bool contains(std::uint64_t code) const {
        return valid() && code >= first_ && code <= last_;
    }

    constexpr std::uint64_t count() const {
        return valid() ? (last_ - first_ + 1u) : 0u;
    }

    bool operator==(const MortonInterval&) const = default;
    auto operator<=>(const MortonInterval&) const = default;

private:
    std::uint64_t first_ = 1;
    std::uint64_t last_ = 0;
};
