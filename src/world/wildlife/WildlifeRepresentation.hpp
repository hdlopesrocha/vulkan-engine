#pragma once

#include <cstdint>

enum class WildlifeRepresentation : std::uint8_t {
    Detailed = 0,
    Cohort,
    Statistical,
    Count
};

inline const char* wildlifeRepresentationName(WildlifeRepresentation r) {
    switch (r) {
        case WildlifeRepresentation::Detailed: return "Detailed";
        case WildlifeRepresentation::Cohort: return "Cohort";
        case WildlifeRepresentation::Statistical: return "Statistical";
        default: return "?";
    }
}
