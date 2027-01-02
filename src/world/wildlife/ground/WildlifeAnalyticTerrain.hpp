#pragma once

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/world/wildlife/ground/WildlifeTerrainShape.hpp"

// Deterministic analytic HeightFunction used by the Task 05 diagnostic terrain
// scene (through the existing HeightMap/HeightMapDistanceFunction SDF) and CPU
// tests. Coordinates are world X/Z; the shape is evaluated around (originX,
// originZ). Every shape is smooth and finite; Step has a bounded smooth ramp so
// its normal is well-defined everywhere.
class WildlifeAnalyticTerrain final : public HeightFunction {
public:
    WildlifeTerrainShape shape = WildlifeTerrainShape::Flat;
    float originX = 0.0f;
    float originZ = 0.0f;
    float slope = 0.18f;
    float unevenAmplitude = 0.09f;
    float stepHeight = 0.12f;
    float stepStart = 0.15f;
    float stepWidth = 0.15f;

    float getHeightAt(float worldX, float worldZ) const override;
};
