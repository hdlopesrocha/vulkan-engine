#ifndef OCTREE_DISPLACEMENT_FIELD_GLSL
#define OCTREE_DISPLACEMENT_FIELD_GLSL

// Shared true-displacement field definition for the octree raymarcher.
//
// Both the camera march (OctreeRaymarch.frag) and its LOD-locked shadow ray
// include this file, so the surface they intersect is defined by exactly the
// same expression:
//
//     F(p) = d_original(p) - h(p)
//
// `h(p)` is a signed world-space offset: positive moves the isosurface along
// the base outward normal (the raster tessellation convention), negative
// recesses it. The displaced surface is the zero level set of F. The base
// field is the octree's trilinear reconstruction of the stored corner SDFs;
// the displacement is sampled in world space from the material height map,
// using the same per-vertex mapping mode / UV scale the material shading uses.
//
// Includers must provide:
//   * SceneBindings.glsl (materials[], material*Named(), brushLayer(), ubo)
//   * Textures.glsl      (heightArray)
//   * Common.glsl        (legacy sampleHeight* helpers)
//   * TextureMapping.glsl
//
// GLSL note: this header is deliberately free of control-flow-dependent
// implicit-LOD texture() calls; every fetch uses textureLod() so it is valid in
// the divergent raymarch loop and in the shadow caster's non-uniform branch.

#include "../TextureMapping.glsl"
#include "../surfaceeffects/SurfaceEffectCommon.glsl"
#include "../noise/Perlin2D.glsl"
#include "../noise/Perlin.glsl"
#include "../sdf/SdfNoise.glsl"
#include "../../types/MaterialMappingNamed.glsl"
#include "../../types/MaterialDisplacementNamed.glsl"
#include "../../types/MaterialPatternNamed.glsl"
#ifndef OCTREE_NO_PROCEDURAL_SDF
// Flat octree variant: the live 3D procedural evaluator and its profile table
// are excluded completely (no cold function graph or branches in the hot
// shader). The procedural variant keeps the shared evaluator.
#include "../procedural/ProceduralMaterialScene.glsl"
#endif

// Secondary-SDF combination modes (mirror src/core/types/SecondarySdfOperation.hpp).
const int RM_SECONDARY_DISPLACE = 0;
const int RM_SECONDARY_UNION = 1;
const int RM_SECONDARY_INTERSECTION = 2;
const int RM_SECONDARY_SUBTRACT = 3;

// Secondary-SDF pattern ids (mirror src/core/types/SecondarySdfPattern.hpp).
const int RM_PATTERN_TEXTURE = 0;
const int RM_PATTERN_TRIANGLES = 1;
const int RM_PATTERN_HEXAGONS = 2;
const int RM_PATTERN_PERLIN = 3;
const int RM_PATTERN_VORONOI = 4;
const int RM_PATTERN_TETRAHEDRON = 5;
const int RM_PATTERN_CUBE = 6;
const int RM_PATTERN_OCTAHEDRON = 7;
const int RM_PATTERN_DODECAHEDRON = 8;
const int RM_PATTERN_ICOSAHEDRON = 9;
const int RM_PATTERN_SPHERE = 10;
const int RM_PATTERN_CONE = 11;
const int RM_PATTERN_CYLINDER = 12;
const int RM_PATTERN_STAR_ICOSAHEDRON = 13;
const int RM_PATTERN_RIDGED_NOISE = 14;
const int RM_PATTERN_COUNT = 15;

// Solid shapes that can participate in the smooth blend. Masks are excluded:
// they are 2D/relief fields without a well-defined signed interior.
bool rmIsSolidPattern(int type) {
    return type >= RM_PATTERN_TETRAHEDRON &&
           type <= RM_PATTERN_STAR_ICOSAHEDRON;
}
bool rmIsPrimitivePattern(int type) {
    return type >= RM_PATTERN_SPHERE && type <= RM_PATTERN_CYLINDER;
}

// Resolved displacement configuration for one material.
struct RmDisplacement {
    bool enabled;       // a non-zero offset can be produced
    bool legacy;        // old tessellation-equivalent path
    bool procedural;    // live 3D SDF procedural material (binding 45)
    int material;      // owning material index (invert flags / own layer)
    int textureIndex;  // brush index for the height layer, -1 = own
    float amplitude;   // signed world units at normalized extremes
    float frequency;   // UV multiplier on top of the per-node scale
    float offset;      // normalized height bias
    float strength;    // [0..1]
    float bounds;      // |offset| clamp, 0 = |amplitude| * strength
    float maxAbs;      // conservative |h| bound for this material
    // CPU-precomputed conservative world-space Lipschitz bounds
    // (MaterialManager::toGPU; packed in patternOptionsParams.w /
    // patternTargetShapeParams.w) so the hot ray-march shaders do not carry
    // the secondary-pattern bound branches.
    float secondaryCsgLip;      // raw rmSecondarySdf field bound
    float patternDisplacementLip; // rmPatternDisplacement offset bound
    int pattern;       // 0 = texture, 1 = triangular scales, 2 = hexagons
    bool voronoiCells; // pattern 4 CSG: live animated 3D cells
    int operation;     // 0 = displace, 1 = union, 2 = intersection, 3 = subtract
    float patternDisplacement;
    float patternRepeat;
    float patternTime;
    vec3 patternVelocity;
    float patternIntensity;
    // Shared geometric-primitive parameters.
    float patternRadius;
    float patternHeight;
    float patternTopRadius;
    float patternVariation;
    vec3 patternAxis;
    int patternAxisMode; // 0 = stroke velocity, 1 = fixed axis
    bool patternCaps;
    // Smooth solid-to-solid blend (source = pattern).
    int patternTarget;
    float patternBlend;
    float patternBlendEasing;
    float patternBlendRamp;
    float patternBlendRampOffset;
    float patternBlendRampLength;
    float patternTargetRadius;
    float patternTargetHeight;
    float patternTargetTopRadius;
};

// Resolve the material settings. The legacy branch reproduces the previous
// tessellation bump exactly (mappingEnabled + global tessellation, half-scale
// bound, offset 0); the new branch is independent of tessellation.
RmDisplacement rmDisplacementParams(int material) {
    RmDisplacement d;
    d.enabled = false;
    d.legacy = false;
    d.procedural = false;
    d.material = material;
    d.textureIndex = -1;
    d.amplitude = 0.0;
    d.frequency = 1.0;
    d.offset = 0.0;
    d.strength = 0.0;
    d.bounds = 0.0;
    d.maxAbs = 0.0;
    d.secondaryCsgLip = 1.0;
    d.patternDisplacementLip = 1.0e-4;
    d.pattern = 0;
    d.voronoiCells = false;
    d.operation = RM_SECONDARY_DISPLACE;
    d.patternDisplacement = 0.0;
    d.patternRepeat = 1.0;
    d.patternTime = 0.0;
    d.patternVelocity = vec3(0.0, 1.0, 0.0);
    d.patternIntensity = 1.0;
    d.patternRadius = 8.0;
    d.patternHeight = 16.0;
    d.patternTopRadius = 0.0;
    d.patternVariation = 0.0;
    d.patternAxis = vec3(0.0, 1.0, 0.0);
    d.patternAxisMode = 0;
    d.patternCaps = true;
    d.patternTarget = 0;
    d.patternBlend = 0.0;
    d.patternBlendEasing = 1.0;
    d.patternBlendRamp = 0.0;
    d.patternBlendRampOffset = 0.0;
    d.patternBlendRampLength = 0.0;
    d.patternTargetRadius = 8.0;
    d.patternTargetHeight = 16.0;
    d.patternTargetTopRadius = 0.0;
    if (!brushIsValid(material)) return d;

    // Procedural brushes evaluate their true 3D SDF composition directly from
    // the scene-wide profile table (set 0 binding 45). This is not a texture
    // height sample: the volumetric field is evaluated at the world-space
    // tile coordinate during every march step and at the hit normal stencil.
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (proc3IsLabBrush(material)) {
        if (proc3BrushEnabled(material)) {
            if (ubo.displacementEnabled != 0u) {
                float reliefM = proc3BrushReliefMeters(material);
                if (reliefM > 1.0e-6) {
                    // Effective bound includes asymmetric gains, strength and
                    // multi-scale detail; reliefM remains the raw amplitude.
                    float effM = max(reliefM, proc3BrushDisplacementMaxAbs(
                        material, vec2(1.0), 1.0));
                    d.enabled = true;
                    d.procedural = true;
                    d.material = material;
                    d.amplitude = reliefM;
                    d.frequency = 1.0;
                    d.offset = 0.0;
                    d.strength = 1.0;
                    d.bounds = effM;
                    d.maxAbs = effM;
                    d.textureIndex = -1;
                    d.pattern = 0;
                    d.operation = RM_SECONDARY_DISPLACE;
                }
            }
        }
        return d;
    }
    if (brushIsProcedural(material)) {
        // Read the two fields this branch needs directly from the profile
        // table; returning the 288-byte ProceduralTextureParamsGpu by value
        // copied ~18 vectors into every inlined call site of rmDisplacementParams.
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        int base = clamp(brushBaseIndex(material), 0, last);
        if (proceduralMaterialParams[base].componentB.w > 0.5) {
            if (ubo.displacementEnabled != 0u) {
                float reliefM = proc3TableReliefMeters(base);
                if (reliefM > 1.0e-6) {
                    float effM = max(reliefM, proc3BrushDisplacementMaxAbs(
                        material, vec2(1.0), 1.0));
                    d.enabled = true;
                    d.procedural = true;
                    d.material = material;
                    d.amplitude = reliefM;
                    d.frequency = 1.0;
                    d.offset = 0.0;
                    d.strength = 1.0;
                    d.bounds = effM;
                    d.maxAbs = effM;
                    d.textureIndex = -1;
                    d.pattern = 0;
                    d.operation = RM_SECONDARY_DISPLACE;
                }
            }
            return d;
        }
    }
#endif

    Material mRaw = materials[brushBaseIndex(material)];
    MaterialMappingNamed map = materialMappingNamed(mRaw);
    MaterialDisplacementNamed disp = materialDisplacementNamed(mRaw);
    MaterialPatternNamed pat = materialPatternNamed(mRaw);
    d.secondaryCsgLip = max(pat.secondaryCsgLip, 1.0);
    d.patternDisplacementLip = max(pat.patternDisplacementLip, 1.0e-4);

    // The new material path takes precedence when configured; otherwise keep
    // the legacy tessellation bump bit-compatible. A secondary SDF pattern is
    // an independent source (it does not need a height texture amplitude).
    const bool textureConfigured = disp.displacementStrength > 0.0 &&
                                   disp.displacementAmplitude != 0.0;
    // Primitive CSG is sized by radius/height, so it can be configured even
    // when the displacement scale (used only by the Displace mode) is zero.
    const bool primitiveConfigured =
        rmIsPrimitivePattern(pat.displacementPattern) &&
        (pat.displacementPatternRadius > 0.0 || pat.displacementPatternHeight > 0.0);
    const bool targetPrimitiveConfigured =
        rmIsPrimitivePattern(pat.displacementPatternTarget) &&
        (pat.displacementPatternTargetRadius > 0.0 ||
         pat.displacementPatternTargetHeight > 0.0);
    const bool patternConfigured = disp.displacementStrength > 0.0 &&
                                   pat.displacementPattern > 0 &&
                                   (pat.displacementPatternDisplacement != 0.0 ||
                                    primitiveConfigured ||
                                    targetPrimitiveConfigured);
    const bool newConfigured = ubo.displacementEnabled != 0u &&
                               (textureConfigured || patternConfigured);
    if (!newConfigured) {
        // Legacy texture displacement is part of the shared displacement
        // master: turning displacement off must suppress it even when the
        // legacy tessellation toggle remains set.
        if (map.mappingEnabled && ubo.displacementEnabled != 0u &&
            ubo.tessellationEnabled != 0u) {
            d.enabled = true;
            d.legacy = true;
            d.amplitude = map.tessHeightScale;
            d.frequency = 1.0;
            d.offset = 0.0;
            d.strength = 1.0;
            d.bounds = abs(map.tessHeightScale);
            d.textureIndex = -1;
            // h is clamped to [0,1] by the sampler, so |h - 0.5| <= 0.5.
            d.maxAbs = 0.5 * abs(map.tessHeightScale);
        }
        return d;
    }

    d.strength = clamp(disp.displacementStrength, 0.0, 1.0);
    d.pattern = clamp(pat.displacementPattern, 0, RM_PATTERN_COUNT - 1);
    d.operation = clamp(pat.displacementPatternOperation, 0, 3);
    // Pattern 4 in the CSG modes is the animated 3D cell solid; the Displace
    // mode keeps the 2D cellular mask used by the audio-driven capsules.
    d.voronoiCells = pat.voronoiGeometric && d.pattern == 4 &&
                     d.operation != RM_SECONDARY_DISPLACE;
    d.patternDisplacement = pat.displacementPatternDisplacement;
    d.patternRepeat = max(pat.displacementPatternRepeat, 1.0e-4);
    d.patternTime = pat.displacementSegmentTime;
    d.patternVelocity = pat.displacementSegmentVelocity;
    d.patternIntensity = clamp(pat.displacementSegmentIntensity, 0.0, 1.0);
    d.patternRadius = max(pat.displacementPatternRadius, 0.0);
    d.patternHeight = max(pat.displacementPatternHeight, 0.0);
    d.patternTopRadius = max(pat.displacementPatternTopRadius, 0.0);
    d.patternVariation = clamp(pat.displacementPatternVariation, 0.0, 1.0);
    d.patternAxis = pat.displacementPatternAxis;
    d.patternAxisMode = pat.displacementPatternAxisMode;
    d.patternCaps = pat.displacementPatternCaps;
    d.patternTarget = clamp(pat.displacementPatternTarget, 0, RM_PATTERN_COUNT - 1);
    if (!rmIsSolidPattern(d.patternTarget)) d.patternTarget = 0;
    d.patternBlend = clamp(pat.displacementPatternBlend, 0.0, 1.0);
    d.patternBlendEasing = clamp(pat.displacementPatternBlendEasing, 0.0, 1.0);
    d.patternBlendRamp = clamp(pat.displacementPatternBlendRamp, 0.0, 1.0);
    d.patternBlendRampOffset = pat.displacementPatternBlendRampOffset;
    d.patternBlendRampLength = max(pat.displacementPatternBlendRampLength, 0.0);
    d.patternTargetRadius = max(pat.displacementPatternTargetRadius, 0.0);
    d.patternTargetHeight = max(pat.displacementPatternTargetHeight, 0.0);
    d.patternTargetTopRadius = max(pat.displacementPatternTargetTopRadius, 0.0);
    if (d.pattern > 0) {
        // Primitive CSG is sized by radius/height, not the displacement scale;
        // keep the pattern active even when the latter is zero.
        const bool primitive = rmIsPrimitivePattern(d.pattern);
        const bool hasPrimitiveExtent = primitive &&
            (d.patternRadius > 0.0 || d.patternHeight > 0.0);
        const bool hasTargetPrimitiveExtent =
            rmIsPrimitivePattern(d.patternTarget) &&
            (d.patternTargetRadius > 0.0 || d.patternTargetHeight > 0.0);
        d.enabled = (abs(d.patternDisplacement) * d.strength * d.patternIntensity > 0.0 ||
                     ((hasPrimitiveExtent || hasTargetPrimitiveExtent) &&
                      d.strength * d.patternIntensity > 0.0));
        d.amplitude = d.patternDisplacement;
        d.frequency = 1.0;
        d.offset = 0.0;
        d.bounds = abs(d.patternDisplacement) * d.strength * d.patternIntensity;
        d.textureIndex = -1;
        // CSG secondary shapes can extend beyond the surface offset. The root
        // AABB / bias use this bound; keep it conservative for both modes.
        if (d.operation == RM_SECONDARY_DISPLACE) {
            d.maxAbs = d.bounds;
        } else {
            // Solid patterns live inside one repeat cell, including an
            // optional target shape. Primitive dimensions are world units;
            // Platonic/stellated target radii are clamped to the cell.
            float extent = d.patternRepeat * 0.5;
            if (primitive) {
                extent = max(extent,
                             max(d.patternRadius, d.patternHeight * 0.5));
            }
            if (rmIsPrimitivePattern(d.patternTarget)) {
                extent = max(extent,
                             max(d.patternTargetRadius,
                                 d.patternTargetHeight * 0.5));
            } else if (rmIsSolidPattern(d.patternTarget)) {
                extent = max(extent,
                             min(d.patternTargetRadius,
                                 d.patternRepeat * 0.49));
            }
            d.maxAbs = max(d.bounds * 2.0, extent);
        }
        return d;
    }

    d.enabled = true;
    d.amplitude = disp.displacementAmplitude;
    d.frequency = max(disp.displacementFrequency, 1e-4);
    d.offset = disp.displacementOffset;
    d.bounds = max(disp.displacementBounds, 0.0);
    d.textureIndex = disp.displacementTexture;
    // Normalized height range after the offset. |h - 0.5 + offset| <= nmax.
    float nmax = max(abs(-0.5 + d.offset), abs(0.5 + d.offset));
    float configured = d.bounds > 0.0 ? d.bounds : abs(d.amplitude) * d.strength;
    d.maxAbs = min(configured, abs(d.amplitude) * d.strength * nmax);
    return d;
}

