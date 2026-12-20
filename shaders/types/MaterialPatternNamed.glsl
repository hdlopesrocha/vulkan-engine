#ifndef MATERIAL_PATTERN_NAMED_GLSL
#define MATERIAL_PATTERN_NAMED_GLSL

// Named view over the packed Material's secondary-SDF pattern, segment,
// primitive, blend and precomputed Lipschitz-bound fields. Decoded from
// Material.materialFlags.y/w and the pattern* / segmentParams blocks by
// materialPatternNamed().
#include "../ssbo/Material.glsl"

struct MaterialPatternNamed {
    // Secondary SDF pattern (0 = texture, 1 = triangles, 2 = hexagons,
    // 3 = Perlin, 4 = Voronoi, 5..9 = platonic solids, 10..12 =
    // sphere/cone/cylinder, 13 = stellated icosahedron, 14 = ridged noise),
    // peak displacement, world-unit repeat, segment time/velocity/intensity.
    int displacementPattern;
    // Pattern 4 in the CSG modes evaluates the live animated 3D Voronoi cell
    // field instead of the 2D wall noise.
    bool voronoiGeometric;
    // 0 = displace, 1 = union, 2 = intersection, 3 = subtraction.
    int displacementPatternOperation;
    float displacementPatternDisplacement;
    float displacementPatternRepeat;
    float displacementSegmentTime;
    vec3 displacementSegmentVelocity;
    float displacementSegmentIntensity;
    // Shared geometric-primitive parameters (sphere/cone/cylinder).
    float displacementPatternRadius;
    float displacementPatternHeight;
    float displacementPatternTopRadius;
    float displacementPatternVariation;
    vec3 displacementPatternAxis;
    int displacementPatternAxisMode;
    bool displacementPatternCaps;
    // Smooth solid-to-solid blend (source = displacementPattern).
    int displacementPatternTarget;
    float displacementPatternBlend;
    float displacementPatternBlendEasing;
    float displacementPatternBlendRamp;
    float displacementPatternBlendRampOffset;
    float displacementPatternBlendRampLength;
    float displacementPatternTargetRadius;
    float displacementPatternTargetHeight;
    float displacementPatternTargetTopRadius;
    // Precomputed conservative Lipschitz bounds (MaterialManager::toGPU):
    // secondaryCsgLip = bound of the raw secondary SDF (rmSecondarySdf);
    // patternDisplacementLip = bound of the scalar pattern displacement
    // (rmPatternDisplacement) including strength/intensity.
    float secondaryCsgLip;
    float patternDisplacementLip;
};

MaterialPatternNamed materialPatternNamed(Material m) {
    MaterialPatternNamed n;
    n.displacementPattern = int(m.patternParams.x + 0.5);
    n.voronoiGeometric = m.materialFlags.y > 0.5;
    n.displacementPatternOperation = int(m.materialFlags.w + 0.5);
    n.displacementPatternDisplacement = m.patternParams.y;
    n.displacementPatternRepeat = m.patternParams.z;
    n.displacementSegmentTime = m.patternParams.w;
    n.displacementSegmentVelocity = m.segmentParams.xyz;
    n.displacementSegmentIntensity = m.segmentParams.w;
    n.displacementPatternRadius = m.patternShapeParams.x;
    n.displacementPatternHeight = m.patternShapeParams.y;
    n.displacementPatternTopRadius = m.patternShapeParams.z;
    n.displacementPatternVariation = m.patternShapeParams.w;
    n.displacementPatternAxis = m.patternOrientationParams.xyz;
    n.displacementPatternAxisMode = int(m.patternOrientationParams.w + 0.5);
    n.displacementPatternCaps = m.patternOptionsParams.x > 0.5;
    n.displacementPatternTarget = int(m.patternBlendParams.x + 0.5);
    n.displacementPatternBlend = m.patternBlendParams.y;
    n.displacementPatternBlendEasing = m.patternBlendParams.z;
    n.displacementPatternBlendRamp = m.patternBlendParams.w;
    n.displacementPatternBlendRampOffset = m.patternOptionsParams.y;
    n.displacementPatternBlendRampLength = m.patternOptionsParams.z;
    n.displacementPatternTargetRadius = m.patternTargetShapeParams.x;
    n.displacementPatternTargetHeight = m.patternTargetShapeParams.y;
    n.displacementPatternTargetTopRadius = m.patternTargetShapeParams.z;
    // Reserved patternOptionsParams.w / patternTargetShapeParams.w carry the
    // CPU-precomputed conservative secondary SDF / displacement bounds.
    n.patternDisplacementLip = max(m.patternOptionsParams.w, 1.0e-4);
    n.secondaryCsgLip = max(m.patternTargetShapeParams.w, 1.0e-4);
    return n;
}

#endif // MATERIAL_PATTERN_NAMED_GLSL
