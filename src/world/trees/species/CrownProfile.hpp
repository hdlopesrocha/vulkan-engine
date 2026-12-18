#pragma once

#include <glm/glm.hpp>

#include "src/world/trees/CrownShape.hpp"

namespace tree {

// Species configuration for crown envelope geometry and sampling density.
struct CrownProfile {
    CrownShape shape = CrownShape::Ellipsoid;
    float centerY = 1.30f;
    float width = 0.72f;             // XZ radius (metres in normalized space)
    float height = 0.62f;            // Y half-height
    float depth = 1.0f;              // Z/XZ flattening ratio
    float flattening = 1.0f;         // extra vertical flattening multiplier
    float asymmetryX = 0.0f;         // crown centre offset, normalized XZ radius
    float asymmetryZ = 0.0f;
    float envelopeVariation = 0.0f;  // organic envelope radius variation (0..1)
    float densityDistribution = 0.0f; // vertical bias of sampling (negative top)
    float shellThickness = 0.30f;
    int attractorCount = 1000;

    bool operator==(const CrownProfile&) const = default;
};

} // namespace tree