// Table-only mirror of rmDisplacementParams()'s pattern-enable predicate.
// The small boolean gates below read the packed material records directly
// instead of materializing the full RmDisplacement struct at every inlined
// call site (the struct assignment dominated shading SPIR-V size).
bool rmPatternDisplacementEnabled(MaterialPatternNamed pat,
                                  MaterialDisplacementNamed disp) {
    const int pattern = clamp(pat.displacementPattern, 0, RM_PATTERN_COUNT - 1);
    if (pattern <= 0) return false;
    const float strength = clamp(disp.displacementStrength, 0.0, 1.0);
    const float intensity = clamp(pat.displacementSegmentIntensity, 0.0, 1.0);
    const float pdisp = pat.displacementPatternDisplacement;
    const float radius = max(pat.displacementPatternRadius, 0.0);
    const float height = max(pat.displacementPatternHeight, 0.0);
    int target = clamp(pat.displacementPatternTarget, 0, RM_PATTERN_COUNT - 1);
    if (!rmIsSolidPattern(target)) target = 0;
    const float targetRadius = max(pat.displacementPatternTargetRadius, 0.0);
    const float targetHeight = max(pat.displacementPatternTargetHeight, 0.0);
    const bool hasPrimitiveExtent = rmIsPrimitivePattern(pattern) &&
        (radius > 0.0 || height > 0.0);
    const bool hasTargetPrimitiveExtent = rmIsPrimitivePattern(target) &&
        (targetRadius > 0.0 || targetHeight > 0.0);
    return abs(pdisp) * strength * intensity > 0.0 ||
           ((hasPrimitiveExtent || hasTargetPrimitiveExtent) &&
            strength * intensity > 0.0);
}

bool rmNewDisplacementConfigured(MaterialMappingNamed map,
                                 MaterialDisplacementNamed disp,
                                 MaterialPatternNamed pat) {
    const bool textureConfigured = disp.displacementStrength > 0.0 &&
                                   disp.displacementAmplitude != 0.0;
    const bool primitiveConfigured =
        rmIsPrimitivePattern(pat.displacementPattern) &&
        (pat.displacementPatternRadius > 0.0 ||
         pat.displacementPatternHeight > 0.0);
    const bool targetPrimitiveConfigured =
        rmIsPrimitivePattern(pat.displacementPatternTarget) &&
        (pat.displacementPatternTargetRadius > 0.0 ||
         pat.displacementPatternTargetHeight > 0.0);
    const bool patternConfigured =
        disp.displacementStrength > 0.0 &&
        pat.displacementPattern > 0 &&
        (pat.displacementPatternDisplacement != 0.0 ||
         primitiveConfigured || targetPrimitiveConfigured);
    return ubo.displacementEnabled != 0u &&
           (textureConfigured || patternConfigured);
}

bool rmDisplacementActive(int material) {
    const bool geoActive = seMaterialGeometryActive(material);
    if (!brushIsValid(material)) return geoActive;
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (proc3IsLabBrush(material)) {
        return geoActive ||
               (ubo.displacementEnabled != 0u &&
                proc3BrushEnabled(material) &&
                proc3BrushReliefMeters(material) > 1.0e-6);
    }
    if (brushIsProcedural(material)) {
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        int base = clamp(brushBaseIndex(material), 0, last);
        if (proceduralMaterialParams[base].componentB.w > 0.5) {
            return geoActive ||
                   (ubo.displacementEnabled != 0u &&
                    proc3TableReliefMeters(base) > 1.0e-6);
        }
    }
#endif
    const Material mRaw = materials[brushBaseIndex(material)];
    const MaterialMappingNamed map = materialMappingNamed(mRaw);
    const MaterialDisplacementNamed disp = materialDisplacementNamed(mRaw);
    const MaterialPatternNamed pat = materialPatternNamed(mRaw);
    if (!rmNewDisplacementConfigured(map, disp, pat)) {
        return geoActive ||
               (map.mappingEnabled && ubo.displacementEnabled != 0u &&
                ubo.tessellationEnabled != 0u);
    }
    if (clamp(pat.displacementPattern, 0, RM_PATTERN_COUNT - 1) > 0)
        return geoActive || rmPatternDisplacementEnabled(pat, disp);
    return true;
}

// Conservative world-space displacement bound for one node's material, used
// by the displaced Empty/Solid child skip. Lab and ordinary procedural brushes
// read their relief directly from the packed table: this keeps the skip tight
// for a sub-metre procedural relief field even when unrelated scene materials
// carry a large pattern bound, and it also avoids decoding a full
// RmDisplacement/Material*Named record on every child-skip check (a long miss
// ray can visit hundreds of coarse cells). Non-procedural materials keep the
// scene-wide ubo.displacementMaxBound bound.
float rmDisplacementBoundForMaterial(int material) {
    if (!brushIsValid(material)) return 0.0;
    const float geoBound = seMaterialGeometryBound(material);
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (proc3IsLabBrush(material)) {
        if (ubo.displacementEnabled == 0u || !proc3BrushEnabled(material))
            return geoBound;
        const float relief = proc3BrushDisplacementMaxAbs(material, vec2(1.0), 1.0);
        return (relief > 1.0e-6 ? relief : 0.0) + geoBound;
    }
    if (brushIsProcedural(material)) {
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        int base = clamp(brushBaseIndex(material), 0, last);
        if (proceduralMaterialParams[base].componentB.w > 0.5) {
            // The procedural branch in rmDisplacementParams returns before
            // the legacy/pattern fallback; disabled or zero-relief procedural
            // materials therefore have no displacement on either path.
            if (ubo.displacementEnabled == 0u) return geoBound;
            const float relief = proc3BrushDisplacementMaxAbs(material, vec2(1.0), 1.0);
            return (relief > 1.0e-6 ? relief : 0.0) + geoBound;
        }
        // componentB.w <= 0.5 falls through to material mapping/legacy/pattern
        // displacement in rmDisplacementParams; use the scene-wide bound.
    }
#endif
    return max(max(ubo.displacementMaxBound, 0.0), geoBound);
}

// True when the secondary pattern is used as a CSG field rather than a
// surface-offset displacement. Both paths share the same enable/settings.
bool rmSecondaryCsgActive(int material) {
    if (!brushIsValid(material)) return false;
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (proc3IsLabBrush(material)) return false;
    if (brushIsProcedural(material)) {
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        int base = clamp(brushBaseIndex(material), 0, last);
        if (proceduralMaterialParams[base].componentB.w > 0.5) return false;
    }
#else
    if (brushIsProcedural(material)) return false;
#endif
    const Material mRaw = materials[brushBaseIndex(material)];
    const MaterialMappingNamed map = materialMappingNamed(mRaw);
    const MaterialDisplacementNamed disp = materialDisplacementNamed(mRaw);
    const MaterialPatternNamed pat = materialPatternNamed(mRaw);
    if (!rmNewDisplacementConfigured(map, disp, pat)) return false;
    const int pattern = clamp(pat.displacementPattern, 0, RM_PATTERN_COUNT - 1);
    if (pattern <= 0) return false;
    const int operation = clamp(pat.displacementPatternOperation, 0, 3);
    return rmPatternDisplacementEnabled(pat, disp) &&
           operation != RM_SECONDARY_DISPLACE;
}

