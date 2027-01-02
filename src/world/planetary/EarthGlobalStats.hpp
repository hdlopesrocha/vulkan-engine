#pragma once

#include <array>
#include <cstdint>

#include "src/world/planetary/EarthSurfaceClass.hpp"

// Deterministic coverage/classification statistics of the generated global
// Earth spherical representation map. `completeCoverage` requires every
// longitude/latitude texel of the full 360x180 degree map to be finite and
// `hasLand`/`hasOcean` require the spherical surface to contain both classes.
struct EarthGlobalStats {
    int mapWidth = 0;
    int mapHeight = 0;
    std::uint64_t texelCount = 0;
    float minElevationMeters = 0.0f;
    float maxElevationMeters = 0.0f;
    float meanElevationMeters = 0.0f;
    float minSurfaceRadiusMeters = 0.0f;
    float maxSurfaceRadiusMeters = 0.0f;
    float landFraction = 0.0f;
    float oceanFraction = 0.0f;
    std::array<std::uint64_t, kEarthSurfaceClassCount> classCounts{};
    bool allTexelsFinite = false;
    bool completeCoverage = false;
    bool hasLand = false;
    bool hasOcean = false;
    bool proceduralGeography = true;
    bool measuredData = false;
    double buildMilliseconds = 0.0;
};
