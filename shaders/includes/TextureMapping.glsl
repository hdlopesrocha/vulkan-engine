#ifndef TEXTURE_MAPPING_GLSL
#define TEXTURE_MAPPING_GLSL

// Texture-coordinate mapping shared by the solid shading and displacement
// paths. The technique is a per-vertex value (Vertex::textureType, painted by
// the TexturePositionPainter) that mirrors TextureType in src/core/math/TextureType.hpp:
//   0 = triplanar, 1/2/3 = Projection X/Y/Z, 4 = Angular, 5 = Custom (UV).
//
// Requires the caller to have declared materials[] / materialMappingNamed()
// (SceneBindings.glsl) before including this file.

#include "../types/MaterialMappingNamed.glsl"
#include "SurfaceMapping.glsl"

// Mapping modes (keep in sync with TextureType in src/core/math/TextureType.hpp).
const int TEXTURE_MAPPING_TRIPLANAR = 0;
const int TEXTURE_MAPPING_PROJECTION_X = 1;
const int TEXTURE_MAPPING_PROJECTION_Y = 2;
const int TEXTURE_MAPPING_PROJECTION_Z = 3;
const int TEXTURE_MAPPING_ANGULAR = 4;
const int TEXTURE_MAPPING_CUSTOM = 5;

// Projection axis accepted by textureMappingUV().
const int TEXTURE_AXIS_X = 0;
const int TEXTURE_AXIS_Y = 1;
const int TEXTURE_AXIS_Z = 2;

// True when a per-vertex mode (Vertex::textureType) selects the weighted
// triplanar path.
bool mappingUsesTriplanar(in int mode) {
    return mode == TEXTURE_MAPPING_TRIPLANAR;
}

// Legacy Angular UV mapping is spherical coordinates around mappingOrigin. Its
// azimuth has a 1/r pole singularity at the +/-Y mapping poles; height-image
// displacement is faded to zero inside this sine-latitude cap. The same cap
// and derivative bound keep angular displacement safe to ray-march while the
// shading UVs keep using the original spherical mapping.
const float TEXTURE_ANGULAR_POLE_S0 = 0.04;
const float TEXTURE_ANGULAR_POLE_S1 = 0.18;

bool mappingUsesAngular(in int mode) {
    return mode == TEXTURE_MAPPING_ANGULAR;
}

// Shared angular derivative metadata: pole weight, UV gradient bound and the
// gradient bound of the pole weight itself. The longitude denominator is
// floored at the cap start so every value stays finite at the pole.
void textureMappingAngularDerivatives(in MaterialMappingNamed m, in vec3 pos,
                                      out float poleWeight, out float uvGrad,
                                      out float poleW) {
    const vec3 d = pos - m.mappingOrigin.xyz;
    const float r = length(d);
    const float rs = max(r, 1.0e-4);
    const float rho = length(d.xz);
    const float s = (r > 1.0e-5) ? rho / r : 0.0;
    poleWeight = smoothstep(TEXTURE_ANGULAR_POLE_S0,
                            TEXTURE_ANGULAR_POLE_S1, s);
    const float tiling = (m.mappingOrigin.w > 0.0)
        ? m.mappingOrigin.w * 0.01 : 1.0;
    const float rhoFloor = max(rs * TEXTURE_ANGULAR_POLE_S0, 1.0e-4);
    const float gu = tiling / (6.28318530718 * max(rho, rhoFloor));
    const float gv = tiling / (3.14159265359 * rs);
    uvGrad = length(vec2(gu, gv));
    // Conservative pole-fade derivative bound; finite at the pole and kept
    // positive everywhere for a branch-free upper bound.
    poleW = (1.5 / (TEXTURE_ANGULAR_POLE_S1 - TEXTURE_ANGULAR_POLE_S0)) / rs;
}

// World-ray distance to the Angular UV atan(d.z, d.x) branch cut
// (d.z = 0 with d.x <= 0). Returns 0 on the cut and 1e30 when the ray never
// reaches the negative half-plane.
float textureMappingAngularBranchCutDistance(in MaterialMappingNamed m, in vec3 pos,
                                              in vec3 dir) {
    const vec3 d = pos - m.mappingOrigin.xyz;
    if (abs(dir.z) > 1.0e-9) {
        float tCut = -d.z / dir.z;
        if (tCut >= 0.0 && pos.x + dir.x * tCut <= m.mappingOrigin.x)
            return tCut;
    } else if (abs(d.z) < 1.0e-5 && d.x <= 0.0) {
        return 0.0;
    }
    return 1.0e30;
}

// World-space projection UV for one axis. Same conventions as the legacy
// triplanar path (Triplanar.glsl): the geometric-normal sign selects the
// mirrored side so both sides of a surface read the texture right-side up, and
// `scale` (the per-vertex UV scale stored in Vertex::texCoord) scales the
// result. The scale is a per-vertex value chosen by the scene's
// TextureCoordPainter, not a material property.
vec2 textureMappingUV(in int axis, in vec3 pos, in vec3 geomN, in vec2 scale) {
    vec2 uv = vec2(0.0);
    if (axis == TEXTURE_AXIS_X) {
        uv = (geomN.x >= 0.0) ? vec2(-pos.z, -pos.y) : vec2(pos.z, -pos.y);
    } else if (axis == TEXTURE_AXIS_Y) {
        uv = (geomN.y >= 0.0) ? vec2(pos.x, pos.z) : vec2(pos.x, -pos.z);
    } else {
        uv = (geomN.z >= 0.0) ? vec2(pos.x, -pos.y) : vec2(-pos.x, -pos.y);
    }
    return uv * scale;
}