// True when a procedural brush is evaluated as a true 3D SDF CSG volume
// (protruding/carved components) rather than a scalar surface offset.
bool rmProceduralCsgActive(int material) {
#ifdef OCTREE_NO_PROCEDURAL_SDF
    return false;
#else
    if (!brushIsValid(material) || proc3IsLabBrush(material)) return false;
    if (!brushIsProcedural(material)) return false;
    int last = max(int(proceduralMaterialParams.length()) - 1, 0);
    int base = clamp(brushBaseIndex(material), 0, last);
    if (proceduralMaterialParams[base].componentB.w <= 0.5) return false;
    return ubo.displacementEnabled != 0u &&
           proc3TableReliefMeters(base) > 1.0e-6 &&
           !proc3BrushIsSurfaceShift(material);
#endif
}

// True when the CSG surface is confined to the primary isosurface, i.e. the
// combined field is max(base, secondary) (intersection) or
// max(base, -secondary) (subtraction). Outside the primary (base > 0) both
// stay positive, so the march can take a full primary-distance step instead
// of crawling through empty space at the pattern's feature scale. Union (min)
// is not confined: its secondary shape may extend past the primary.
bool rmCsgConfinedToBase(int material) {
    if (!brushIsValid(material)) return false;
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (proc3IsLabBrush(material)) return false;
    if (brushIsProcedural(material)) {
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        int base = clamp(brushBaseIndex(material), 0, last);
        if (proceduralMaterialParams[base].componentB.w > 0.5) return false;
    }
#else
    if (brushIsProcedural(material)) return false;
#endif
    const Material mRaw = materials[brushBaseIndex(material)];
    const MaterialMappingNamed map = materialMappingNamed(mRaw);
    const MaterialDisplacementNamed disp = materialDisplacementNamed(mRaw);
    const MaterialPatternNamed pat = materialPatternNamed(mRaw);
    if (!rmNewDisplacementConfigured(map, disp, pat)) return false;
    const int pattern = clamp(pat.displacementPattern, 0, RM_PATTERN_COUNT - 1);
    if (pattern <= 0) return false;
    const int operation = clamp(pat.displacementPatternOperation, 0, 3);
    return rmPatternDisplacementEnabled(pat, disp) &&
           operation != RM_SECONDARY_DISPLACE &&
           operation != RM_SECONDARY_UNION;
}

float rmDisplacementBound(int material) {
    return rmDisplacementParams(material).maxAbs;
}

// Height fetch with explicit LOD. The owner material supplies the invert
// flags; `layer` is the resolved texture-array layer.
float rmHeightSampleLod(vec2 uv, int layer, bool invertHeight, bool invertWidth,
                        float lod) {
    vec2 tc = uv;
    if (invertHeight) tc.y = 1.0 - tc.y;
    if (invertWidth) tc.x = 1.0 - tc.x;
    return clamp(textureLod(heightArray, vec3(tc, float(layer)), lod).r, 0.0, 1.0);
}

// Height-texture mip level appropriate for an octree cell of edge `nodeSize`.
// Only height detail resolved by the cell's scale is sampled: one mip texel is
// about one cell wide, so sub-cell height texture noise does not turn the
// conservative distance bound into thousands of sub-cell steps on large
// terrains. The same integer LOD scales the bound in
// rmDisplacementHeightLipschitz(), where the sampled mip's per-UV derivative is
// bounded by N / 2^lod.
float rmDisplacementHeightLod(vec2 uvScale, float frequency, float nodeSize) {
    ivec3 ts = textureSize(heightArray, 0);
    float N = float(max(ts.x, ts.y));
    float maxScale = max(abs(uvScale.x), abs(uvScale.y)) * abs(frequency);
    return floor(log2(max(N * maxScale * nodeSize, 1.0)));
}

// Sampled height for the new path. Triplanar uses the same world-space
// projection/sign convention as Common.glsl; the three heights are blended
// with the geometric-normal weights so transitions stay continuous. Single
// projection / angular / custom modes use the dominant mapped UV.
float rmSampleDisplacementHeight(RmDisplacement d, MaterialMappingNamed m, int texType,
                                 vec2 uvScale, vec3 p, vec3 n, float lod) {
    vec2 scale = uvScale * d.frequency;
    vec2 uvX, uvY, uvZ;
    vec3 w;
    // Global surface mapping: one coherent single-mapping fetch replaces the
    // three triplanar projections; an invalid patch falls back to Triplanar.
    bool surfaceMapped = false;
#ifndef OCTREE_NO_MAPPING_FIELD
    if (mappingUsesTriplanar(texType)) {
        const uint mode = surfaceMappingModeForMaterial(d.material);
        if (surfaceMappingModeSelected(mode)) {
            SurfaceMappingResult sm =
                surfaceMappingEvaluatePoint(p, n, mode);
            if (sm.valid > 0.5) {
                uvX = sm.uv * scale;
                uvY = vec2(0.0);
                uvZ = vec2(0.0);
                w = vec3(1.0, 0.0, 0.0);
                surfaceMapped = true;
            }
        }
    }
#endif
    if (!surfaceMapped) {
        computeMaterialUVs(texType, d.material, p, n, scale,
                           ubo.triplanarThreshold, ubo.triplanarExponent,
                           uvX, uvY, uvZ, w);
    }

    // Procedural displacement source: a world-space 2D Perlin field in the
    // same projection frame as the material mapping. This is the "procedural
    // displacement function" path; no height texture is sampled.
    if (d.textureIndex == -2) {
        if (mappingUsesTriplanar(texType) && !surfaceMapped) {
            float nX = perlin2(uvX) * w.x;
            float nY = perlin2(uvY) * w.y;
            float nZ = perlin2(uvZ) * w.z;
            return clamp(0.5 + 0.5 * (nX + nY + nZ), 0.0, 1.0);
        }
        float n = perlin2(dominantMappingUV(w, uvX, uvY, uvZ));
        return clamp(0.5 + 0.5 * n, 0.0, 1.0);
    }

    const int heightBrush = d.textureIndex >= 0 ? d.textureIndex : d.material;
    int layer = brushLayer(heightBrush);
    if (mappingUsesTriplanar(texType) && !surfaceMapped) {
        float hX = w.x > 0.0 ? rmHeightSampleLod(uvX, layer, m.invertHeight, m.invertWidth, lod) : 0.0;
        float hY = w.y > 0.0 ? rmHeightSampleLod(uvY, layer, m.invertHeight, m.invertWidth, lod) : 0.0;
        float hZ = w.z > 0.0 ? rmHeightSampleLod(uvZ, layer, m.invertHeight, m.invertWidth, lod) : 0.0;
        return clamp(hX * w.x + hY * w.y + hZ * w.z, 0.0, 1.0);
    }
    return rmHeightSampleLod(dominantMappingUV(w, uvX, uvY, uvZ), layer,
                             m.invertHeight, m.invertWidth, lod);
}

// ── Secondary SDF scale patterns ──────────────────────────────────────────
// The pattern is evaluated in a cylindrical world frame whose axis follows the
// brush segment velocity. Triangular scales put their tip at -x (opposite the
// drag) and widen toward +x; hexagons use the same orientation. The stable
// frame is what keeps the scalar field continuous across octree cells.
// Everything is GPU-only: no scale is stored in the octree.

float rmSdHexagon2(vec2 p, float r) {
    const vec3 k = vec3(-0.866025404, 0.5, 0.577350269);
    p = abs(p);
    p -= 2.0 * min(dot(k.xy, p), 0.0) * k.xy;
    p -= vec2(clamp(p.x, -k.z * r, k.z * r), r);
    return length(p) * sign(p.y);
}

float rmTriangleScale(vec2 q) {
    // q is centered in one cell. Tip at x=-0.5, base at x=+0.5.
    float x = q.x + 0.5;                 // 0 at tip, 1 at base
    float halfWidth = 0.55 * x;
    float edge = halfWidth - abs(q.y);
    float shape = smoothstep(0.07, 0.0, edge);
    shape *= smoothstep(1.0, 0.90, x);   // bevel the trailing base
    shape *= smoothstep(0.0, 0.06, x);
    return shape;
}

float rmHexagonScale(vec2 q) {
    q.y *= 1.15;
    float d = rmSdHexagon2(q, 0.34);
    float shape = smoothstep(0.055, -0.005, d);
    // The -x corner is the leading point; make it the high edge and taper
    // toward the trailing +x side.
    shape *= mix(0.55, 1.0, smoothstep(0.45, -0.30, q.x));
    return shape;
}

// ── Platonic-solid secondary patterns ─────────────────────────────────────
// Convex polyhedra are represented by their normalized face planes. The max
// plane distance is a valid defining field for the solid (and is exact along
// each face normal); it is enough for a displacement relief and keeps the
// five solids cheap enough for a per-sample pattern.
const vec3 RM_TETRA_N[4] = vec3[4](
    vec3( 0.577350269,  0.577350269,  0.577350269),
    vec3( 0.577350269, -0.577350269, -0.577350269),
    vec3(-0.577350269,  0.577350269, -0.577350269),
    vec3(-0.577350269, -0.577350269,  0.577350269));
const vec3 RM_DODECA_N[12] = vec3[12](
    vec3(0.0, 0.525731112, 0.850650808), vec3(0.0, 0.525731112, -0.850650808),
    vec3(0.0, -0.525731112, 0.850650808), vec3(0.0, -0.525731112, -0.850650808),
    vec3(0.525731112, 0.850650808, 0.0), vec3(0.525731112, -0.850650808, 0.0),
    vec3(-0.525731112, 0.850650808, 0.0), vec3(-0.525731112, -0.850650808, 0.0),
    vec3(0.850650808, 0.0, 0.525731112), vec3(0.850650808, 0.0, -0.525731112),
    vec3(-0.850650808, 0.0, 0.525731112), vec3(-0.850650808, 0.0, -0.525731112));
const vec3 RM_ICOSA_N[20] = vec3[20](
    vec3( 0.577350269,  0.577350269,  0.577350269), vec3( 0.577350269,  0.577350269, -0.577350269),
    vec3( 0.577350269, -0.577350269,  0.577350269), vec3( 0.577350269, -0.577350269, -0.577350269),
    vec3(-0.577350269,  0.577350269,  0.577350269), vec3(-0.577350269,  0.577350269, -0.577350269),
    vec3(-0.577350269, -0.577350269,  0.577350269), vec3(-0.577350269, -0.577350269, -0.577350269),
    vec3(0.0, 0.525731112, 0.850650808), vec3(0.0, 0.525731112, -0.850650808),
    vec3(0.0, -0.525731112, 0.850650808), vec3(0.0, -0.525731112, -0.850650808),
    vec3(0.525731112, 0.850650808, 0.0), vec3(0.525731112, -0.850650808, 0.0),
    vec3(-0.525731112, 0.850650808, 0.0), vec3(-0.525731112, -0.850650808, 0.0),
    vec3(0.850650808, 0.0, 0.525731112), vec3(0.850650808, 0.0, -0.525731112),
    vec3(-0.850650808, 0.0, 0.525731112), vec3(-0.850650808, 0.0, -0.525731112));

