#ifndef VIDEO_BUMP_GLSL
#define VIDEO_BUMP_GLSL

// Albedo-derived video bump/carving height field. Every video shape is an
// analytic SDF whose surface is offset by this field; the SDF ray march
// intersects that displaced surface and reconstructs the shading normal from
// the field's spatial derivatives.
//
// Requires SceneBindings.glsl and TextureMapping.glsl to be included first:
// these helpers read materials[] / materialNamed(), ubo, the mapping enums and
// textureMappingUV(). The caller declares `videoArray` at its own set/binding
// before including this file; all samples use explicit LODs.

// ── Albedo-derived bump / carving ─────────────────────────────────────────
// Ids mirror VideoBumpExtractionMode / VideoBumpTransform in types/.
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
float videoBumpTransformValue(float v, MaterialNamed mat) {
    const int transform = mat.videoBumpTransform;
    if (transform == BUMP_TRANSFORM_POWER) {
        return pow(clamp(v, 0.0, 1.0), clamp(mat.videoBumpPower, 0.1, 8.0));
    }
    if (transform == BUMP_TRANSFORM_SMOOTHSTEP) {
        const float e0 = clamp(mat.videoBumpSmoothstepEdge0, 0.0, 1.0);
        const float e1 = clamp(mat.videoBumpSmoothstepEdge1, 0.0, 1.0);
        const float d = e1 - e0;
        if (abs(d) < 1e-5) return v >= e1 ? 1.0 : 0.0;
        const float t = clamp((v - e0) / d, 0.0, 1.0);
        return t * t * (3.0 - 2.0 * t);
    }
    if (transform == BUMP_TRANSFORM_THRESHOLD) {
        return v >= clamp(mat.videoBumpThreshold, 0.0, 1.0) ? 1.0 : 0.0;
    }
    if (transform == BUMP_TRANSFORM_LEVELS) {
        const float lo = clamp(mat.videoBumpLevelsMin, 0.0, 1.0);
        const float hi = clamp(mat.videoBumpLevelsMax, 0.0, 1.0);
        const float d = hi - lo;
        if (abs(d) < 1e-5) return v >= hi ? 1.0 : 0.0;
        return clamp((v - lo) / d, 0.0, 1.0);
    }
    // Linear and the Contrast pass-through.
    return clamp(v, 0.0, 1.0);
}

// Independent contrast stage around the extraction midpoint. This must stay
// separate from bump strength and world height scale: it reshapes the height
// distribution, while those control the relief amplitude.
float videoBumpContrastValue(float v, MaterialNamed mat) {
    const float contrast = clamp(mat.videoBumpContrast, 0.0, 4.0);
    return clamp((v - 0.5) * contrast + 0.5, 0.0, 1.0);
}

// Final scalar height field in world units (metres):
// extraction -> transformation -> contrast -> baseline -> strength -> signed
// world height scale. Albedo is the only input.
float videoBumpHeightFromAlbedo(vec3 albedo, MaterialNamed mat) {
    float v = videoBumpExtract(albedo, mat.videoBumpExtraction);
    v = videoBumpTransformValue(v, mat);
    v = videoBumpContrastValue(v, mat);
    v += clamp(mat.videoBumpHeightOffset, -1.0, 1.0);
    v *= clamp(mat.videoBumpStrength, 0.0, 4.0);
    v *= clamp(mat.videoBumpWorldHeightScale, -100.0, 100.0);
    return v;
}

// World-space projection UV for the bump pattern. The spatial scale is metres
// per Albedo repeat, independent of the per-vertex colour UV scale, so the
// relief pattern stays anchored in world space and is resolution-independent.
vec2 videoBumpProjectedUV(int axis, vec3 p, vec3 geomN, float spatialScale) {
    const float invScale = 1.0 / clamp(spatialScale, 0.1, 1000.0);
    return textureMappingUV(axis, p, geomN, vec2(invScale));
}

// Angular bump UV: arc length around the material sphere sets the world-space
// tiling, so the same spatial scale produces the same feature size.
vec2 videoBumpAngularUV(MaterialNamed mat, vec3 p, float spatialScale) {
    const vec3 d = p - mat.mappingOrigin.xyz;
    const float radius = mat.mappingOrigin.w > 0.0 ? mat.mappingOrigin.w : max(length(d), 1.0);
    const float tiling = 6.28318530718 * max(radius, 1e-4) /
                         clamp(spatialScale, 0.1, 1000.0);
    return textureMappingAngularUVTiled(mat, p, tiling);
}

float videoBumpSampleProjectedLod(sampler2DArray albedoArray, int slot, int axis,
                                  vec3 p, vec3 geomN, float spatialScale,
                                  MaterialNamed mat, float albedoLod) {
    const vec2 uv = videoBumpProjectedUV(axis, p, geomN, spatialScale);
    const vec3 albedo = textureLod(albedoArray, vec3(uv, float(slot)), albedoLod).rgb;
    return videoBumpHeightFromAlbedo(albedo, mat);
}

// Dominant triplanar axis for the colour mapping (ties: X, then Y). The
// raymarch uses one projection so its per-step cost stays one Albedo fetch.
int videoBumpDominantAxis(vec3 triWeights) {
    if (triWeights.x >= triWeights.y && triWeights.x >= triWeights.z) {
        return TEXTURE_AXIS_X;
    }
    if (triWeights.y >= triWeights.z) return TEXTURE_AXIS_Y;
    return TEXTURE_AXIS_Z;
}

// Height field evaluated for the raymarch. Triplanar/Custom use the dominant
// world projection (one fetch per march step); the single-projection and
// angular modes use their own mapping. The ray-marched surface and the
// reconstructed shading normal therefore share the same height field.
float videoBumpHeightForRayLod(sampler2DArray albedoArray, int slot, int mode,
                               int dominantAxis, vec3 p, vec3 geomN,
                               MaterialNamed mat, float albedoLod) {
    const float spatialScale = mat.videoBumpSpatialScale;
    if (mode == TEXTURE_MAPPING_PROJECTION_X) {
        return videoBumpSampleProjectedLod(albedoArray, slot, TEXTURE_AXIS_X,
                                           p, geomN, spatialScale, mat, albedoLod);
    }
    if (mode == TEXTURE_MAPPING_PROJECTION_Y) {
        return videoBumpSampleProjectedLod(albedoArray, slot, TEXTURE_AXIS_Y,
                                           p, geomN, spatialScale, mat, albedoLod);
    }
    if (mode == TEXTURE_MAPPING_PROJECTION_Z) {
        return videoBumpSampleProjectedLod(albedoArray, slot, TEXTURE_AXIS_Z,
                                           p, geomN, spatialScale, mat, albedoLod);
    }
    if (mode == TEXTURE_MAPPING_ANGULAR) {
        const vec2 uv = videoBumpAngularUV(mat, p, spatialScale);
        const vec3 albedo = textureLod(albedoArray, vec3(uv, float(slot)), albedoLod).rgb;
        return videoBumpHeightFromAlbedo(albedo, mat);
    }
    return videoBumpSampleProjectedLod(albedoArray, slot, dominantAxis,
                                       p, geomN, spatialScale, mat, albedoLod);
}

#endif // VIDEO_BUMP_GLSL