// Angular mode: spherical coordinates around the material's mapping origin with
// an explicit tiling. Callers that need world-unit control (the video bump
// path) pass the number of wraps directly; the volume radius version below
// keeps the legacy material tiling.
vec2 textureMappingAngularUVTiled(in MaterialMappingNamed m, in vec3 pos, in float tiling) {
    vec3 d = pos - m.mappingOrigin.xyz;
    float r = max(length(d), 1e-5);
    vec2 uv = vec2(0.5 + atan(d.z, d.x) / 6.28318530718,
                   acos(clamp(d.y / r, -1.0, 1.0)) / 3.14159265359);
    return uv * tiling;
}

// Angular mode: spherical coordinates around the material's mapping origin. The
// volume radius (mappingOrigin.w) sets the tiling; a zero radius falls back to a
// single wrap around the sphere so the UV never collapses to a single texel.
vec2 textureMappingAngularUV(in MaterialMappingNamed m, in vec3 pos) {
    float tiling = (m.mappingOrigin.w > 0.0) ? m.mappingOrigin.w * 0.01 : 1.0;
    return textureMappingAngularUVTiled(m, pos, tiling);
}

// Triplanar blend weights from the geometric normal, using the caller's
// dead-zone threshold and exponent. Same math as computeTriplanarWeights()
// in Common.glsl, parameterized so this include does not depend on the UBO.
vec3 computeMappingTriplanarWeights(in vec3 geomN, in float threshold, in float exponent) {
    vec3 w = abs(normalize(geomN));
    vec3 wt = max(vec3(0.0), w - vec3(threshold));
    float e = max(1.0, exponent);
    if (e > 1.0) wt = pow(wt, vec3(e));
    float sum = wt.x + wt.y + wt.z + 1e-6;
    return wt / sum;
}

// UV of the largest-weight projection (ties: X, then Y, matching the existing
// dominant-projection helpers). One-hot weights return their own slot.
vec2 dominantMappingUV(in vec3 weights, in vec2 uvX, in vec2 uvY, in vec2 uvZ) {
    float dx = step(weights.y, weights.x) * step(weights.z, weights.x);
    float dy = (1.0 - dx) * step(weights.z, weights.y);
    return uvX * dx + uvY * dy + uvZ * (1.0 - dx - dy);
}

// Per-corner UVs and blend weights for one vertex's texture-coordinate mode.
//   mode        - per-vertex TextureType (Vertex::textureType)
//   uvX/uvY/uvZ - projection UVs; unused slots are zero.
//   weights     - one-hot for single projections / Angular / Custom, and the
//                 geometric-normal triplanar weights for the Triplanar case.
// The whole selection lives in this one GPU switch (Triplanar included) so the
// coordinate technique is decided entirely on the GPU from Vertex::textureType.
// threshold/exponent are ubo.triplanarThreshold / ubo.triplanarExponent.
void computeMaterialUVs(in int mode, in int brushIndex, in vec3 pos, in vec3 geomN, in vec2 fragUV,
                        in float threshold, in float exponent,
                        out vec2 uvX, out vec2 uvY, out vec2 uvZ, out vec3 weights) {
    // Per-material surface-following mapping is resolved by the material-aware
    // callers (MaterialMixSample / displacement helpers) through the prepared
    // SurfaceMapping cache; this function returns the raw per-vertex technique
    // projection (which also remains the Triplanar fallback when a mapping
    // patch is missing or a material selects Triplanar).
    MaterialMappingNamed m = materialMappingNamed(materials[brushBaseIndex(brushIndex)]);
    uvX = vec2(0.0);
    uvY = vec2(0.0);
    uvZ = vec2(0.0);
    weights = vec3(1.0, 0.0, 0.0);

    switch (mode) {
        case TEXTURE_MAPPING_PROJECTION_X:
            uvX = textureMappingUV(TEXTURE_AXIS_X, pos, geomN, fragUV);
            break;
        case TEXTURE_MAPPING_PROJECTION_Y:
            uvY = textureMappingUV(TEXTURE_AXIS_Y, pos, geomN, fragUV);
            weights = vec3(0.0, 1.0, 0.0);
            break;
        case TEXTURE_MAPPING_PROJECTION_Z:
            uvZ = textureMappingUV(TEXTURE_AXIS_Z, pos, geomN, fragUV);
            weights = vec3(0.0, 0.0, 1.0);
            break;
        case TEXTURE_MAPPING_ANGULAR:
            uvX = textureMappingAngularUV(m, pos);
            break;
        case TEXTURE_MAPPING_CUSTOM:
            uvX = fragUV;
            break;
        case TEXTURE_MAPPING_TRIPLANAR:
        default:
            // Weighted X/Y/Z projections; unknown modes fall back here too.
            uvX = textureMappingUV(TEXTURE_AXIS_X, pos, geomN, fragUV);
            uvY = textureMappingUV(TEXTURE_AXIS_Y, pos, geomN, fragUV);
            uvZ = textureMappingUV(TEXTURE_AXIS_Z, pos, geomN, fragUV);
            weights = computeMappingTriplanarWeights(geomN, threshold, exponent);
            break;
    }
}

// Height sampling flips matching the legacy triplanar path; surface-mapped
// height/bump fetches pass their world-metre mapped UV through this helper so
// material invert flags apply consistently.
// Per-material mapping mode resolution lives in SurfaceMapping.glsl
// (surfaceMappingModeForMaterial) and the per-hit cache (surfaceMappingGetFor*).
vec2 mappingHeightUV(in vec2 uv, in int brushIndex) {
    MaterialMappingNamed m = materialMappingNamed(materials[brushBaseIndex(brushIndex)]);
    vec2 tc = uv;
    if (m.invertHeight) tc.y = 1.0 - tc.y;
    if (m.invertWidth) tc.x = 1.0 - tc.x;
    return tc;
}

#endif // TEXTURE_MAPPING_GLSL