// ── Stellated icosahedron (reuses the existing star primitive) ────────────
// The CPU primitive StarPolyhedronDistanceFunction builds one triangular
// pyramid over every face of RegularPolyhedronMeshes::icosahedron() with the
// existing spikeHeight = 0.8, then normalizes the furthest apex to unit
// circumradius. These constants are the same 20 base face planes and their 60
// lateral pyramid planes. A convex piece uses max(plane distances); the star
// is the union (min) of the base and the twenty pyramids. The max-plane value
// is a conservative lower bound with the exact same zero set, which keeps the
// secondary CSG march safe without a 400-triangle loop per sample.
// Verification: apex |field| < 1.2e-16; outside samples satisfy
// gpuField <= exactTriangleDistance.
const vec4 RM_STAR_BASE[20] = vec4[20](
    vec4(-0.356822090f, 0.000000000f, -0.934172359f, 0.498323923f),
    vec4(0.356822090f, 0.000000000f, -0.934172359f, 0.498323923f),
    vec4(-0.000000000f, -0.934172359f, -0.356822090f, 0.498323923f),
    vec4(-0.577350269f, -0.577350269f, -0.577350269f, 0.498323923f),
    vec4(0.577350269f, -0.577350269f, -0.577350269f, 0.498323923f),
    vec4(-0.356822090f, 0.000000000f, 0.934172359f, 0.498323923f),
    vec4(0.356822090f, -0.000000000f, 0.934172359f, 0.498323923f),
    vec4(0.000000000f, -0.934172359f, 0.356822090f, 0.498323923f),
    vec4(-0.577350269f, -0.577350269f, 0.577350269f, 0.498323923f),
    vec4(0.577350269f, -0.577350269f, 0.577350269f, 0.498323923f),
    vec4(0.000000000f, 0.934172359f, -0.356822090f, 0.498323923f),
    vec4(-0.577350269f, 0.577350269f, -0.577350269f, 0.498323923f),
    vec4(0.577350269f, 0.577350269f, -0.577350269f, 0.498323923f),
    vec4(-0.000000000f, 0.934172359f, 0.356822090f, 0.498323923f),
    vec4(-0.577350269f, 0.577350269f, 0.577350269f, 0.498323923f),
    vec4(0.577350269f, 0.577350269f, 0.577350269f, 0.498323923f),
    vec4(-0.934172359f, -0.356822090f, -0.000000000f, 0.498323923f),
    vec4(-0.934172359f, 0.356822090f, 0.000000000f, 0.498323923f),
    vec4(0.934172359f, -0.356822090f, 0.000000000f, 0.498323923f),
    vec4(0.934172359f, 0.356822090f, -0.000000000f, 0.498323923f)
);
const vec4 RM_STAR_LATERAL[60] = vec4[60](
    vec4(0.746840270f, 0.000000000f, -0.665003467f, -0.354738752f),
    vec4(-0.563288069f, -0.809703843f, -0.164578971f, -0.354738752f),
    vec4(-0.563288069f, 0.809703843f, -0.164578971f, -0.354738752f),
    vec4(0.563288069f, -0.809703843f, -0.164578971f, -0.354738752f),
    vec4(-0.746840270f, 0.000000000f, -0.665003467f, -0.354738752f),
    vec4(0.563288069f, 0.809703843f, -0.164578971f, -0.354738752f),
    vec4(-0.809703843f, -0.164578971f, -0.563288069f, -0.354738752f),
    vec4(0.809703843f, -0.164578971f, -0.563288069f, -0.354738752f),
    vec4(0.000000000f, -0.665003467f, 0.746840270f, -0.354738752f),
    vec4(-0.101715398f, 0.398709098f, -0.911419241f, -0.354738752f),
    vec4(0.398709098f, -0.911419241f, -0.101715398f, -0.354738752f),
    vec4(-0.911419241f, -0.101715398f, 0.398709098f, -0.354738752f),
    vec4(-0.398709098f, -0.911419241f, -0.101715398f, -0.354738752f),
    vec4(0.101715398f, 0.398709098f, -0.911419241f, -0.354738752f),
    vec4(0.911419241f, -0.101715398f, 0.398709098f, -0.354738752f),
    vec4(-0.563288069f, -0.809703843f, 0.164578971f, -0.354738752f),
    vec4(0.746840270f, -0.000000000f, 0.665003467f, -0.354738752f),
    vec4(-0.563288069f, 0.809703843f, 0.164578971f, -0.354738752f),
    vec4(-0.746840270f, 0.000000000f, 0.665003467f, -0.354738752f),
    vec4(0.563288069f, -0.809703843f, 0.164578971f, -0.354738752f),
    vec4(0.563288069f, 0.809703843f, 0.164578971f, -0.354738752f),
    vec4(0.809703843f, -0.164578971f, 0.563288069f, -0.354738752f),
    vec4(-0.809703843f, -0.164578971f, 0.563288069f, -0.354738752f),
    vec4(0.000000000f, -0.665003467f, -0.746840270f, -0.354738752f),
    vec4(0.398709098f, -0.911419241f, 0.101715398f, -0.354738752f),
    vec4(-0.101715398f, 0.398709098f, 0.911419241f, -0.354738752f),
    vec4(-0.911419241f, -0.101715398f, -0.398709098f, -0.354738752f),
    vec4(0.101715398f, 0.398709098f, 0.911419241f, -0.354738752f),
    vec4(-0.398709098f, -0.911419241f, 0.101715398f, -0.354738752f),
    vec4(0.911419241f, -0.101715398f, -0.398709098f, -0.354738752f),
    vec4(0.809703843f, 0.164578971f, -0.563288069f, -0.354738752f),
    vec4(-0.809703843f, 0.164578971f, -0.563288069f, -0.354738752f),
    vec4(-0.000000000f, 0.665003467f, 0.746840270f, -0.354738752f),
    vec4(0.398709098f, 0.911419241f, -0.101715398f, -0.354738752f),
    vec4(-0.101715398f, -0.398709098f, -0.911419241f, -0.354738752f),
    vec4(-0.911419241f, 0.101715398f, 0.398709098f, -0.354738752f),
    vec4(0.101715398f, -0.398709098f, -0.911419241f, -0.354738752f),
    vec4(-0.398709098f, 0.911419241f, -0.101715398f, -0.354738752f),
    vec4(0.911419241f, 0.101715398f, 0.398709098f, -0.354738752f),
    vec4(-0.809703843f, 0.164578971f, 0.563288069f, -0.354738752f),
    vec4(0.809703843f, 0.164578971f, 0.563288069f, -0.354738752f),
    vec4(0.000000000f, 0.665003467f, -0.746840270f, -0.354738752f),
    vec4(-0.101715398f, -0.398709098f, 0.911419241f, -0.354738752f),
    vec4(0.398709098f, 0.911419241f, 0.101715398f, -0.354738752f),
    vec4(-0.911419241f, 0.101715398f, -0.398709098f, -0.354738752f),
    vec4(-0.398709098f, 0.911419241f, 0.101715398f, -0.354738752f),
    vec4(0.101715398f, -0.398709098f, 0.911419241f, -0.354738752f),
    vec4(0.911419241f, 0.101715398f, -0.398709098f, -0.354738752f),
    vec4(-0.164578971f, -0.563288069f, -0.809703843f, -0.354738752f),
    vec4(-0.164578971f, -0.563288069f, 0.809703843f, -0.354738752f),
    vec4(-0.665003467f, 0.746840270f, 0.000000000f, -0.354738752f),
    vec4(-0.164578971f, 0.563288069f, 0.809703843f, -0.354738752f),
    vec4(-0.164578971f, 0.563288069f, -0.809703843f, -0.354738752f),
    vec4(-0.665003467f, -0.746840270f, 0.000000000f, -0.354738752f),
    vec4(0.164578971f, -0.563288069f, 0.809703843f, -0.354738752f),
    vec4(0.164578971f, -0.563288069f, -0.809703843f, -0.354738752f),
    vec4(0.665003467f, 0.746840270f, -0.000000000f, -0.354738752f),
    vec4(0.164578971f, 0.563288069f, -0.809703843f, -0.354738752f),
    vec4(0.164578971f, 0.563288069f, 0.809703843f, -0.354738752f),
    vec4(0.665003467f, -0.746840270f, 0.000000000f, -0.354738752f)
);

// Bounding spheres of the twenty pyramids (xyz = centre, w = radius) and of
// the base icosahedron. They are only used to raise the conservative plane
// field near edges/vertices: max(planeField, sphereBound) keeps the exact
// zero set (the sphere touches the piece at its vertices) while avoiding the
// near-zero shell a pure max-plane bound produces around sharp spikes.
const vec4 RM_STAR_PYRAMID[20] = vec4[20](
    vec4(-0.222565260f, 0.000000000f, -0.582683416f, 0.400813496f),
    vec4(0.222565260f, 0.000000000f, -0.582683416f, 0.400813496f),
    vec4(0.000000000f, -0.582683416f, -0.222565260f, 0.400813496f),
    vec4(-0.360118156f, -0.360118156f, -0.360118156f, 0.400813496f),
    vec4(0.360118156f, -0.360118156f, -0.360118156f, 0.400813496f),
    vec4(-0.222565260f, 0.000000000f, 0.582683416f, 0.400813496f),
    vec4(0.222565260f, 0.000000000f, 0.582683416f, 0.400813496f),
    vec4(0.000000000f, -0.582683416f, 0.222565260f, 0.400813496f),
    vec4(-0.360118156f, -0.360118156f, 0.360118156f, 0.400813496f),
    vec4(0.360118156f, -0.360118156f, 0.360118156f, 0.400813496f),
    vec4(0.000000000f, 0.582683416f, -0.222565260f, 0.400813496f),
    vec4(-0.360118156f, 0.360118156f, -0.360118156f, 0.400813496f),
    vec4(0.360118156f, 0.360118156f, -0.360118156f, 0.400813496f),
    vec4(0.000000000f, 0.582683416f, 0.222565260f, 0.400813496f),
    vec4(-0.360118156f, 0.360118156f, 0.360118156f, 0.400813496f),
    vec4(0.360118156f, 0.360118156f, 0.360118156f, 0.400813496f),
    vec4(-0.582683416f, -0.222565260f, 0.000000000f, 0.400813496f),
    vec4(-0.582683416f, 0.222565260f, 0.000000000f, 0.400813496f),
    vec4(0.582683416f, -0.222565260f, 0.000000000f, 0.400813496f),
    vec4(0.582683416f, 0.222565260f, 0.000000000f, 0.400813496f)
);
const float RM_STAR_BASE_RADIUS = 0.627095096;

float rmStarIcosahedronSdf(vec3 p) {
    // Every star point lies on/inside the unit circumsphere. For far samples,
    // return r - 1: it is a conservative lower bound (distance to the unit
    // sphere) and is safely positive at the 1.10 cutoff. Evaluating the thin
    // 1.0..1.10 shell avoids a near-zero constant shell that the march's hit
    // epsilon could mistake for a surface.
    float r = length(p);
    if (r > 1.10) return r - 1.0;

    // RM_STAR_BASE.w is the positive inradius of the base icosahedron, so the
    // inside test is dot(n,p) - w <= 0. The pyramid base plane is the same
    // plane with the opposite outward normal: w - dot(n,p) <= 0.
    float basePlane = dot(p, RM_STAR_BASE[0].xyz) - RM_STAR_BASE[0].w;
    for (int i = 1; i < 20; ++i) {
        basePlane = max(basePlane,
                        dot(p, RM_STAR_BASE[i].xyz) - RM_STAR_BASE[i].w);
    }
    float base = max(basePlane, r - RM_STAR_BASE_RADIUS);
    float star = base;
    for (int i = 0; i < 20; ++i) {
        float pyr = RM_STAR_BASE[i].w - dot(p, RM_STAR_BASE[i].xyz);
        for (int e = 0; e < 3; ++e) {
            vec4 lp = RM_STAR_LATERAL[3 * i + e];
            pyr = max(pyr, dot(p, lp.xyz) + lp.w);
        }
        vec4 sphere = RM_STAR_PYRAMID[i];
        pyr = max(pyr, length(p - sphere.xyz) - sphere.w);
        star = min(star, pyr);
    }
    return star;
}

// Circumradius of each Platonic pattern at its current local scale. The
// shader fields use these inradii: tetra 0.14, cube 0.27, octa 0.20, dodeca
// 0.20, icosa 0.18. Star is already normalized to unit circumradius. These
// constants let a target radius be specified as a world-space circumradius
// without changing the existing solid definitions.
float rmSolidReferenceRadius(int type) {
    if (type == RM_PATTERN_TETRAHEDRON) return 0.420000000;
    if (type == RM_PATTERN_CUBE) return 0.467653718;
    if (type == RM_PATTERN_OCTAHEDRON) return 0.346410162;
    if (type == RM_PATTERN_DODECAHEDRON) return 0.251681714;
    if (type == RM_PATTERN_ICOSAHEDRON) return 0.226513543;
    return 1.0; // stellated icosahedron
}

