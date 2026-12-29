#pragma once

#include <cstdint>
#include <string>

// Integer-based geological timeline time. Canonical representation is signed
// 64-bit ticks with 1 tick = 1/1000 year (milli-year resolution); this avoids
// low-precision absolute floating-point timestamps across Myr/Gyr timescales.
// Origin is the timeline start (elapsed = 0, direction forward toward present).
using GeologicalTimeTicks = std::int64_t;
inline constexpr GeologicalTimeTicks kGeologicalTimeTicksPerYear = 1000;

class GeologicalTimePoint {
public:
    constexpr GeologicalTimePoint() = default;
    explicit constexpr GeologicalTimePoint(GeologicalTimeTicks ticks)
        : ticks_(ticks) {}

    static constexpr GeologicalTimePoint fromTicks(GeologicalTimeTicks ticks) {
        return GeologicalTimePoint(ticks);
    }
    static GeologicalTimePoint fromYears(double years);
    static GeologicalTimePoint fromMillionYears(double millionYears);

    constexpr GeologicalTimeTicks ticks() const { return ticks_; }
    double years() const;
    double millionYears() const;
    bool valid() const { return ticks_ >= 0; }
    std::string format() const;

    constexpr GeologicalTimePoint operator+(GeologicalTimePoint other) const {
        return GeologicalTimePoint(ticks_ + other.ticks_);
    }
    constexpr GeologicalTimePoint operator-(GeologicalTimePoint other) const {
        return GeologicalTimePoint(ticks_ - other.ticks_);
    }
    constexpr GeologicalTimePoint& operator+=(GeologicalTimePoint other) {
        ticks_ += other.ticks_;
        return *this;
    }
    constexpr bool operator==(GeologicalTimePoint other) const {
        return ticks_ == other.ticks_;
    }
    constexpr bool operator!=(GeologicalTimePoint other) const {
        return ticks_ != other.ticks_;
    }
    constexpr bool operator<(GeologicalTimePoint other) const {
        return ticks_ < other.ticks_;
    }
    constexpr bool operator<=(GeologicalTimePoint other) const {
        return ticks_ <= other.ticks_;
    }
    constexpr bool operator>(GeologicalTimePoint other) const {
        return ticks_ > other.ticks_;
    }
    constexpr bool operator>=(GeologicalTimePoint other) const {
        return ticks_ >= other.ticks_;
    }

    // Deterministic interpolation between two integer timestamps; fractional
    // sub-tick result is rounded to nearest tick.
    static GeologicalTimePoint interpolate(GeologicalTimePoint a,
                                          GeologicalTimePoint b, double t);

private:
    GeologicalTimeTicks ticks_ = 0;
};
