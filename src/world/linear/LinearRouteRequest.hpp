#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/world/linear/LinearFeatureType.hpp"

// Scene-local request for one bounded procedural route. The request only
// selects endpoints, type, seed and route cost/constraint weights; the
// resulting control points are materialized into a LinearFeature and remain
// user-editable.
struct LinearRouteRequest {
    std::uint64_t id = 0;
    std::string name;
    LinearFeatureType type = LinearFeatureType::SecondaryRoad;
    glm::vec2 start{0.0f, 0.0f};
    glm::vec2 end{0.0f, 0.0f};
    std::uint32_t seed = 0x4C465452u;

    // Bounded A* sampling cell and search padding beyond the straight-line
    // corridor, metres.
    float gridStepMeters = 64.0f;
    float searchPaddingMeters = 1024.0f;

    // Hard constraints (route rejected if violated).
    float hardMaxSlope = 0.45f;
    float hardMaxGrade = 0.22f;
    float hardMinElevationAboveWater = 0.5f;

    // Soft costs. Higher weights make the property more expensive.
    float slopeWeight = 1.4f;
    float curvatureWeight = 0.5f;
    float ridgeWeight = 0.8f;
    float valleyBonus = 0.6f;
    float geologyWeight = 0.8f;
    float rockExposureWeight = 0.9f;
    float moistureWeight = 0.35f;
    float elevationWeight = 0.4f;
    float corridorWeight = 0.15f;
    // Phase 5 hydrology soft penalties (active when the field has hydrology):
    // avoid wetlands/flood-prone ground/channels where practical; crossing is
    // still allowed for future bridge/culvert planning.
    float wetlandWeight = 1.5f;
    float floodWeight = 1.2f;
    float waterProximityWeight = 0.8f;
    float channelCrossingWeight = 0.9f;

    // Post-path control-point simplification/smoothing.
    int smoothingPasses = 2;
    float simplifyToleranceMeters = 48.0f;

    void sanitize();
};
