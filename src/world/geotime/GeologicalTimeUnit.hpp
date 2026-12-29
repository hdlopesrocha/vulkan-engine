#pragma once

#include <cstdint>

// Display/conversion unit for geological ages. Canonical simulation storage is
// double precision years, which preserves sub-year resolution across billion-
// year timelines without integer overflow.
enum class GeologicalTimeUnit : std::uint8_t {
    Years = 0,
    ThousandYears,
    MillionYears,
    Count
};

inline const char* geologicalTimeUnitName(GeologicalTimeUnit unit) {
    switch (unit) {
        case GeologicalTimeUnit::Years: return "years";
        case GeologicalTimeUnit::ThousandYears: return "ka";
        case GeologicalTimeUnit::MillionYears: return "Ma";
        default: return "?";
    }
}
