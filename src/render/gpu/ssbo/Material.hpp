#pragma once
#include <cstddef>
#include <glm/glm.hpp>

// Packed material data (canonical shared layout; mirrors the GLSL Material in
// shaders/ssbo/Material.glsl — same name, field order and offsets). Uploaded
// verbatim as the materials palette; shaders read it through the split
// MaterialMappingNamed/MaterialSurfaceNamed/MaterialDisplacementNamed/MaterialPatternNamed/MaterialVideoBumpNamed views.
struct Material {
    glm::vec4 materialFlags;   // .x = skipEnvMap, .y = geometric Voronoi cells, .z = ambientFactor, .w = SecondarySdfOperation
    glm::vec4 mappingParams;   // x = mappingEnabled (0/1), y = tessLevel, z = invertHeight (0/1), w = tessHeightScale
    glm::vec4 specularParams;  // x = specularStrength, y = shininess
    glm::vec4 normalParams;   // x = flipNormalY (0/1), y = swapNormalXZ (0/1), z = invertWidth (0/1), w = surface mapping selector (0 Triplanar, 1 SDF, 2 Spline)
    glm::vec4 tessLevelParams; // x = minLevel, y = maxLevel, z = reflectionStrength, w = reserved
    glm::vec4 roughnessAOParams; // x = roughnessFactor, y = aoFactor, z = useAO (1.0/0.0)
    // Material kind / texture selection / blend mode.
    // x = MaterialKind, y = textureIndex (-1 = own layer), z reserved,
    // w = MaterialBlendMode.
    glm::vec4 layerParams;
    // Angular coordinate origin: xyz = sphere center, w = radius.
    glm::vec4 mappingOrigin;
    // True raymarched displacement controls (independent of tessellation).
    // x = signed amplitude in world units (0 disables the new path),
    // y = frequency / UV-scale multiplier (>0), z = signed height offset
    // (normalized, 0.5 = neutral), w = strength [0..1] (0 disables).
    // Legacy tessellation displacement stays controlled by mappingParams
    // (mappingEnabled + tessHeightScale) and the global tessellation toggle.
    glm::vec4 displacementParams;
    // Secondary SDF pattern: x = type (0 texture, 1 triangles, 2 hexagons,
    // 3 Perlin, 4 Voronoi, 5..9 platonic solids, 10..12 sphere/cone/cylinder,
    // 13 stellated icosahedron, 14 ridged noise), y = peak displacement,
    // z = world-unit pattern repeat, w = segment time.
    glm::vec4 patternParams;
    // Dragged segment: xyz = world-space velocity (m/s), w = intensity [0..1].
    glm::vec4 segmentParams;
    // Shared primitive shape: x = radius, y = height, z = top radius,
    // w = per-cell variation [0..1]. World units for x..z.
    glm::vec4 patternShapeParams;
    // Fixed orientation: xyz = axis, w = mode (0 = stroke velocity, 1 = fixed).
    glm::vec4 patternOrientationParams;
    // x = capped-cylinder flag (0/1), y = blend-ramp world offset,
    // z = blend-ramp world length (0 = one repeat), w = CPU-precomputed
    // conservative Lipschitz bound of the scalar pattern displacement
    // (MaterialPatternNamed::patternDisplacementLip).
    glm::vec4 patternOptionsParams;
    // Smooth blend: x = target pattern id (0 = none, 5..13 = solid),
    // y = blend [0..1], z = easing [0..1], w = ramp [0..1].
    glm::vec4 patternBlendParams;
    // Target dimensions: x = radius/circumradius, y = height, z = top radius,
    // w = CPU-precomputed conservative Lipschitz bound of the raw secondary
    // SDF field (MaterialPatternNamed::secondaryCsgLip). World units for x..z.
    glm::vec4 patternTargetShapeParams;
    // Albedo-derived video bump/carving (Video Textures widget). x = enabled
    // (0/1), y = VideoBumpExtractionMode, z = VideoBumpTransform,
    // w = power exponent.
    glm::vec4 videoBumpParams0;
    // x = smoothstep edge 0, y = smoothstep edge 1, z = threshold,
    // w = normalized height offset.
    glm::vec4 videoBumpParams1;
    // x = levels minimum, y = levels maximum, z = contrast multiplier,
    // w = bump strength.
    glm::vec4 videoBumpParams2;
    // x = signed world height scale (metres), y = world-space spatial scale
    // (metres), z/w = reserved.
    glm::vec4 videoBumpParams3;
    // Automotive PBR appearance (reserved slots 287..547, mirror of the
    // GLSL AutomotiveMaterialNamed view). Zeroed for non-vehicle materials.
    glm::vec4 autoBase;      // rgb linear albedo, a metallic
    glm::vec4 autoLayers;    // x roughness, y clearcoat, z clearcoatRoughness, w dielectric F0
    glm::vec4 autoGlass;     // x transmission, y layer opacity, z thickness m, w micro variation
    glm::vec4 autoEmission;  // rgb linear emission, a intensity
};
static_assert(sizeof(Material) == 384, "Material must be 384 bytes");
static_assert(offsetof(Material, materialFlags) == 0, "materialFlags offset");
static_assert(offsetof(Material, mappingParams) == 16, "mappingParams offset");
static_assert(offsetof(Material, specularParams) == 32, "specularParams offset");
static_assert(offsetof(Material, normalParams) == 48, "normalParams offset");
static_assert(offsetof(Material, tessLevelParams) == 64, "tessLevelParams offset");
static_assert(offsetof(Material, roughnessAOParams) == 80, "roughnessAOParams offset");
static_assert(offsetof(Material, layerParams) == 96, "layerParams offset");
static_assert(offsetof(Material, mappingOrigin) == 112, "mappingOrigin offset");
static_assert(offsetof(Material, displacementParams) == 128, "displacementParams offset");
static_assert(offsetof(Material, patternParams) == 144, "patternParams offset");
static_assert(offsetof(Material, segmentParams) == 160, "segmentParams offset");
static_assert(offsetof(Material, patternShapeParams) == 176, "patternShapeParams offset");
static_assert(offsetof(Material, patternOrientationParams) == 192, "patternOrientationParams offset");
static_assert(offsetof(Material, patternOptionsParams) == 208, "patternOptionsParams offset");
static_assert(offsetof(Material, patternBlendParams) == 224, "patternBlendParams offset");
static_assert(offsetof(Material, patternTargetShapeParams) == 240, "patternTargetShapeParams offset");
static_assert(offsetof(Material, videoBumpParams0) == 256, "videoBumpParams0 offset");
static_assert(offsetof(Material, videoBumpParams1) == 272, "videoBumpParams1 offset");
static_assert(offsetof(Material, videoBumpParams2) == 288, "videoBumpParams2 offset");
static_assert(offsetof(Material, videoBumpParams3) == 304, "videoBumpParams3 offset");
static_assert(offsetof(Material, autoBase) == 320, "autoBase offset");
static_assert(offsetof(Material, autoLayers) == 336, "autoLayers offset");
static_assert(offsetof(Material, autoGlass) == 352, "autoGlass offset");
static_assert(offsetof(Material, autoEmission) == 368, "autoEmission offset");
