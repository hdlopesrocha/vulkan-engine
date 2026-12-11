#version 450

// Video layer fragment shader: samples the material's slot of the dedicated
// video texture array and writes the layer color together with the material's
// blend mode. The post-process composite (Solid -> Water -> Video) decodes the
// alpha channel and applies the blend mode against the composed scene color.
//
// Vertex stage: SolidRendererNoTess.vert (same varyings/interpolants as the
// solid layer, no tessellation because video geometry is not displaced).
//
// Albedo (the current video frame) is the only original texture input. Its
// color is preserved for the material appearance; the additional surface relief
// is generated exclusively from Albedo by the albedo-derived bump/carving block
// below. Every extraction mode, transformation, contrast, offset, strength and
// world scale is a packed Material parameter edited in the Video Textures
// widget (MaterialProperties::videoBump -> Material SSBO).
//
// The second array (videoDerivedArray) is still sampled for its roughness
// channel; its normal/height channels are no longer used as a normal source.
// The bump height field is the sole source of additional normal variation.

#include "../../includes/SceneBindings.glsl"
#include "../../includes/Locations.glsl"
#include "../../includes/TextureMapping.glsl"

layout(location = VARY_UV) in vec2 fragUV;
layout(location = VARY_NORMAL) in vec3 fragNormal;
layout(location = VARY_POSWORLD) in vec3 fragPosWorld;
layout(location = VARY_BRUSHPATCH) flat in ivec3 fragTexIndices;
layout(location = VARY_TEXTURETYPE) flat in ivec3 fragTextureTypes;

layout(set = 1, binding = 0) uniform sampler2DArray videoArray;
// Packed per-frame derived maps (RG normal XY, B bump, A roughness). Only the
// roughness channel feeds the lighting now.
layout(set = 1, binding = 1) uniform sampler2DArray videoDerivedArray;

layout(location = 0) out vec4 outColor;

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

float videoBumpSampleProjected(sampler2DArray albedoArray, int slot, int axis,
                               vec3 p, vec3 geomN, float spatialScale,
                               MaterialNamed mat) {
    const vec2 uv = videoBumpProjectedUV(axis, p, geomN, spatialScale);
    const vec3 albedo = textureLod(albedoArray, vec3(uv, float(slot)), 0.0).rgb;
    return videoBumpHeightFromAlbedo(albedo, mat);
}

// Height field at an arbitrary world position using the material's coordinate
// technique. Triplanar (and Custom, which falls back to the world-space
// projections to stay metric) blends the three projection fields with the
// geometric-normal weights; the same weights are used for every finite-
// difference sample, so the derivative is that of the blended height field.
float videoBumpHeightField(sampler2DArray albedoArray, int slot, int mode,
                           vec3 p, vec3 geomN, vec3 triWeights,
                           MaterialNamed mat) {
    const float spatialScale = mat.videoBumpSpatialScale;
    if (mode == TEXTURE_MAPPING_PROJECTION_X) {
        return videoBumpSampleProjected(albedoArray, slot, TEXTURE_AXIS_X,
                                        p, geomN, spatialScale, mat);
    }
    if (mode == TEXTURE_MAPPING_PROJECTION_Y) {
        return videoBumpSampleProjected(albedoArray, slot, TEXTURE_AXIS_Y,
                                        p, geomN, spatialScale, mat);
    }
    if (mode == TEXTURE_MAPPING_PROJECTION_Z) {
        return videoBumpSampleProjected(albedoArray, slot, TEXTURE_AXIS_Z,
                                        p, geomN, spatialScale, mat);
    }
    if (mode == TEXTURE_MAPPING_ANGULAR) {
        const vec2 uv = videoBumpAngularUV(mat, p, spatialScale);
        const vec3 albedo = textureLod(albedoArray, vec3(uv, float(slot)), 0.0).rgb;
        return videoBumpHeightFromAlbedo(albedo, mat);
    }
    const float hx = videoBumpSampleProjected(albedoArray, slot, TEXTURE_AXIS_X,
                                              p, geomN, spatialScale, mat);
    const float hy = videoBumpSampleProjected(albedoArray, slot, TEXTURE_AXIS_Y,
                                              p, geomN, spatialScale, mat);
    const float hz = videoBumpSampleProjected(albedoArray, slot, TEXTURE_AXIS_Z,
                                              p, geomN, spatialScale, mat);
    return hx * triWeights.x + hy * triWeights.y + hz * triWeights.z;
}

