#include "src/world/geotime/GeologicalTime.hpp"

#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
double finiteOrZero(double value) { return std::isfinite(value) ? value : 0.0; }
}

double GeologicalTime::toYears(double input, GeologicalTimeUnit unit) {
    switch (unit) {
        case GeologicalTimeUnit::ThousandYears:
            return input * 1.0e3;
        case GeologicalTimeUnit::MillionYears:
            return input * 1.0e6;
        case GeologicalTimeUnit::Years:
        case GeologicalTimeUnit::Count:
        default:
            return input;
    }
}

double GeologicalTime::years() const {
    return toYears(finiteOrZero(value), unit);
}

double GeologicalTime::thousandYears() const { return years() / 1.0e3; }

double GeologicalTime::millionYears() const { return years() / 1.0e6; }

GeologicalTime GeologicalTime::inUnit(GeologicalTimeUnit target) const {
    const double y = years();
    GeologicalTime out;
    out.unit = target;
    switch (target) {
        case GeologicalTimeUnit::ThousandYears: out.value = y / 1.0e3; break;
        case GeologicalTimeUnit::MillionYears: out.value = y / 1.0e6; break;
        case GeologicalTimeUnit::Years:
        case GeologicalTimeUnit::Count:
        default:
            out.value = y;
            break;
    }
    return out;
}

std::string GeologicalTime::format() const {
    const double v = finiteOrZero(value);
    std::ostringstream ss;
    const double magnitude = std::abs(v);
    if (magnitude >= 1000.0)
        ss << std::fixed << std::setprecision(0) << v;
    else if (magnitude >= 10.0)
        ss << std::fixed << std::setprecision(1) << v;
    else
        ss << std::fixed << std::setprecision(2) << v;
    ss << ' ' << geologicalTimeUnitName(unit);
    return ss.str();
}

GeologicalTime GeologicalTime::fromYears(double years) {
    GeologicalTime out;
    out.value = finiteOrZero(years);
    out.unit = GeologicalTimeUnit::Years;
    return out;
}

GeologicalTime GeologicalTime::fromThousandYears(double thousandYears) {
    GeologicalTime out;
    out.value = finiteOrZero(thousandYears);
    out.unit = GeologicalTimeUnit::ThousandYears;
    return out;
}

GeologicalTime GeologicalTime::fromMillionYears(double millionYears) {
    GeologicalTime out;
    out.value = finiteOrZero(millionYears);
    out.unit = GeologicalTimeUnit::MillionYears;
    return out;
}
