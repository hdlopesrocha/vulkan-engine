#pragma once

#include <cstdint>

// Value classification of one direct child slot/source record. Absent source
// data is never collapsed into a single sentinel: exact surface data, exact
// non-surface classification, known unavailable surface, loading, unknown,
// stale source and invalid child data are distinct. No residency dependency.
enum class RefinementReadiness : std::uint8_t {
    ExactSurface = 0,
    ExactNonSurfaceEmpty = 1,
    ExactNonSurfaceSolid = 2,
    KnownUnavailableSurface = 3,
    Loading = 4,
    Unknown = 5,
    StaleSource = 6,
    InvalidData = 7
};

inline constexpr const char* refinementReadinessName(
    RefinementReadiness readiness) {
    switch (readiness) {
        case RefinementReadiness::ExactSurface: return "ExactSurface";
        case RefinementReadiness::ExactNonSurfaceEmpty:
            return "ExactNonSurfaceEmpty";
        case RefinementReadiness::ExactNonSurfaceSolid:
            return "ExactNonSurfaceSolid";
        case RefinementReadiness::KnownUnavailableSurface:
            return "KnownUnavailableSurface";
        case RefinementReadiness::Loading: return "Loading";
        case RefinementReadiness::Unknown: return "Unknown";
        case RefinementReadiness::StaleSource: return "StaleSource";
        case RefinementReadiness::InvalidData: return "InvalidData";
    }
    return "Unknown";
}

inline constexpr bool isExactChildReadiness(RefinementReadiness readiness) {
    return readiness == RefinementReadiness::ExactSurface ||
           readiness == RefinementReadiness::ExactNonSurfaceEmpty ||
           readiness == RefinementReadiness::ExactNonSurfaceSolid;
}

inline constexpr bool isCompleteChildClassification(
    RefinementReadiness readiness) {
    return isExactChildReadiness(readiness) ||
           readiness == RefinementReadiness::KnownUnavailableSurface;
}

inline constexpr bool isFallbackReadiness(RefinementReadiness readiness) {
    return readiness == RefinementReadiness::KnownUnavailableSurface;
}

inline constexpr bool isDeferredReadiness(RefinementReadiness readiness) {
    return readiness == RefinementReadiness::Loading ||
           readiness == RefinementReadiness::Unknown;
}

inline constexpr bool isInvalidReadiness(RefinementReadiness readiness) {
    return readiness == RefinementReadiness::StaleSource ||
           readiness == RefinementReadiness::InvalidData;
}
