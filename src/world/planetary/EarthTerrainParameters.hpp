#pragma once

#include <cstdint>
#include <string>

// Deterministic parameters of the persistent procedural Earth surface. Only
// planet-fixed physical units (metres) and dimensionless scales are stored;
// Earth's astronomical centre, orientation and rotation state are separate.
// The geography is deterministic procedural data (fictional continental
// layout + seeded noise), never a measured Earth dataset.
class EarthTerrainParameters {
public:
    uint64_t seed = 1;
    float baseRadiusMeters = 6371000.0f;
    float seaLevelMeters = 0.0f;

    float continentReliefScale = 1.0f;
    float mountainReliefScale = 1.0f;
    float detailReliefScale = 1.0f;
    float oceanDepthScale = 1.0f;

    // Global spherical representation texture resolution used by the GPU
    // globe renderer (equirectangular, longitude x latitude).
    int globalMapWidth = 512;
    int globalMapHeight = 256;

    bool isValid(std::string* error = nullptr) const;
};
