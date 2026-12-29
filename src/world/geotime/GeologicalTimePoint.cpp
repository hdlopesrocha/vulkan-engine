#include "src/world/geotime/GeologicalTimePoint.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace {
GeologicalTimeTicks clampTicks(double value) {
    if (!std::isfinite(value)) return 0;
    const double limit = static_cast<double>(
        std::numeric_limits<GeologicalTimeTicks>::max());
    if (value >= limit) return std::numeric_limits<GeologicalTimeTicks>::max();
    if (value <= -limit) return std::numeric_limits<GeologicalTimeTicks>::min();
    return static_cast<GeologicalTimeTicks>(std::llround(value));
}
} // namespace

GeologicalTimePoint GeologicalTimePoint::fromYears(double years) {
    return fromTicks(
        clampTicks(years * static_cast<double>(kGeologicalTimeTicksPerYear)));
}

GeologicalTimePoint GeologicalTimePoint::fromMillionYears(double millionYears) {
    return fromYears(millionYears * 1.0e6);
}

double GeologicalTimePoint::years() const {
    return static_cast<double>(ticks_) /
           static_cast<double>(kGeologicalTimeTicksPerYear);
}

double GeologicalTimePoint::millionYears() const {
    return years() / 1.0e6;
}

std::string GeologicalTimePoint::format() const {
    std::ostringstream out;
    const double myr = millionYears();
    if (std::abs(myr) >= 1.0) {
        out << myr << " Ma";
    } else {
        out << years() << " yr";
    }
    return out.str();
}

GeologicalTimePoint GeologicalTimePoint::interpolate(
    GeologicalTimePoint a, GeologicalTimePoint b, double t) {
    if (!std::isfinite(t)) return a;
    const double clamped = std::clamp(t, 0.0, 1.0);
    const double ticks =
        static_cast<double>(a.ticks_) +
        (static_cast<double>(b.ticks_) - static_cast<double>(a.ticks_)) *
            clamped;
    return fromTicks(clampTicks(ticks));
}
