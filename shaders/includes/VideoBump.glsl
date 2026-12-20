#ifndef VIDEO_BUMP_GLSL
#define VIDEO_BUMP_GLSL

// Albedo-derived video bump/carving height field. Every video shape is an
// analytic SDF whose surface is offset by this field; the SDF ray march
// intersects that displaced surface and reconstructs the shading normal from
// the field's spatial derivatives.
//
// Requires SceneBindings.glsl and TextureMapping.glsl to be included first:
// these helpers read materials[] / materialVideoBumpNamed() and the mapping enums, and
// call textureMappingUV(). The caller declares `videoArray` at its own
// set/binding before including this file; all samples use explicit LODs.

#include "../types/MaterialVideoBumpNamed.glsl"

// ── Albedo-derived bump / carving ─────────────────────────────────────────
// Ids mirror VideoBumpExtractionMode / VideoBumpTransform in src/core/types/.
const int BUMP_EXTRACT_LUMINANCE = 0;
const int BUMP_EXTRACT_RED = 1;
const int BUMP_EXTRACT_GREEN = 2;
const int BUMP_EXTRACT_BLUE = 3;
const int BUMP_EXTRACT_MAX_RGB = 4;
const int BUMP_EXTRACT_MIN_RGB = 5;
const int BUMP_EXTRACT_SATURATION = 6;

const int BUMP_TRANSFORM_LINEAR = 0;
const int BUMP_TRANSFORM_POWER = 1;
const int BUMP_TRANSFORM_SMOOTHSTEP = 2;
const int BUMP_TRANSFORM_THRESHOLD = 3;
const int BUMP_TRANSFORM_LEVELS = 4;
const int BUMP_TRANSFORM_CONTRAST = 5;

// ── Hoisted material parameters ───────────────────────────────────────────
// The packed material is constant for a whole video draw, so the displaced
// SDF shaders decode it and clamp every bump control once per fragment and
// pass this struct through the march. The old code re-read the video-bump material struct
// and re-clamped strength/scale/transform values for every height sample.
struct VideoBumpParams {
    bool enabled;
    int extraction;
    int transform;
    float power;
    float edge0;
    float edge1;
    float threshold;
    float levelsMin;
    float levelsMax;
    float contrast;
    float heightOffset;
    float strength;
    float worldHeightScale;
    float spatialScale;    // metres per Albedo repeat (clamped)
    float invSpatialScale; // 1 / spatialScale precomputed for every sample
};

VideoBumpParams videoBumpParams(MaterialVideoBumpNamed mat) {
    VideoBumpParams p;
    p.extraction = mat.videoBumpExtraction;
    p.transform = mat.videoBumpTransform;
    p.power = clamp(mat.videoBumpPower, 0.1, 8.0);
    p.edge0 = clamp(mat.videoBumpSmoothstepEdge0, 0.0, 1.0);
    p.edge1 = clamp(mat.videoBumpSmoothstepEdge1, 0.0, 1.0);
    p.threshold = clamp(mat.videoBumpThreshold, 0.0, 1.0);
    p.levelsMin = clamp(mat.videoBumpLevelsMin, 0.0, 1.0);
    p.levelsMax = clamp(mat.videoBumpLevelsMax, 0.0, 1.0);
    p.contrast = clamp(mat.videoBumpContrast, 0.0, 4.0);
    p.heightOffset = clamp(mat.videoBumpHeightOffset, -1.0, 1.0);
    p.strength = clamp(mat.videoBumpStrength, 0.0, 4.0);
    p.worldHeightScale = clamp(mat.videoBumpWorldHeightScale, -100.0, 100.0);
    p.spatialScale = clamp(mat.videoBumpSpatialScale, 0.1, 1000.0);
    p.invSpatialScale = 1.0 / p.spatialScale;
    // Same enable gate as the material controls: no relief when the toggle is
    // off, the strength is zero or the signed world scale is zero.
    p.enabled = mat.videoBumpEnabled && p.strength > 0.0 &&
               abs(p.worldHeightScale) > 1e-6;
    return p;
}

