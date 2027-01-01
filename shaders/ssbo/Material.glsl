#ifndef MATERIAL_GLSL
#define MATERIAL_GLSL

// Extracted from shaders/includes/SceneBindings.glsl (single-struct GLSL type).

// Packed material data uploaded once to GPU. Matches the CPU-side Material
// (src/render/gpu/ssbo/Material.hpp) — canonical shared layout, std430 vec4 stride.
struct Material {
    vec4 materialFlags;    // .x = skipEnvMap (set during cubemap capture), .y = geometric Voronoi cells, .z = ambientFactor, .w = SecondarySdfOperation
    vec4 mappingParams;    // x = mappingEnabled (0/1), y = tessLevel, z = invertHeight (0/1), w = tessHeightScale
    vec4 specularParams;   // x = specularStrength, y = shininess
    vec4 normalParams;     // x = flipNormalY (0/1), y = swapNormalXZ (0/1), z = invertWidth (0/1), w = surface mapping selector (0 Triplanar, 1 SDF, 2 Spline)
    vec4 tessLevelParams;  // x = minLevel, y = maxLevel, z = reflectionStrength, w = reserved
    vec4 roughnessAOParams; // x = roughnessFactor, y = aoFactor, z = useAO (1.0/0.0)
    vec4 layerParams;      // x = MaterialKind, y = textureIndex (-1 = own), z reserved, w = MaterialBlendMode
    vec4 mappingOrigin;    // xyz = Angular sphere center, w = radius
    // True raymarched displacement (independent of tessellation):
    // x = signed amplitude (world units), y = frequency / UV multiplier,
    // z = normalized height offset, w = strength [0..1].
    vec4 displacementParams;
    // Secondary SDF pattern: x = type (0 texture, 1 triangles, 2 hexagons,
    // 3 Perlin, 4 Voronoi, 5..9 platonic solids, 10..12 sphere/cone/cylinder,
    // 13 stellated icosahedron, 14 ridged noise), y = peak displacement,
    // z = world-unit repeat, w = segment time.
    vec4 patternParams;
    // Dragged segment: xyz = world-space velocity (m/s), w = intensity [0..1].
    vec4 segmentParams;
    // Shared primitive shape: x = radius, y = height, z = top radius,
    // w = per-cell variation [0..1]. World units for x..z.
    vec4 patternShapeParams;
    // Fixed orientation: xyz = axis, w = mode (0 = stroke velocity, 1 = fixed).
    vec4 patternOrientationParams;
    // x = capped-cylinder flag (0/1), y = blend-ramp world offset,
    // z = blend-ramp world length (0 = one repeat), w = CPU-precomputed
    // conservative Lipschitz bound of the scalar pattern displacement
    // (MaterialPatternNamed::patternDisplacementLip).
    vec4 patternOptionsParams;
    // Smooth blend: x = target pattern id (0 = none, 5..13 = solid),
    // y = blend [0..1], z = easing [0..1], w = ramp [0..1].
    vec4 patternBlendParams;
    // Target dimensions: x = radius/circumradius, y = height, z = top radius,
    // w = CPU-precomputed conservative Lipschitz bound of the raw secondary
    // SDF field (MaterialPatternNamed::secondaryCsgLip). World units for x..z.
    vec4 patternTargetShapeParams;
    // Albedo-derived video bump/carving (Video Textures widget). x = enabled
    // (0/1), y = extraction mode, z = transformation, w = power exponent.
    vec4 videoBumpParams0;
    // x = smoothstep edge 0, y = smoothstep edge 1, z = threshold,
    // w = normalized height offset.
    vec4 videoBumpParams1;
    // x = levels minimum, y = levels maximum, z = contrast multiplier,
    // w = bump strength.
    vec4 videoBumpParams2;
    // x = signed world height scale (metres), y = world-space spatial scale
    // (metres), z/w = reserved.
    vec4 videoBumpParams3;
    // Automotive PBR appearance (reserved slots 287..547; see
    // shaders/types/AutomotiveMaterialNamed.glsl). Zeroed for all other
    // materials and never read on the legacy path.
    vec4 autoBase;      // rgb linear albedo, a metallic
    vec4 autoLayers;    // x roughness, y clearcoat, z clearcoatRoughness, w dielectric F0
    vec4 autoGlass;     // x transmission, y layer opacity, z thickness m, w micro variation
    vec4 autoEmission;  // rgb linear emission, a intensity
};

#endif // MATERIAL_GLSL
