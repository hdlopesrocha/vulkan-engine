#pragma once

#include <glm/glm.hpp>

#include "FoliageBump.hpp"
#include "FoliageShape.hpp"

namespace tree {

// Foliage volumes stamped around branches. The color is a per-cluster HSV tint
// of a green material, blended from two colors by position noise.
struct FoliageParameters {
    bool  enabled = true;
    int   materialIndex = 3; // Grass_001 (green, sampled with triplanar UVs)

    // Placement
    float density = 0.60f;        // fraction of eligible segments that get a volume
    float minDepthFraction = 0.45f; // outer fraction of the skeleton only
    int   minBranchOrder = 1;     // 0 keeps the trunk bare; 1+ skips thick limbs
    float size = 0.06f;           // base radius, normalized units
    float sizeJitter = 0.45f;     // ± fraction
    float lengthScale = 1.3f;     // along the branch
    float widthScale = 1.00f;     // across the branch
    float thickness = 0.55f;      // out of the leaf plane
    float outwardOffset = 0.04f;  // push away from the branch axis
    bool  surfaceOnly = false;    // keep volumes near the crown envelope
    float surfaceThreshold = 0.55f;
    int   maxClusters = 180;
    int   seed = 7;

    // Silhouette
    FoliageShape shape = FoliageShape::Elliptic;

    // Surface bumps
    FoliageBump bump = FoliageBump::Perlin;
    float bumpFrequency = 5.0f;
    float bumpAmplitude = 0.50f;
    float bumpRotationDeg = 0.0f; // around the branch (0 = leaf face, 90 = edge)

    // Color
    glm::vec3 primaryColor{0.16f, 0.42f, 0.07f};
    glm::vec3 secondaryColor{0.45f, 0.68f, 0.12f};
    float colorNoiseFrequency = 0.9f;
    float colorVariation = 0.60f;

    bool operator==(const FoliageParameters&) const = default;
};

} // namespace tree
