
#include "../../types/MaterialNamed.glsl"
#include "../TextureMapping.glsl"
#if !defined(OCTREE_NO_PROCEDURAL_SDF) && !defined(OCTREE_PROCEDURAL_GEOMETRY_ONLY)
// Raster tessellation and full procedural variants evaluate the live 3D SDF
// displacement; flat and geometry-only march variants keep the texture-array
// height path and exclude the procedural include.
#include "../procedural/ProceduralMaterialScene.glsl"
#define SOLID_PROCEDURAL_DISPLACEMENT 1
#endif
// Height fetch for one corner material: its own Triplanar-mode surface
// mapping result when valid, otherwise the raw per-vertex technique
// projection (Triplanar or explicit projection/angular/custom).
float displacementCornerHeight(int texIndex, int texType, vec3 worldPos,
                               vec3 worldNormal, vec2 uvScale) {
    if (mappingUsesTriplanar(texType)) {
        const uint mode = surfaceMappingModeForMaterial(texIndex);
        if (surfaceMappingModeSelected(mode)) {
            const SurfaceMappingResult sm = surfaceMappingGetForMode(mode);
            if (sm.valid > 0.5)
                return sampleHeight(sm.uv * uvScale, texIndex);
        }
        return sampleHeightTriplanarW(worldPos, worldNormal,
                                      computeTriplanarWeights(worldNormal),
                                      texIndex, uvScale);
    }
    vec2 uvX, uvY, uvZ;
    vec3 mappingWeights;
    computeMaterialUVs(texType, texIndex, worldPos, worldNormal, uvScale,
                       ubo.triplanarThreshold, ubo.triplanarExponent,
                       uvX, uvY, uvZ, mappingWeights);
    return sampleHeight(dominantMappingUV(mappingWeights, uvX, uvY, uvZ),
                        texIndex);
}

// Legacy Angular height displacement is faded out near its spherical poles
// using the same cap/weight as the raymarcher so raster/TES and SDF geometry
// agree and the pole singularity cannot inject unbounded displacement.
float displacementAngularHeight(int texIndex, int texType, vec3 worldPos,
                                float h) {
    if (!mappingUsesAngular(texType)) return h;
    MaterialNamed m = materialNamed(materials[brushBaseIndex(texIndex)]);
    vec3 d = worldPos - m.mappingOrigin.xyz;
    float r = length(d);
    float pw = (r > 1.0e-5)
        ? smoothstep(TEXTURE_ANGULAR_POLE_S0, TEXTURE_ANGULAR_POLE_S1,
                     length(d.xz) / r)
        : 0.0;
    return mix(0.5, h, pw);
}