float rmPlatonicSdf(int type, vec3 p) {
    if (type == 5) { // tetrahedron
        float d = dot(p, RM_TETRA_N[0]);
        for (int i = 1; i < 4; ++i) d = max(d, dot(p, RM_TETRA_N[i]));
        return d - 0.14;
    }
    if (type == 6) { // cube
        return max(max(abs(p.x), abs(p.y)), abs(p.z)) - 0.27;
    }
    if (type == 7) { // octahedron
        return (abs(p.x) + abs(p.y) + abs(p.z)) * 0.577350269 - 0.20;
    }
    if (type == 8) { // dodecahedron
        float d = dot(p, RM_DODECA_N[0]);
        for (int i = 1; i < 12; ++i) d = max(d, dot(p, RM_DODECA_N[i]));
        return d - 0.20;
    }
    // icosahedron
    float d = dot(p, RM_ICOSA_N[0]);
    for (int i = 1; i < 20; ++i) d = max(d, dot(p, RM_ICOSA_N[i]));
    return d - 0.18;
}

float rmSolidLocalSdf(int type, vec3 p) {
    if (type == RM_PATTERN_STAR_ICOSAHEDRON) return rmStarIcosahedronSdf(p);
    return rmPlatonicSdf(type, p);
}

// A primitive must stay inside its axis-aligned world repeat cell even when
// its local +Y axis is oblique. For a cylinder of local radius r and height h
// the support along world axis i is r*sqrt(1-a_i^2) + (h/2)*|a_i|; a sphere is
// isotropic. Shrink both dimensions uniformly when that support exceeds the
// cell half-extent. This keeps the single-cell CSG evaluation conservative
// without a 3x3x3 neighbour search.
float rmPrimitiveWorldExtent(vec3 axis, float rLocal, float hLocal,
                             bool sphere) {
    if (sphere) return rLocal;
    vec3 a = abs(axis);
    vec3 e = rLocal * sqrt(max(vec3(0.0), vec3(1.0) - a * a)) +
             (hLocal * 0.5) * a;
    return max(max(e.x, e.y), e.z);
}

float rmPrimitiveFitScale(vec3 axis, float rLocal, float hLocal,
                          bool sphere) {
    float extent = rmPrimitiveWorldExtent(axis, rLocal, hLocal, sphere);
    return extent > 0.49 ? 0.49 / extent : 1.0;
}

// ── Shared shape description for smooth blending ──────────────────────────
// One descriptor works for every solid. Primitives use radius/height/top in
// world units. Platonic/stellated shapes use `size` as their world-space
// circumradius; the local field is evaluated at local/k and multiplied by k,
// which preserves a 1-Lipschitz world-space field at any target size.
struct RmShape {
    int type;
    float radius;
    float height;
    float topRadius;
    float size;
    bool openShell;
};

RmShape rmSourceShape(RmDisplacement d) {
    RmShape s;
    s.type = d.pattern;
    s.radius = d.patternRadius;
    s.height = d.patternHeight;
    s.topRadius = d.patternTopRadius;
    s.size = 0.0;
    s.openShell = d.pattern == RM_PATTERN_CYLINDER && !d.patternCaps;
    if (rmIsSolidPattern(d.pattern) && !rmIsPrimitivePattern(d.pattern)) {
        // Preserve the existing Platonic cell-relative size. The stellated
        // shape is normalized to unit circumradius; use the icosahedron's
        // reference radius so the star keeps the same footprint as the
        // existing Platonic relief instead of filling the whole cell.
        s.size = (d.pattern == RM_PATTERN_STAR_ICOSAHEDRON)
            ? d.patternRepeat * 0.226513543
            : rmSolidReferenceRadius(d.pattern) * d.patternRepeat;
    }
    return s;
}

RmShape rmTargetShape(RmDisplacement d) {
    RmShape s;
    s.type = d.patternTarget;
    s.radius = d.patternTargetRadius;
    s.height = d.patternTargetHeight;
    s.topRadius = d.patternTargetTopRadius;
    s.size = d.patternTargetRadius;
    s.openShell = d.patternTarget == RM_PATTERN_CYLINDER && !d.patternCaps;
    return s;
}

bool rmBlendActive(RmDisplacement d) {
    return rmIsSolidPattern(d.pattern) && rmIsSolidPattern(d.patternTarget) &&
           d.patternTarget > 0;
}

// Full local extent of one shape before the per-cell variation shrink. Used
// only to keep the jitter inside the cell; variation can only reduce it.
float rmShapeLocalExtent(RmShape s, vec3 axis, float repeat) {
    if (rmIsPrimitivePattern(s.type)) {
        const bool sphere = s.type == RM_PATTERN_SPHERE;
        float rLocal = clamp(s.radius, 1.0e-4, repeat * 0.49) / repeat;
        float hLocal = sphere ? 0.0
            : clamp(s.height, 1.0e-4, repeat * 0.98) / repeat;
        float fit = rmPrimitiveFitScale(axis, rLocal, hLocal, sphere);
        return rmPrimitiveWorldExtent(axis, rLocal * fit, hLocal * fit, sphere);
    }
    return clamp(s.size / repeat, 1.0e-4, 0.49);
}

// ── Shared geometric-pattern frame ────────────────────────────────────────
// Every solid pattern (Platonic and primitive) uses this same cell lattice and
// orientation frame. The local +Y axis follows the selected stroke/fixed axis;
// the per-cell spin and variation keep the repeated solids from looking rigid.
struct RmPatternFrame {
    vec3 axis;
    vec3 bitangent;
    vec3 normal;
    vec3 cell;
    vec3 local;
    float repeat;
    float age;
    float intensity;
};

float rmPatternHash01(vec3 cell, int salt) {
    ivec3 i = ivec3(cell) + ivec3(salt * 17, salt * 31, salt * 47);
    return float(sdfHashU(uvec3(i))) * (1.0 / 4294967295.0);
}

vec3 rmPatternHash3(vec3 cell) {
    return vec3(rmPatternHash01(cell, 0),
                rmPatternHash01(cell, 1),
                rmPatternHash01(cell, 2));
}

RmPatternFrame rmPatternFrame(RmDisplacement d, vec3 p) {
    RmPatternFrame f;
    f.repeat = max(d.patternRepeat, 1.0e-4);
    f.age = max(ubo.brushPhase - d.patternTime, 0.0);
    f.intensity = clamp(d.patternIntensity, 0.0, 1.0);

    // Movement-based orientation keeps the historical velocity axis; the fixed
    // mode lets a cone/cylinder keep a stable axis while the lattice still
    // animates along the stroke.
    f.axis = d.patternAxisMode > 0 ? d.patternAxis : d.patternVelocity;
    if (dot(f.axis, f.axis) < 1.0e-8) f.axis = vec3(0.0, 1.0, 0.0);
    f.axis = normalize(f.axis);
    vec3 helper = abs(f.axis.y) < 0.9 ? vec3(0.0, 1.0, 0.0)
                                      : vec3(1.0, 0.0, 0.0);
    f.bitangent = normalize(cross(helper, f.axis));
    f.normal = normalize(cross(f.axis, f.bitangent));

    vec3 q = p / f.repeat +
             d.patternVelocity *
                 (f.age * (0.25 + 0.75 * f.intensity) / f.repeat) +
             vec3(f.age * 0.025);
    f.cell = floor(q);
    vec3 local = transpose(mat3(f.bitangent, f.axis, f.normal)) *
                 (fract(q) - 0.5);

    float phase = float(sdfHashU(uvec3(ivec3(f.cell)))) *
                  (6.28318530718 / 4294967295.0);
    float spin = f.age * (0.35 + 0.65 * f.intensity) + phase;
    float cs = cos(spin), sn = sin(spin);
    local.xz = mat2(cs, -sn, sn, cs) * local.xz;

    // Primitive-source jitter. The margin keeps the jittered shape inside its
    // cell even when a blend target is larger, so the single-cell CSG
    // evaluation cannot clip a neighbour. Platonic-only sources keep their
    // existing (unjittered) frame, preserving the original pattern endpoints.
    if (rmIsPrimitivePattern(d.pattern) && d.patternVariation > 0.001) {
        float extent = rmShapeLocalExtent(rmSourceShape(d), f.axis, f.repeat);
        if (rmBlendActive(d)) {
            extent = max(extent,
                         rmShapeLocalExtent(rmTargetShape(d), f.axis, f.repeat));
        }
        float margin = max(0.0, 0.5 - extent);
        vec3 jitter = rmPatternHash3(f.cell) - 0.5;
        float jitterLen = length(jitter);
        if (jitterLen > 1.0e-6) {
            local -= jitter * (min(1.0, margin / jitterLen) *
                               d.patternVariation * 0.85);
        }
    }

    f.local = local;
    return f;
}

// Solid pattern field in local cell space. `sd` is negative inside the solid
// and has a local-cell-unit scale, so multiplying by the world repeat gives a
// conservative world field for CSG. Platonic solids keep their existing
// 0.055-local relief edge; the stellated icosahedron uses a narrower edge so
// its spike tips stay sharp.
float rmSolidPatternShape(RmDisplacement d, vec3 p, out float sd) {
    RmPatternFrame f = rmPatternFrame(d, p);
    sd = rmSolidLocalSdf(d.pattern, f.local);
    float edge = d.pattern == RM_PATTERN_STAR_ICOSAHEDRON ? 0.02 : 0.055;
    return smoothstep(edge, 0.0, sd);
}

// World-space edge used by the displacement mask. It matches the standalone
// path at the blend endpoints so 0/1 reproduce the source/target geometry.
float rmShapeMaskEdge(RmShape s, float repeat) {
    if (s.type == RM_PATTERN_STAR_ICOSAHEDRON) {
        return max(0.35, repeat * 0.02);
    }
    if (rmIsPrimitivePattern(s.type)) return max(0.35, repeat * 0.02);
    return repeat * 0.055;
}

// ── Shared primitive SDFs (sphere / cone / cylinder) ──────────────────────
// The cone and cylinder share a finite frustum profile. `r0` is the bottom
// radius, `r1` the top radius (0 = pointed cone), and `h` the height; all are
// in local cell units and the axis is local +Y. The profile distance is
// evaluated in the (radial, y) meridional plane, which is exact for a solid of
// revolution, and the sign comes from the radial/axial inside test.
float rmSdSegment2(vec2 p, vec2 a, vec2 b) {
    vec2 pa = p - a;
    vec2 ba = b - a;
    float t = clamp(dot(pa, ba) / max(dot(ba, ba), 1.0e-12), 0.0, 1.0);
    return length(pa - ba * t);
}

float rmSdFrustumLocal(vec3 p, float r0, float r1, float h) {
    float halfH = h * 0.5;
    float radial = length(p.xz);
    float t = clamp((p.y + halfH) / max(h, 1.0e-6), 0.0, 1.0);
    float rAt = mix(r0, r1, t);
    bool inside = p.y >= -halfH && p.y <= halfH && radial <= rAt;

    vec2 w = vec2(radial, p.y);
    float dLat = rmSdSegment2(w, vec2(r0, -halfH), vec2(r1, halfH));
    float dBot = rmSdSegment2(w, vec2(0.0, -halfH), vec2(r0, -halfH));
    float dTop = r1 > 1.0e-5
        ? rmSdSegment2(w, vec2(0.0, halfH), vec2(r1, halfH))
        : 1.0e9;
    float d = min(dLat, min(dBot, dTop));
    return inside ? -d : d;
}

// Shared primitive field in local cell units. `openShell` is only used by the
// displacement mask for an uncapped cylinder; CSG always uses the closed solid
// because an open boundary has no well-defined signed interior.
float rmPrimitiveLocalSdf(int type, RmPatternFrame f, float radius,
                          float height, float topRadius, float variation,
                          bool openShell) {
    const bool sphere = type == RM_PATTERN_SPHERE;
    float scale = 1.0 - 0.35 * variation * rmPatternHash01(f.cell, 5);
    float r = clamp(radius, 1.0e-4, f.repeat * 0.49) / f.repeat;
    float h = clamp(height, 1.0e-4, f.repeat * 0.98) / f.repeat;
    float fit = rmPrimitiveFitScale(f.axis, r, sphere ? 0.0 : h, sphere);
    r *= scale * fit;
    h *= scale * fit;
    if (sphere) {
        return length(f.local) - r;
    }
    if (type == RM_PATTERN_CYLINDER && openShell) {
        // Thin open wall: zero on the lateral surface, no cap disks.
        float radial = length(f.local.xz);
        return max(abs(radial - r), max(abs(f.local.y) - h * 0.5, 0.0));
    }
    float top = clamp(topRadius, 0.0, radius) / f.repeat * scale * fit;
    top = min(top, r);
    if (type == RM_PATTERN_CONE) {
        return rmSdFrustumLocal(f.local, r, top, h);
    }
    return rmSdFrustumLocal(f.local, r, r, h);
}

