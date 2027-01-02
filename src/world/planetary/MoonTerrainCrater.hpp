#pragma once

#include <glm/glm.hpp>

// One deterministic lunar impact crater in Moon-fixed coordinates. The
// catalogue is generated from MoonTerrainParameters; evaluation is a pure
// function of the unit surface direction and never mutates this record.
struct MoonTerrainCrater {
    glm::vec3 direction{0.0f, 0.0f, 1.0f}; // unit vector from Moon centre
    float radiusMeters = 1.0f;
    float depthMeters = 0.0f;
    float rimHeightMeters = 0.0f;
    // Craters are placed without overlapping support discs so at most one
    // crater contributes to any point; this keeps the radial height field's
    // Lipschitz slope bound exact and cheap to evaluate.
    float supportRadiusMeters = 1.0f;
    float cosSupport = 1.0f;
};
