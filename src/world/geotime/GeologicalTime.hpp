#pragma once

#include <string>

#include "src/world/geotime/GeologicalTimeUnit.hpp"

// Deterministic geological duration/age value. `years` is the canonical value;
// `unit` is the preferred display unit. Conversions are exact powers of 1000.
struct GeologicalTime {
    double value = 0.0;
    GeologicalTimeUnit unit = GeologicalTimeUnit::Years;

    double years() const;
    double thousandYears() const;
    double millionYears() const;
    GeologicalTime inUnit(GeologicalTimeUnit target) const;
    std::string format() const;

    static GeologicalTime fromYears(double years);
    static GeologicalTime fromThousandYears(double thousandYears);
    static GeologicalTime fromMillionYears(double millionYears);
    static double toYears(double value, GeologicalTimeUnit unit);
};