// One scalar height input from an Albedo sample. Albedo is linear-space RGBA,
// the same values the material colour uses.
float videoBumpExtract(vec3 albedo, int mode) {
    if (mode == BUMP_EXTRACT_RED) return albedo.r;
    if (mode == BUMP_EXTRACT_GREEN) return albedo.g;
    if (mode == BUMP_EXTRACT_BLUE) return albedo.b;
    if (mode == BUMP_EXTRACT_MAX_RGB) return max(max(albedo.r, albedo.g), albedo.b);
    if (mode == BUMP_EXTRACT_MIN_RGB) return min(min(albedo.r, albedo.g), albedo.b);
    if (mode == BUMP_EXTRACT_SATURATION) {
        // HSV saturation: chroma / max channel. Black maps to 0, grey to 0,
        // a fully saturated channel to 1.
        const float hi = max(max(albedo.r, albedo.g), albedo.b);
        const float lo = min(min(albedo.r, albedo.g), albedo.b);
        return hi > 1e-5 ? (hi - lo) / hi : 0.0;
    }
    // Rec. 709 luminance of linear RGB.
    return dot(clamp(albedo, 0.0, 1.0), vec3(0.2126, 0.7152, 0.0722));
}

// Selected height transformation. All functions map the [0,1] extracted value
// to [0,1]; the contrast stage below is independent of this selection. The
// Contrast function is a pass-through so the shared contrast multiplier is
// applied exactly once for every transform.
float videoBumpTransformValue(float v, in VideoBumpParams params) {
    if (params.transform == BUMP_TRANSFORM_POWER) {
        return pow(clamp(v, 0.0, 1.0), params.power);
    }
    if (params.transform == BUMP_TRANSFORM_SMOOTHSTEP) {
        const float d = params.edge1 - params.edge0;
        if (abs(d) < 1e-5) return v >= params.edge1 ? 1.0 : 0.0;
        const float t = clamp((v - params.edge0) / d, 0.0, 1.0);
        return t * t * (3.0 - 2.0 * t);
    }
    if (params.transform == BUMP_TRANSFORM_THRESHOLD) {
        return v >= params.threshold ? 1.0 : 0.0;
    }
    if (params.transform == BUMP_TRANSFORM_LEVELS) {
        const float d = params.levelsMax - params.levelsMin;
        if (abs(d) < 1e-5) return v >= params.levelsMax ? 1.0 : 0.0;
        return clamp((v - params.levelsMin) / d, 0.0, 1.0);
    }
    // Linear and the Contrast pass-through.
    return clamp(v, 0.0, 1.0);
}

// Independent contrast stage around the extraction midpoint. This must stay
// separate from bump strength and world height scale: it reshapes the height
// distribution, while those control the relief amplitude.
float videoBumpContrastValue(float v, in VideoBumpParams params) {
    return clamp((v - 0.5) * params.contrast + 0.5, 0.0, 1.0);
}

// Final scalar height field in world units (metres):
// extraction -> transformation -> contrast -> baseline -> strength -> signed
// world height scale. Albedo is the only input.
float videoBumpHeightFromAlbedo(vec3 albedo, in VideoBumpParams params) {
    float v = videoBumpExtract(albedo, params.extraction);
    v = videoBumpTransformValue(v, params);
    v = videoBumpContrastValue(v, params);
    v += params.heightOffset;
    v *= params.strength;
    v *= params.worldHeightScale;
    return v;
}

// World-space projection UV for the bump pattern. `invSpatialScale` is the
// precomputed 1 / Spatial Scale (metres per Albedo repeat), independent of the
// per-vertex colour UV scale, so the relief pattern stays anchored in world
// space and is resolution-independent.
vec2 videoBumpProjectedUV(int axis, vec3 p, vec3 geomN, float invSpatialScale) {
    return textureMappingUV(axis, p, geomN, vec2(invSpatialScale));
}

// Dominant triplanar projection axis of a geometric normal. The triplanar
// weight pipeline (threshold shift, exponent, normalization) preserves the
// component order, so the axis selection reduces to the largest |component|:
// the displaced-SDF march never needs the per-sample pow/normalize weight
// computation. Tie order matches dominantMappingUV (X, then Y).
int videoBumpDominantAxis(vec3 geomN) {
    const vec3 a = abs(geomN);
    if (a.x >= a.y && a.x >= a.z) return TEXTURE_AXIS_X;
    if (a.y >= a.z) return TEXTURE_AXIS_Y;
    return TEXTURE_AXIS_Z;
}

// One projected height sample with an explicit albedo LOD: the single Albedo
// fetch per march step (the displaced-SDF surface and its tangent-plane normal
// share this same field).
float videoBumpSampleProjectedLod(sampler2DArray albedoArray, int slot, int axis,
                                  vec3 p, vec3 geomN, in VideoBumpParams params,
                                  float albedoLod) {
    const vec2 uv = videoBumpProjectedUV(axis, p, geomN, params.invSpatialScale);
    const vec3 albedo = textureLod(albedoArray, vec3(uv, float(slot)), albedoLod).rgb;
    return videoBumpHeightFromAlbedo(albedo, params);
}

#endif // VIDEO_BUMP_GLSL
