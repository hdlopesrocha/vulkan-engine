#pragma once

#include <cstdint>

#include "src/world/linear/LinearFeatureSurface.hpp"

// Result of a world-space linear-feature query at one XZ position. Keeps the
// road-surface representation separate from the terrain modification delta.
struct LinearFeatureHit {
    bool valid = false;
    bool insideRoad = false;
    bool insideShoulder = false;
    bool insideInfluence = false;
    std::uint32_t featureIndex = 0;
    std::uint64_t featureId = 0;
    float s = 0.0f;
    float lateral = 0.0f;
    float absLateral = 0.0f;
    float distance = 0.0f;
    float width = 0.0f;
    float shoulderWidth = 0.0f;
    float terrainElevation = 0.0f;
    float desiredCenterElevation = 0.0f;
    float roadCenterElevation = 0.0f;
    float roadSurfaceElevation = 0.0f;
    float cutFillMeters = 0.0f;
    float influenceWeight = 0.0f;
    float influenceRadius = 0.0f;
    float grade = 0.0f;
    LinearFeatureSurface surface = LinearFeatureSurface::Asphalt;
};
