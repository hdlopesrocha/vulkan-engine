#pragma once

#include <cstdint>

// Hierarchical ecological representation per world-space cell.
// Detailed: individual organisms (trees/shrubs) updated individually.
// Cohort: aggregated species cohorts for intermediate distances.
// Statistical: long-range aggregate population/biomass evolution.
enum class EcologicalRepresentation : std::uint8_t {
    Detailed = 0,
    Cohort,
    Statistical,
    Count
};

inline const char* ecologicalRepresentationName(
    EcologicalRepresentation representation) {
    switch (representation) {
        case EcologicalRepresentation::Detailed: return "Detailed";
        case EcologicalRepresentation::Cohort: return "Cohort";
        case EcologicalRepresentation::Statistical: return "Statistical";
        default: return "?";
    }
}