// Tessellation displacement function
vec3 applyDisplacement(vec3 localPos, vec3 localNormal, vec3 worldPos, vec3 worldNormal, vec2 uv, ivec3 texIndices, ivec3 texTypes, vec3 weights) {
    // Use the same canonical surface mapping cache as the shading pass; each
    // corner resolves its own material's mapping mode, and explicit
    // projection/angular/custom vertices keep their own mapping.
    uint mappingMask = 1u << surfaceMappingModeForMaterial(texIndices.x);
    mappingMask |= 1u << surfaceMappingModeForMaterial(texIndices.y);
    mappingMask |= 1u << surfaceMappingModeForMaterial(texIndices.z);
    surfaceMappingPrepare(worldPos, worldNormal, mappingMask);

    MaterialNamed matX = materialNamed(materials[brushBaseIndex(texIndices.x)]);
    MaterialNamed matY = materialNamed(materials[brushBaseIndex(texIndices.y)]);
    MaterialNamed matZ = materialNamed(materials[brushBaseIndex(texIndices.z)]);

    // Sample per-material heights (default to neutral 0.5 when a material has mapping disabled)
    float h0 = 0.5;
    float h1 = 0.5;
    float h2 = 0.5;
    if (matX.mappingEnabled)
        h0 = displacementAngularHeight(
            texIndices.x, texTypes.x, worldPos,
            displacementCornerHeight(texIndices.x, texTypes.x, worldPos,
                                     worldNormal, uv));
    if (matY.mappingEnabled)
        h1 = displacementAngularHeight(
            texIndices.y, texTypes.y, worldPos,
            displacementCornerHeight(texIndices.y, texTypes.y, worldPos,
                                     worldNormal, uv));
    if (matZ.mappingEnabled)
        h2 = displacementAngularHeight(
            texIndices.z, texTypes.z, worldPos,
            displacementCornerHeight(texIndices.z, texTypes.z, worldPos,
                                     worldNormal, uv));

    // Blend heights and per-material height scales. Procedural brushes use
    // the live 3D SDF field at the undisplaced world position instead of the
    // baked 2D height array so the raster TES matches the ray-marched field.
    float displacement;
#ifdef SOLID_PROCEDURAL_DISPLACEMENT
    const bool proc0 = proc3BrushEnabled(texIndices.x);
    const bool proc1 = proc3BrushEnabled(texIndices.y);
    const bool proc2 = proc3BrushEnabled(texIndices.z);
    if (proc0 || proc1 || proc2) {
        const float d0 = proc0 ? proc3DisplacementMeters(texIndices.x, worldPos, uv, 1.0)
                               : (h0 - 0.5) * matX.tessHeightScale;
        const float d1 = proc1 ? proc3DisplacementMeters(texIndices.y, worldPos, uv, 1.0)
                               : (h1 - 0.5) * matY.tessHeightScale;
        const float d2 = proc2 ? proc3DisplacementMeters(texIndices.z, worldPos, uv, 1.0)
                               : (h2 - 0.5) * matZ.tessHeightScale;
        displacement = d0 * weights.x + d1 * weights.y + d2 * weights.z;
    } else
#endif
    {
        const float h = h0 * weights.x + h1 * weights.y + h2 * weights.z;
        const float scale = matX.tessHeightScale * weights.x +
                            matY.tessHeightScale * weights.y +
                            matZ.tessHeightScale * weights.z;
        // Convert to signed displacement centered at 0.5 and apply scale
        displacement = (h - 0.5) * scale;
    }

    // Move local position along the local-space worldNormal
    return localPos + localNormal * displacement;
}

// Signed world-space displacement of ONE material at `worldPos` along
// `worldNormal`, matching the per-corner term applyDisplacement() blends.
// Explicit-LOD height fetches make this safe inside the octree raymarch's
// non-uniform march loop. Returns 0 when the material has mapping disabled.
// Requires: materials[] / materialNamed() (SceneBindings.glsl), Common.glsl
// (computeTriplanarWeights + sampleHeight*Lod) and TextureMapping.glsl.
float materialDisplacementLod(int texIndex, int texType, vec2 uv,
                              vec3 worldPos, vec3 worldNormal) {
    // Procedural brushes are evaluated directly from their 3D SDF field (the
    // displacement master switch is handled in the caller / raymarch path).
#ifdef SOLID_PROCEDURAL_DISPLACEMENT
    if (proc3BrushEnabled(texIndex))
        return proc3DisplacementMeters(texIndex, worldPos, uv, 1.0);
#endif
    MaterialNamed mat = materialNamed(materials[brushBaseIndex(texIndex)]);
    if (!mat.mappingEnabled) return 0.0;

    float h = 0.5;
    if (mappingUsesTriplanar(texType)) {
        bool mapped = false;
        const uint mode = surfaceMappingModeForMaterial(texIndex);
        if (surfaceMappingModeSelected(mode)) {
            SurfaceMappingResult sm =
                surfaceMappingEvaluatePoint(worldPos, worldNormal, mode);
            if (sm.valid > 0.5) {
                h = sampleHeightLod(sm.uv * uv, texIndex, 0.0);
                mapped = true;
            }
        }
        if (!mapped) {
            vec3 triplanarWeights = computeTriplanarWeights(worldNormal);
            h = sampleHeightTriplanarWLod(worldPos, worldNormal, triplanarWeights,
                                          texIndex, uv, 0.0);
        }
    } else {
        vec2 uvX, uvY, uvZ;
        vec3 mappingWeights;
        computeMaterialUVs(texType, texIndex, worldPos, worldNormal, uv,
                           ubo.triplanarThreshold, ubo.triplanarExponent,
                           uvX, uvY, uvZ, mappingWeights);
        h = sampleHeightLod(dominantMappingUV(mappingWeights, uvX, uvY, uvZ),
                            texIndex, 0.0);
    }
    h = displacementAngularHeight(texIndex, texType, worldPos, h);
    return (h - 0.5) * mat.tessHeightScale;
}