// Signed local field for any blend participant. For Platonic/stellated
// shapes, f(local/k)*k scales the unit-relative field to the requested
// world-space circumradius while preserving its Lipschitz constant.
float rmShapeLocalSdf(RmShape s, RmPatternFrame f, float variation) {
    if (rmIsPrimitivePattern(s.type)) {
        return rmPrimitiveLocalSdf(s.type, f, s.radius, s.height, s.topRadius,
                                   variation, s.openShell);
    }
    float desired = clamp(s.size / f.repeat, 1.0e-4, 0.49);
    float reference = max(rmSolidReferenceRadius(s.type), 1.0e-5);
    float k = max(desired / reference, 1.0e-5);
    return rmSolidLocalSdf(s.type, f.local / k) * k;
}

float rmShapeWorldSdf(RmShape s, RmPatternFrame f, float variation) {
    return rmShapeLocalSdf(s, f, variation) * f.repeat;
}

float rmPrimitivePatternShape(RmDisplacement d, vec3 p) {
    RmPatternFrame f = rmPatternFrame(d, p);
    const bool openShell = d.pattern == RM_PATTERN_CYLINDER && !d.patternCaps;
    float sd = rmPrimitiveLocalSdf(d.pattern, f, d.patternRadius,
                                   d.patternHeight, d.patternTopRadius,
                                   d.patternVariation, openShell) * f.repeat;
    // A small world-space edge keeps the relief continuous at octree scale and
    // avoids a hard step when the primitive is smaller than the raymarch band.
    return 1.0 - smoothstep(0.0, max(0.35, f.repeat * 0.02), sd);
}

// Blend parameter after the optional spatial ramp and easing curve. The ramp
// is evaluated along the pattern axis in world units; it is continuous across
// octree cells and is independent of the per-cell spin.
float rmBlendAmount(RmDisplacement d, vec3 p, RmPatternFrame f) {
    float t = d.patternBlend;
    if (d.patternBlendRamp > 0.001) {
        // Clamp to one repeat so the spatial derivative stays bounded and
        // rmSecondaryStepScale()'s conservative estimate matches this ramp.
        float len = max(d.patternBlendRampLength, f.repeat);
        float u = clamp((dot(p, f.axis) - d.patternBlendRampOffset) / len,
                        0.0, 1.0);
        t = clamp(t + d.patternBlendRamp * u, 0.0, 1.0);
    }
    float eased = smoothstep(0.0, 1.0, t);
    return mix(t, eased, d.patternBlendEasing);
}

// Blended mask and world-space field. Both source and target are conservative
// 1-Lipschitz world fields; their linear mix is therefore safe for the
// half-distance CSG step and gives a continuous geometric transformation.
float rmBlendPatternShape(RmDisplacement d, vec3 p, out float sd) {
    RmPatternFrame f = rmPatternFrame(d, p);
    RmShape source = rmSourceShape(d);
    RmShape target = rmTargetShape(d);
    float t = rmBlendAmount(d, p, f);
    // Exact endpoint branches: evaluate only the displayed shape at 0/1 and
    // reproduce the original source/target zero set without a mix rounding
    // term. Intermediate values need both fields.
    if (t <= 0.0) {
        sd = rmShapeWorldSdf(source, f, d.patternVariation);
        float edge = rmShapeMaskEdge(source, f.repeat);
        return 1.0 - smoothstep(0.0, max(0.35, edge), sd);
    }
    if (t >= 1.0) {
        sd = rmShapeWorldSdf(target, f, d.patternVariation);
        float edge = rmShapeMaskEdge(target, f.repeat);
        return 1.0 - smoothstep(0.0, max(0.35, edge), sd);
    }
    float sdSource = rmShapeWorldSdf(source, f, d.patternVariation);
    float sdTarget = rmShapeWorldSdf(target, f, d.patternVariation);
    sd = mix(sdSource, sdTarget, t);
    float edge = mix(rmShapeMaskEdge(source, f.repeat),
                     rmShapeMaskEdge(target, f.repeat), t);
    return 1.0 - smoothstep(0.0, max(0.35, edge), sd);
}

float rmBlendPatternDisplacement(RmDisplacement d, vec3 p) {
    float sd;
    float shape = rmBlendPatternShape(d, p, sd);
    return shape * d.patternDisplacement * d.strength * d.patternIntensity;
}

float rmSolidPatternDisplacement(RmDisplacement d, vec3 p) {
    float sd;
    float shape = rmSolidPatternShape(d, p, sd);
    return shape * d.patternDisplacement * d.strength * d.patternIntensity;
}

float rmVoronoi2D(vec2 uv) {
    vec2 cell = floor(uv);
    vec2 f = fract(uv);
    float minDist = 8.0;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 g = vec2(float(i), float(j));
            vec2 lattice = cell + g;
            uint h0 = sdfHashU(uvec3(ivec3(lattice, 0)));
            uint h1 = sdfHashU(uvec3(ivec3(lattice, 1)));
            vec2 seed = vec2(float(h0) * (1.0 / 4294967295.0),
                             float(h1) * (1.0 / 4294967295.0));
            minDist = min(minDist, length(g + seed - f));
        }
    }
    return 1.0 - smoothstep(0.0, 0.72, minDist);
}

// Normalized ridged noise in [0, 1]: three octaves of (1 - |Perlin|)^2. The
// abs fold produces sharp crests (unlike the smooth fBm of the Perlin
// pattern) while the octave sum keeps the field continuous across cells.
// The finest octave has a repeat/4 lattice cell, so the generic
// repeat * 0.10 step band still resolves it.
float rmRidgedNoise(vec3 p) {
    float total = 0.0;
    float norm = 0.0;
    float freq = 1.0;
    float amp = 1.0;
    for (int i = 0; i < 3; ++i) {
        float n = perlinNoise3D(p * freq);
        float ridge = 1.0 - abs(n);
        ridge *= ridge;
        total += amp * ridge;
        norm += amp;
        freq *= 2.0;
        amp *= 0.5;
    }
    return total / max(norm, 1e-6);
}

// Pattern mask in [0,1]; 1 = solid interior / peak.
float rmNoisePatternShape(RmDisplacement d, vec3 p) {
    float repeat = max(d.patternRepeat, 1.0e-4);
    float age = max(ubo.brushPhase - d.patternTime, 0.0);
    float intensity = clamp(d.patternIntensity, 0.0, 1.0);
    float motion = age * (0.25 + 0.75 * intensity);

    if (d.pattern == 3) {
        // 3D Perlin: the domain is advected by the full velocity vector, so
        // the noise travels along the brush trail as it animates.
        vec3 q = p / repeat + d.patternVelocity * (motion / repeat)
                 + vec3(age * 0.035);
        // Two octaves, not four. Every sample of this field runs through the
        // camera march, the LOD-locked shadow march and the AO probes; at the
        // authored repeat the finest four-octave cells are 6 world units,
        // which is finer than the CSG step band (repeat * 0.1 = 4.8 units,
        // stepped at 1/8..1/2 of that) can resolve anyway. The extra octaves
        // only aliased and roughly doubled the cost of the directional-Perlin
        // test scene (full-screen frames crossed the amdgpu watchdog).
        float n = fbm(q, 2, 0.5, 2.0);
        // Boost the low-contrast normalized FBM into a full 0..1 relief.
        return smoothstep(-0.35, 0.35, n);
    }

    if (d.pattern == RM_PATTERN_RIDGED_NOISE) {
        // Ridged noise: advect with the same trail frame as the Perlin mask,
        // then remap the ridge crests into a sharp 0..1 relief. Three octaves
        // keep the per-sample cost bounded while leaving repeat/4 features.
        vec3 q = p / repeat + d.patternVelocity * (motion / repeat)
                 + vec3(age * 0.035);
        return smoothstep(0.30, 0.80, rmRidgedNoise(q));
    }

    // Voronoi: a 2D cellular field in the same cylindrical frame as the scale
    // patterns. This keeps the 9-cell search cheap while still advecting with
    // the 3D velocity and time.
    vec3 axis = d.patternVelocity;
    if (dot(axis, axis) < 1.0e-8) axis = vec3(0.0, 1.0, 0.0);
    axis = normalize(axis);
    vec3 helper = abs(axis.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 bitangent = normalize(cross(helper, axis));
    vec3 normal = normalize(cross(axis, bitangent));
    vec3 radial = p - axis * dot(p, axis);
    float radLen = length(radial);
    float radius = radLen;
    float angle = radLen > 1.0e-6
        ? atan(dot(radial, bitangent), dot(radial, normal)) : 0.0;
    vec2 uv = vec2(dot(p, axis), angle * radius) / repeat;
    uv.x += motion * (0.25 + min(length(d.patternVelocity) / repeat, 2.0) * 0.5);
    uv.y += age * 0.05;
    return rmVoronoi2D(uv);
}

float rmNoisePatternDisplacement(RmDisplacement d, vec3 p) {
    float shape = rmNoisePatternShape(d, p);
    return shape * d.patternDisplacement * d.strength * d.patternIntensity;
}

float rmScalePatternHeight(vec2 uv, int type) {
    float row = floor(uv.y);
    uv.x += 0.5 * mod(row, 2.0);
    vec2 q = fract(uv) - 0.5;
    return (type == 1) ? rmTriangleScale(q) : rmHexagonScale(q);
}

// Scale-pattern mask in [0,1] in the cylindrical drag frame.
float rmScalePatternShape(RmDisplacement d, vec3 p) {
    // Cylindrical frame around the drag axis. Unlike a per-sample surface
    // tangent frame, this is continuous across octree cells (the scalar
    // pattern does not inherit trilinear normal jumps), which is essential for
    // a stable displaced zero set.
    vec3 axis = d.patternVelocity;
    if (dot(axis, axis) < 1.0e-8) axis = vec3(0.0, 1.0, 0.0);
    axis = normalize(axis);
    vec3 helper = abs(axis.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 bitangent = normalize(cross(helper, axis));
    vec3 normal = normalize(cross(axis, bitangent));

    float repeat = max(d.patternRepeat, 1.0e-4);
    vec3 radial = p - axis * dot(p, axis);
    float radLen = length(radial);
    float radius = radLen;
    float angle = radLen > 1.0e-6
        ? atan(dot(radial, bitangent), dot(radial, normal)) : 0.0;
    vec2 uv = vec2(dot(p, axis), angle * radius) / repeat;

    float speed = length(d.patternVelocity);
    float age = max(ubo.brushPhase - d.patternTime, 0.0);
    float intensity = clamp(d.patternIntensity, 0.0, 1.0);
    uv.x += age * (0.20 + 0.35 * min(speed / repeat, 2.0)) *
            (0.25 + 0.75 * intensity);
    float shape = rmScalePatternHeight(uv, d.pattern);
    float pulse = 0.90 + 0.10 * sin(ubo.brushPhase * 2.0 + uv.y * 6.28318530718);
    return shape * pulse;
}

// Shape mask [0,1] for any secondary pattern. Solid patterns use their local
// signed field through the shared frame; blends mix the two world-space
// fields before the relief mask is formed.
float rmPatternShape(RmDisplacement d, vec3 p) {
    if (rmBlendActive(d)) {
        float sd;
        return rmBlendPatternShape(d, p, sd);
    }
    if (rmIsPrimitivePattern(d.pattern)) return rmPrimitivePatternShape(d, p);
    if (rmIsSolidPattern(d.pattern)) {
        float sd;
        return rmSolidPatternShape(d, p, sd);
    }
    if (d.pattern >= RM_PATTERN_PERLIN) return rmNoisePatternShape(d, p);
    return rmScalePatternShape(d, p);
}

float rmPatternDisplacement(RmDisplacement d, vec3 p) {
    if (rmBlendActive(d)) return rmBlendPatternDisplacement(d, p);
    const float scale = d.patternDisplacement * d.strength * d.patternIntensity;
    if (rmIsPrimitivePattern(d.pattern))
        return rmPrimitivePatternShape(d, p) * scale;
    if (rmIsSolidPattern(d.pattern)) return rmSolidPatternDisplacement(d, p);
    // Remaining categories are noise/scale; call them directly instead of
    // rmPatternShape() so the inliner does not duplicate the blend/primitive/
    // solid branches a second time inside the final arm.
    if (d.pattern >= RM_PATTERN_PERLIN) return rmNoisePatternShape(d, p) * scale;
    return rmScalePatternShape(d, p) * scale;
}

// ── Animated 3D Voronoi cells (pattern 4, CSG modes) ─────────────────────
// True jittered-lattice field for Union/Intersection/Subtraction. The sign is
// inverted relative to the classic wall Voronoi: the field is negative inside
// a cell interior (the solid) and positive in the border gap. An intersection
// with the primary surface therefore keeps the cells and carves the borders.
//
// The lattice is advected by the segment velocity and every seed slowly
// orbits its central jitter point, so the cells keep animating even when the
// segment is stationary. The orbit stays inside the cell, which keeps the
// 3x3x3 seed search exact for any jittered lattice.
float rmGeometricVoronoiSdf(RmDisplacement d, vec3 p) {
    float repeat = max(d.patternRepeat, 1.0e-4);
    float age = max(ubo.brushPhase - d.patternTime, 0.0);
    float intensity = clamp(d.patternIntensity, 0.0, 1.0);
    float motion = age * (0.25 + 0.75 * intensity);

    vec3 q = p / repeat + d.patternVelocity * (motion / repeat);
    vec3 baseCell = floor(q);

    float f1 = 1.0e10;
    float f2 = 1.0e10;
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                ivec3 cell = ivec3(baseCell) + ivec3(x, y, z);
                // One hash per seed: three 10-bit jitter components plus the
                // orbit phase.
                uint h = sdfHashU(uvec3(cell));
                vec3 jitter = vec3(float(h & 1023u),
                                   float((h >> 10u) & 1023u),
                                   float((h >> 20u) & 1023u)) *
                              (1.0 / 1023.0);
                float phase = float(h) * (6.28318530718 / 4294967295.0);
                // Central-region seed (0.12..0.88) with a small orbit
                // (+-0.055), so it never leaves its own lattice cell.
                vec3 seed = 0.12 + 0.76 * jitter;
                seed += 0.11 * sin(age * 1.9 + phase) * (jitter - 0.5);
                vec3 r = vec3(cell) + seed - q;
                float distSq = dot(r, r);
                if (distSq < f1) {
                    f2 = f1;
                    f1 = distSq;
                } else if (distSq < f2) {
                    f2 = distSq;
                }
            }
        }
    }

    // 0.5 * (F2 - F1) is a lower bound on the distance to the nearest cell
    // wall; scaled by the repeat it is in world units. Negating it makes the
    // cell interior solid and the border gap empty.
    float wallDistance = 0.5 * (sqrt(f2) - sqrt(f1)) * repeat;
    float gap = abs(d.patternDisplacement) * d.strength * d.patternIntensity;
    return gap - wallDistance;
}

