#pragma once

#include "src/core/clothing/GarmentFabricPattern.hpp"

// Deterministic CPU reference evaluators for reusable procedural textile
// patterns and surface details. Patterns are evaluated in garment/material
// coordinates (metres or normalized garment-local coordinates); outputs feed
// base-colour/normal/roughness/AO shading and are mirrored by the GLSL
// functions in shaders/includes/clothing/GarmentFabric.glsl. No individual
// threads, fibres or stitch geometry are generated.
class GarmentTextilePatternEvaluator {
public:
    static void evaluate(GarmentFabricPattern pattern, float u, float v,
                         float scale, float orientationDeg, float contrast,
                         float& outHeight, float& outNormalX,
                         float& outNormalY, float& outRoughnessVariation,
                         float& outColorVariation, float& outAo);
    static void evaluateWear(float u, float v, float scale, float wearAmount,
                             float fadeAmount, float& outWear, float& outFade,
                             float& outStitch);
    // Distance-aware detail weight: 1 near, tapering to a stable simplified
    // level at far distances while preserving base fabric identity.
    static float detailLodWeight(float distanceMeters, float detailScale);
    static float detailNormalScale(float distanceMeters, float detailScale);
};
