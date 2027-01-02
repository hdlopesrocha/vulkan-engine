#pragma once

#include <cstdint>
#include <string>

// Deterministic parameters of the persistent procedural lunar surface. Only
// Moon-local physical units (metres) are stored; the Moon orbital state is not
// part of the terrain and never changes these values.
class MoonTerrainParameters {
public:
    uint64_t seed = 1;
    float baseRadiusMeters = 1737400.0f;

    int largeCraterCount = 6;
    int mediumCraterCount = 24;
    int smallCraterCount = 72;
    float largeCraterMinRadiusMeters = 65000.0f;
    float largeCraterMaxRadiusMeters = 190000.0f;
    float mediumCraterMinRadiusMeters = 7000.0f;
    float mediumCraterMaxRadiusMeters = 45000.0f;
    float smallCraterMinRadiusMeters = 700.0f;
    float smallCraterMaxRadiusMeters = 5500.0f;
    float craterDepthRatio = 0.16f;
    float craterRimRatio = 0.22f;
    float craterSupportFactor = 1.8f;

    // Multipliers on the fixed deterministic relief spectrum: lowlands/maria,
    // highlands, ridged mountains, surface roughness and fine displacement.
    float baseReliefScale = 1.0f;
    float roughReliefScale = 1.0f;

    bool isValid(std::string* error = nullptr) const;
};