// Signed world-space secondary SDF used by the Union/Intersection/Subtraction
// modes. Negative = inside the secondary shape. Primitive fields are exact
// world distances; Platonic/stellated fields are conservative plane fields
// multiplied by the repeat. The blended field is a linear mix of two
// 1-Lipschitz fields, so it remains suitable for the half-distance CSG step.
float rmSecondarySdf(RmDisplacement d, vec3 p) {
    if (d.voronoiCells) return rmGeometricVoronoiSdf(d, p);
    float scale = max(abs(d.patternDisplacement), 1.0e-4) *
                  max(d.strength, 0.0) * max(d.patternIntensity, 0.0);
    if (rmBlendActive(d) || rmIsPrimitivePattern(d.pattern) ||
        rmIsSolidPattern(d.pattern)) {
        RmPatternFrame f = rmPatternFrame(d, p);
        if (rmBlendActive(d)) {
            RmShape source = rmSourceShape(d);
            RmShape target = rmTargetShape(d);
            float t = rmBlendAmount(d, p, f);
            float sourceSd = 0.0;
            float targetSd = 0.0;
            if (t < 1.0) sourceSd = rmShapeWorldSdf(source, f, d.patternVariation);
            if (t > 0.0) targetSd = rmShapeWorldSdf(target, f, d.patternVariation);
            if (t <= 0.0) return sourceSd;
            if (t >= 1.0) return targetSd;
            return mix(sourceSd, targetSd, t);
        }
        if (rmIsPrimitivePattern(d.pattern)) {
            // Radius/height are world units, so the local field is already a
            // distance once multiplied by the repeat. CSG always uses the
            // closed solid; the open-shell variant is a displacement relief
            // only.
            return rmPrimitiveLocalSdf(d.pattern, f, d.patternRadius,
                                       d.patternHeight, d.patternTopRadius,
                                       d.patternVariation, false) * f.repeat;
        }
        float sd = rmSolidLocalSdf(d.pattern, f.local);
        // Preserve the existing Platonic CSG magnitude (the zero set is
        // unchanged either way). The new stellated pattern has no legacy
        // scaling, so use the conservative world-space field for it.
        if (d.pattern == RM_PATTERN_STAR_ICOSAHEDRON) return sd * f.repeat;
        return sd * scale * 2.0;
    }
    float shape = (d.pattern >= RM_PATTERN_PERLIN) ? rmNoisePatternShape(d, p)
                                                   : rmScalePatternShape(d, p);
    return (0.5 - shape) * scale;
}

// Signed world-space displacement at `p`. `n` is the base SDF normal used to
// select the triplanar projection (the same normal the old bump used).
// Non-procedural surface-offset/pattern displacement. Kept separate from the
// procedural branch so the base-field evaluator's legacy path does not inline
// the procedural evaluators (the NIR inliner duplicates every static call
// site).
float rmDisplacementValueLegacy(RmDisplacement d, MaterialMappingNamed m, int material,
                                int texType, vec2 uvScale, vec3 p, vec3 n,
                                float lod) {
    if (!d.legacy && d.pattern > 0) {
        float disp = rmPatternDisplacement(d, p);
        return clamp(disp, -d.bounds, d.bounds);
    }

    float h;
    if (d.legacy) {
        // Bit-identical to the previous tessellation bump path unless the
        // global surface-following algorithm replaces the Triplanar mapping.
        if (mappingUsesTriplanar(texType)) {
            bool mapped = false;
#ifndef OCTREE_NO_MAPPING_FIELD
            const uint mode = surfaceMappingModeForMaterial(material);
            if (surfaceMappingModeSelected(mode)) {
                SurfaceMappingResult sm =
                    surfaceMappingEvaluatePoint(p, n, mode);
                if (sm.valid > 0.5) {
                    h = rmHeightSampleLod(sm.uv * uvScale, brushLayer(material),
                                          m.invertHeight, m.invertWidth, lod);
                    mapped = true;
                }
            }
#endif
            if (!mapped) {
                h = sampleHeightTriplanarWLod(p, n, computeTriplanarWeights(n),
                                              material, uvScale, lod);
            }
        } else {
            vec2 uvX, uvY, uvZ;
            vec3 w;
            computeMaterialUVs(texType, material, p, n, uvScale,
                               ubo.triplanarThreshold, ubo.triplanarExponent,
                               uvX, uvY, uvZ, w);
            h = sampleHeightLod(dominantMappingUV(w, uvX, uvY, uvZ), material, lod);
        }
    } else {
        h = rmSampleDisplacementHeight(d, m, texType, uvScale, p, n, lod);
    }

    float norm = h - 0.5 + d.offset;
    float disp = norm * d.amplitude * d.strength;
    if (mappingUsesAngular(texType)) {
        vec3 ad = p - m.mappingOrigin.xyz;
        float ar = length(ad);
        disp *= (ar > 1.0e-5)
            ? smoothstep(TEXTURE_ANGULAR_POLE_S0, TEXTURE_ANGULAR_POLE_S1,
                         length(ad.xz) / ar)
            : 0.0;
    }
    float bound = d.bounds > 0.0 ? d.bounds : abs(d.amplitude) * d.strength;
    return clamp(disp, -bound, bound);
}

float rmDisplacementValue(RmDisplacement d, MaterialMappingNamed m, int material,
                          int texType, vec2 uvScale, vec3 p, vec3 n, float lod) {
    if (!d.enabled) return 0.0;
    // CSG modes drive the field directly; they are not a surface offset.
    if (!d.legacy && d.pattern > 0 && d.operation != RM_SECONDARY_DISPLACE)
        return 0.0;

#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (d.procedural) {
#ifdef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        // Geometry-only procedural variants (trace / march telemetry) still
        // need the scalar surface-shift displacement for hit normals; the CSG
        // path uses procMaterial3DSolidWorld() in rmBaseFieldEx().
        uint ppSeed = 0u;
        if (!proc3IsLabBrush(material)) {
            int last = max(int(proceduralMaterialParams.length()) - 1, 0);
            int base = clamp(brushBaseIndex(material), 0, last);
            ppSeed = proceduralMaterialParams[base].header.w;
        }
        float shiftWorld;
        float rawSd;
        procProceduralBrushGeometry(material, ppSeed, p, uvScale, 1.0,
                                    abs(d.amplitude), true, false, shiftWorld,
                                    rawSd);
        float shiftBound = max(d.bounds, abs(d.amplitude));
        return clamp(shiftWorld, -shiftBound, shiftBound);
#else
        // True 3D SDF procedural field: q = worldPos * worldUVScale. The
        // evaluator returns signed relief in [-1,1]; multiply by the physical
        // metre amplitude and clamp to the conservative material bound.
        float relief = proc3DisplacementMeters(material, p, uvScale, 1.0);
        float shiftBound = max(d.bounds, abs(d.amplitude));
        return clamp(relief, -shiftBound, shiftBound);
#endif
    }
#endif
    return rmDisplacementValueLegacy(d, m, material, texType, uvScale, p, n,
                                      lod);
}

float rmShapeWavelength(RmShape s, RmDisplacement d, vec3 axis,
                        float repeat) {
    if (rmIsPrimitivePattern(s.type)) {
        const bool sphere = s.type == RM_PATTERN_SPHERE;
        float rLocal = clamp(s.radius, 1.0e-4, repeat * 0.49) / repeat;
        float hLocal = sphere ? 0.0
            : clamp(s.height, 1.0e-4, repeat * 0.98) / repeat;
        float fit = rmPrimitiveFitScale(axis, rLocal, hLocal, sphere);
        float feature = max(s.radius * fit, 1.0e-3);
        if (s.type == RM_PATTERN_CONE || s.type == RM_PATTERN_CYLINDER) {
            feature = min(feature, max(s.height * fit * 0.5, 1.0e-3));
        }
        // Variation can shrink the per-cell solid by up to 35%.
        feature *= (1.0 - 0.35 * d.patternVariation);
        return max(min(feature * 0.5, repeat * 0.10), 1.0e-4);
    }
    if (s.type == RM_PATTERN_STAR_ICOSAHEDRON) {
        // The spike tips are the finest feature; stay below half the
        // circumradius even when the requested star is large.
        return max(min(repeat * 0.10, s.size * 0.175), 1.0e-4);
    }
    return max(repeat * 0.10, 1.0e-4);
}