void main() {
    const int brushIndex = fragTexIndices.x;
    const MaterialNamed mat = materialNamed(materials[brushIndex]);
    // The video slot comes from the per-brush image map when the brush is a
    // Video source; otherwise fall back to the material's textureIndex (-1 keeps
    // the one-material-per-layer behaviour, material index == slot).
    const int slot = brushIsVideo(brushIndex)
        ? brushVideoSlot(brushIndex)
        : (mat.textureIndex >= 0 ? mat.textureIndex : brushIndex);

    // Same coordinate techniques as the solid layer (Triplanar, Projection
    // X/Y/Z, Angular, Custom UV), selected per vertex like the solid path. The
    // albedo colour keeps the material's colour mapping unchanged.
    vec2 uvX, uvY, uvZ;
    vec3 weights;
    computeMaterialUVs(fragTextureTypes.x, brushIndex, fragPosWorld, normalize(fragNormal), fragUV,
                       ubo.triplanarThreshold, ubo.triplanarExponent,
                       uvX, uvY, uvZ, weights);
    const vec2 uv = dominantMappingUV(weights, uvX, uvY, uvZ);

    // The conversion compute shader stores linear-space RGBA8, matching the
    // albedo arrays and the linear scene color the composite blends against.
    const vec3 albedo = texture(videoArray, vec3(uv, float(slot))).rgb;

    // Roughness only: the derived normal/height channels are superseded by the
    // albedo-derived height field below.
    const float roughness = clamp(
        textureLod(videoDerivedArray, vec3(uv, float(slot)), 0.0).a, 0.0, 1.0);

    const vec3 geomN = normalize(fragNormal);
    vec3 shadingN = geomN;
    // Existing subtle height modulation of the ambient term, now driven by the
    // final Albedo-derived height field (so Height Offset remains visible even
    // though a constant baseline cannot change the derivatives/normal).
    float heightTerm = 1.0;

    // Master switch: when disabled, or the relief is zero, keep the original
    // geometric normal and skip every bump sample.
    if (mat.videoBumpEnabled && clamp(mat.videoBumpStrength, 0.0, 4.0) > 0.0 &&
        abs(clamp(mat.videoBumpWorldHeightScale, -100.0, 100.0)) > 1e-6) {
        // Orthonormal world-space surface frame. It is built from the geometric
        // normal rather than screen-space UV derivatives, so the bump pattern is
        // stable while the camera moves and free of projection seams. Any
        // tangent-plane basis reconstructs the same world normal from the
        // directional derivatives.
        const vec3 axis = abs(geomN.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        const vec3 tangent = normalize(cross(axis, geomN));
        const vec3 bitangent = cross(geomN, tangent);

        // World-space central-difference step: a fixed fraction of the pattern
        // feature size, so derivatives stay consistent across spatial scales.
        // 10% spans the broad relief of a video frame instead of amplifying
        // per-texel noise into near-vertical normals at large height scales.
        const float eps = clamp(mat.videoBumpSpatialScale, 0.1, 1000.0) * 0.10;
        // `weights` already holds the triplanar weights from
        // computeMaterialUVs; only the Custom fallback needs the world-space
        // triplanar blend and has to compute them.
        const vec3 triWeights = fragTextureTypes.x == TEXTURE_MAPPING_CUSTOM
            ? computeMappingTriplanarWeights(geomN, ubo.triplanarThreshold, ubo.triplanarExponent)
            : weights;

        const float hTp = videoBumpHeightField(videoArray, slot, fragTextureTypes.x,
                                               fragPosWorld + tangent * eps,
                                               geomN, triWeights, mat);
        const float hTm = videoBumpHeightField(videoArray, slot, fragTextureTypes.x,
                                               fragPosWorld - tangent * eps,
                                               geomN, triWeights, mat);
        const float hBp = videoBumpHeightField(videoArray, slot, fragTextureTypes.x,
                                               fragPosWorld + bitangent * eps,
                                               geomN, triWeights, mat);
        const float hBm = videoBumpHeightField(videoArray, slot, fragTextureTypes.x,
                                               fragPosWorld - bitangent * eps,
                                               geomN, triWeights, mat);
        const float dHdu = (hTp - hTm) / (2.0 * eps);
        const float dHdv = (hBp - hBm) / (2.0 * eps);

        // Normalized height at the fragment (offset/strength included) for the
        // ambient term. The mean of the four central-difference taps reuses the
        // neighbour samples already fetched: their first-order terms cancel, so
        // it estimates the centre height without a fifth height-field fetch.
        // The sign cancels too, so raised and carved relief shade symmetrically
        // while Height Offset shifts the baseline.
        const float hCenter = 0.25 * (hTp + hTm + hBp + hBm);
        const float normalizedHeight = hCenter /
            (clamp(mat.videoBumpWorldHeightScale, -100.0, 100.0) *
             clamp(mat.videoBumpStrength, 0.0, 4.0));
        heightTerm = mix(0.85, 1.0, clamp(normalizedHeight, 0.0, 1.0));

        // World-space equivalent of normalize(-dH/du, -dH/dv, 1): positive
        // heights raise along geomN, negative world scale carves.
        shadingN = normalize(geomN - tangent * dHdu - bitangent * dHdv);
    }

    // Default material lighting (the material only overrides these if the user
    // edits them in the Textures panel). The reconstructed world normal feeds
    // every normal-dependent term.
    const vec3 toLight = normalize(-ubo.lightDirection);
    const float ndl = max(dot(shadingN, toLight), 0.0);
    const vec3 viewDir = normalize(ubo.viewPosition - fragPosWorld);
    const vec3 halfDir = normalize(toLight + viewDir);
    const float specPower = mix(max(mat.shininess, 1.0), 1.0, roughness * mat.roughnessFactor);
    const float specular = pow(max(dot(shadingN, halfDir), 0.0), specPower) * mat.specularStrength;
    const vec3 lit = albedo * (mat.ambientFactor * heightTerm + ubo.lightColor * ndl) +
                     ubo.lightColor * specular;

    // Alpha encodes the blend mode: (mode + 1) / 32, 0 means "no video" (the
    // attachment is cleared to 0 and untouched pixels stay transparent to the
    // composite).
    outColor = vec4(lit, (float(mat.blendMode) + 1.0) / 32.0);
}