// World-space feature wavelength used by the conservative step. For the new
// path this is the inverse of the effective UV scale (the material frequency
// is the declared band limit). For legacy it is the raster tessellation
// spacing the old march used.
float rmDisplacementWavelength(RmDisplacement d, vec2 uvScale,
                               float nodeSize, float legacyTessLevels) {
    if (!d.enabled) return 0.0;
    if (d.legacy) {
        return nodeSize / clamp(legacyTessLevels, 1.0, 64.0);
    }
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (d.procedural) {
        // The 3D field repeats over one world tile (1 / uvScale), shortened
        // by the profile coordinate frequency; cells, wall thickness and
        // shell relief set the smallest resolved feature.
        const float baseWs = 0.5 * (abs(uvScale.x) + abs(uvScale.y));
        float freq = 1.0;
        if (proc3IsLabBrush(d.material)) {
            if (procLabActiveCount() > 0)
                freq = proc3CoordinateFrequency(proceduralLab.entries[0].params);
        } else {
            int lastP = max(int(proceduralMaterialParams.length()) - 1, 0);
            int baseP = clamp(brushBaseIndex(d.material), 0, lastP);
            freq = proc3CoordinateFrequency(proceduralMaterialParams[baseP]);
        }
        const float tile = 1.0 / max(baseWs * freq, 1.0e-6);
        float cells = max(proc3BrushParams(d.material).shapeA.x, 2.0);
        if (proc3IsLabBrush(d.material)) {
            const int lc = procLabActiveCount();
            for (int li = 0; li < lc; ++li)
                cells = max(cells, proceduralLab.entries[li].params.shapeA.x);
        }
        float cellFeature = min(tile / (cells * 2.0), tile / 16.0);
        float reliefFeature = max(abs(d.amplitude) * 2.0, 1.0e-4);
        return max(min(cellFeature, reliefFeature), 1.0e-4);
    }
#endif
    if (rmBlendActive(d)) {
        float repeat = max(d.patternRepeat, 1.0e-4);
        vec3 axis = d.patternAxisMode > 0 ? d.patternAxis : d.patternVelocity;
        if (dot(axis, axis) < 1.0e-8) axis = vec3(0.0, 1.0, 0.0);
        axis = normalize(axis);
        float feature = min(
            rmShapeWavelength(rmSourceShape(d), d, axis, repeat),
            rmShapeWavelength(rmTargetShape(d), d, axis, repeat));
        // The optional stroke ramp adds a spatial derivative. Clamp the band
        // to a fraction of the ramp length so the transition itself is
        // sampled; the CSG step also applies rmSecondaryStepScale().
        if (d.patternBlendRamp > 0.001) {
            float len = max(d.patternBlendRampLength, repeat);
            feature = min(feature, max(len * 0.25, 1.0e-4));
        }
        return max(feature, 1.0e-4);
    }
    if (rmIsPrimitivePattern(d.pattern)) {
        float repeat = max(d.patternRepeat, 1.0e-4);
        vec3 axis = d.patternAxisMode > 0 ? d.patternAxis : d.patternVelocity;
        if (dot(axis, axis) < 1.0e-8) axis = vec3(0.0, 1.0, 0.0);
        axis = normalize(axis);
        return rmShapeWavelength(rmSourceShape(d), d, axis, repeat);
    }
    if (rmIsSolidPattern(d.pattern)) {
        float repeat = max(d.patternRepeat, 1.0e-4);
        vec3 axis = d.patternAxisMode > 0 ? d.patternAxis : d.patternVelocity;
        if (dot(axis, axis) < 1.0e-8) axis = vec3(0.0, 1.0, 0.0);
        axis = normalize(axis);
        return rmShapeWavelength(rmSourceShape(d), d, axis, repeat);
    }
    if (d.pattern > 0) return max(d.patternRepeat * 0.10, 1.0e-4);

    vec2 s = abs(uvScale) * d.frequency;
    float scale = max(max(s.x, s.y), 1e-6);
    return 1.0 / scale;
}

// Extra step correction for the spatial blend ramp and the ridged-noise CSG
// mask. A constant solid blend is a convex combination of two 1-Lipschitz
// fields, but a ramp adds |B-A| * dt/ds. The ridged mask is not a distance
// field either: its (1 - |Perlin|)^2 crests and the smoothstep remap make its
// world gradient exceed 1 at the authored scale. Clamp the ramp length to at
// least one repeat and divide the CSG step by the resulting conservative
// Lipschitz estimate.
float rmSecondaryStepScale(RmDisplacement d) {
    float scale = 1.0;
    if (d.pattern == RM_PATTERN_RIDGED_NOISE) {
        // Three-octave normalized ridge: max |grad q| =
        // sum(amp * freq) * 6 / sum(amp) = 10.2857. q = p / repeat, the
        // smoothstep(0.30, 0.80) remap peaks at 3, and the mask is scaled by
        // |patternDisplacement| * strength * intensity.
        float repeat = max(d.patternRepeat, 1.0e-4);
        float maskGrad = (10.2857 / repeat) * 3.0 *
                         abs(d.patternDisplacement) *
                         max(d.strength, 0.0) *
                         max(d.patternIntensity, 0.0);
        // The caller steps by abs(d) * 0.5 * scale; require that step to stay
        // below abs(d) / maskGrad.
        scale = min(1.0, 2.0 / max(maskGrad, 1.0e-6));
    }
    if (!rmBlendActive(d) || d.patternBlendRamp <= 0.001) return scale;
    float repeat = max(d.patternRepeat, 1.0e-4);
    float len = max(d.patternBlendRampLength, repeat);
    float lip = 1.0 + 1.75 * repeat * d.patternBlendRamp / len;
    return scale * (1.0 / max(1.0, 0.5 * lip));
}


// ── Conservative Lipschitz bounds for legacy height-map displacement ───────
// Secondary SDF/displacement bounds are precomputed on the CPU into the
// Material record (MaterialPatternNamed::secondaryCsgLip / patternDisplacementLip).
// This helper bounds the legacy/new height-map displacement field (including
// the procedural textureIndex == -2 Perlin2 source). `normalLip` bounds
// ||D n||_2 of the normal passed to the projection. Height textures are
// sampled with bilinear/trilinear filtering of values in [0,1]; every mip
// level's per-UV-axis derivative is bounded by the base resolution N.
float rmTriplanarWeightLipschitz() {
    const float t = ubo.triplanarThreshold;
    const float e = max(1.0, ubo.triplanarExponent);
    const float xMin = max(0.57735026919 - t, 0.0);
    const float wMin = pow(xMin, e);
    const float Smin = wMin + 1.0e-6;
    const float xMax = max(1.0 - t, 0.0);
    const float dmax = e * pow(max(xMax, 1.0e-6), max(e - 1.0, 0.0));
    return 3.0 * 1.73205080757 * dmax / Smin;
}

float rmDisplacementHeightLipschitz(RmDisplacement d, MaterialMappingNamed m,
                                    int material, int texType, vec2 uvScale,
                                    vec3 p, vec3 n, float normalLip,
                                    float lod) {
    if (!d.enabled) return 0.0;
    if (!d.legacy && d.pattern > 0 && d.operation != RM_SECONDARY_DISPLACE)
        return 0.0;
    if (d.procedural) return 0.0;
    const float amp = abs(d.amplitude) * clamp(d.strength, 0.0, 1.0);
    const vec2 scale = uvScale * d.frequency;
    const float maxScale = max(abs(scale.x), abs(scale.y));
    const bool triplanar = mappingUsesTriplanar(texType);
    const ivec3 ts = textureSize(heightArray, 0);
    const float N = float(max(max(ts.x, 1), max(ts.y, 1)));
    // The field samples height textures at integer mip `lod`; a mip's
    // bilinear value changes by at most 1 over one of its texels, so its
    // per-UV derivative is bounded by N / 2^lod (never below one texel).
    const float Neff = max(N / exp2(lod), 1.0);
    if (mappingUsesAngular(texType)) {
        // Legacy Angular UV: spherical-coordinate derivative bound times the
        // pole fade weight, plus the fade's own derivative where h-0.5+offset
        // can be non-zero. Below the pole cap the displacement is exactly 0.
        float poleW, uvGrad, wGrad;
        textureMappingAngularDerivatives(m, p, poleW, uvGrad, wGrad);
        if (poleW <= 0.0) return 0.0;
        const float normBound = 0.5 + abs(d.offset);
        const float direct = (d.textureIndex == -2) ? 4.46 : 1.41421356 * Neff;
        return amp * (poleW * direct * uvGrad + normBound * wGrad);
    }
    if (d.textureIndex == -2) {
        const float direct = 8.92 * maxScale;
        if (triplanar) {
            const float weightTerm = 1.41421356 *
                rmTriplanarWeightLipschitz() * max(normalLip, 0.0);
            return amp * 0.5 * (direct + weightTerm);
        }
        return amp * 0.5 * direct;
    }
    const float direct = 1.41421356 * Neff * maxScale;
    if (triplanar) {
        const float weightTerm = rmTriplanarWeightLipschitz() *
                                 max(normalLip, 0.0);
        return amp * (direct + weightTerm);
    }
    return amp * direct;
}

// World-ray distance to the next discontinuity plane of the secondary pattern
// cell frame (rmPatternFrame local = fract(q)-0.5) or to the cylindrical
// branch cut used by the angular scale/Voronoi patterns. Primitives, Platonic
// solids and blend shapes are smooth inside a cell and jump at integer q faces,
// where q = p/repeat + velocity*time/repeat + vec3(time*0.025) (see
// rmPatternFrame). Scale patterns and 2D Voronoi use uv.y =
// atan2(radial.bitangent, radial.normal)*radius/repeat, whose branch cut is
// the half-plane radial.bitangent == 0, radial.normal < 0; the field jumps
// across that cut by a non-integer uv.y shift, so the march must not cross it
// in one conservative step either. Returns 0 on a face (march nudges across
// it), 1e30 if not applicable.
float rmSecondaryCellBoundaryDistance(RmDisplacement d, vec3 p, vec3 rd) {
    if (!d.enabled || d.procedural || d.legacy || d.pattern <= 0) return 1.0e30;
    const bool framePattern = rmBlendActive(d) || rmIsPrimitivePattern(d.pattern) ||
                              rmIsSolidPattern(d.pattern);
    const bool cylindrical = d.pattern == RM_PATTERN_TRIANGLES ||
                             d.pattern == RM_PATTERN_HEXAGONS ||
                             (d.pattern == RM_PATTERN_VORONOI && !d.voronoiCells);
    if (!framePattern && !cylindrical) return 1.0e30;
    float best = 1.0e30;
    if (framePattern) {
        const float repeat = max(d.patternRepeat, 1.0e-4);
        const float age = max(ubo.brushPhase - d.patternTime, 0.0);
        const float intensity = clamp(d.patternIntensity, 0.0, 1.0);
        const vec3 q = p / repeat +
            d.patternVelocity * (age * (0.25 + 0.75 * intensity) / repeat) +
            vec3(age * 0.025);
        const vec3 dq = rd / repeat;
        const vec3 nearest = floor(q + 0.5);
        if (abs(q.x - nearest.x) < 1.0e-5 ||
            abs(q.y - nearest.y) < 1.0e-5 ||
            abs(q.z - nearest.z) < 1.0e-5) return 0.0;
        if (dq.x > 1.0e-9) best = min(best, (floor(q.x) + 1.0 - q.x) / dq.x);
        else if (dq.x < -1.0e-9) best = min(best, (ceil(q.x) - 1.0 - q.x) / dq.x);
        if (dq.y > 1.0e-9) best = min(best, (floor(q.y) + 1.0 - q.y) / dq.y);
        else if (dq.y < -1.0e-9) best = min(best, (ceil(q.y) - 1.0 - q.y) / dq.y);
        if (dq.z > 1.0e-9) best = min(best, (floor(q.z) + 1.0 - q.z) / dq.z);
        else if (dq.z < -1.0e-9) best = min(best, (ceil(q.z) - 1.0 - q.z) / dq.z);
    }
    if (cylindrical) {
        vec3 axis = d.patternVelocity;
        if (dot(axis, axis) < 1.0e-8) axis = vec3(0.0, 1.0, 0.0);
        axis = normalize(axis);
        vec3 helper = abs(axis.y) < 0.9 ? vec3(0.0, 1.0, 0.0)
                                        : vec3(1.0, 0.0, 0.0);
        const vec3 bitangent = normalize(cross(helper, axis));
        const vec3 normal = normalize(cross(axis, bitangent));
        const float side = dot(p, bitangent);
        const float denom = dot(rd, bitangent);
        if (abs(denom) > 1.0e-9) {
            const float tCut = -side / denom;
            if (tCut >= 0.0) {
                const vec3 pc = p + rd * tCut;
                if (dot(pc, normal) <= 0.0) best = min(best, tCut);
            }
        } else if (abs(side) < 1.0e-5 && dot(p, normal) <= 0.0) {
            best = 0.0;
        }
    }
    return best > 0.0 ? best : (best == 0.0 ? 0.0 : 1.0e30);
}
#endif // OCTREE_DISPLACEMENT_FIELD_GLSL
