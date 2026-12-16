
#include "../../types/MaterialNamed.glsl"
#include "../TextureMapping.glsl"
// Tessellation displacement function
vec3 applyDisplacement(vec3 localPos, vec3 localNormal, vec3 worldPos, vec3 worldNormal, vec2 uv, ivec3 texIndices, ivec3 texTypes, vec3 weights) {
    // Use the same canonical surface mapping as the shading pass; the
    // per-vertex Triplanar path switches to one coherent mapped UV, while
    // explicit projection/angular/custom vertices keep their own mapping.
    surfaceMappingPrepare(worldPos, worldNormal);
    const bool mappedHit = surfaceMappingActive();

    MaterialNamed matX = materialNamed(materials[brushBaseIndex(texIndices.x)]);
    MaterialNamed matY = materialNamed(materials[brushBaseIndex(texIndices.y)]);
    MaterialNamed matZ = materialNamed(materials[brushBaseIndex(texIndices.z)]);

    // Sample per-material heights (default to neutral 0.5 when a material has mapping disabled)
    float h0 = 0.5;
    float h1 = 0.5;
    float h2 = 0.5;

    // Compute triplanar blend weights once for all three materials (same worldNormal)
    vec3 triplanarWeights = computeTriplanarWeights(worldNormal);

    // Material 0. Triplanar materials keep the world-space triplanar fetch;
    // every other mapping mode samples at the UV of its dominant axis.
    if (matX.mappingEnabled) {
        if (mappingUsesTriplanar(texTypes.x) && !mappedHit) {
            h0 = sampleHeightTriplanarW(worldPos, worldNormal, triplanarWeights, texIndices.x, uv);
        } else {
            vec2 uvX, uvY, uvZ;
            vec3 mappingWeights;
            computeMaterialUVs(texTypes.x, texIndices.x, worldPos, worldNormal, uv, ubo.triplanarThreshold, ubo.triplanarExponent, uvX, uvY, uvZ, mappingWeights);
            h0 = sampleHeight(dominantMappingUV(mappingWeights, uvX, uvY, uvZ), texIndices.x);
        }
    }
    // Material 1
    if (matY.mappingEnabled) {
        if (mappingUsesTriplanar(texTypes.y) && !mappedHit) {
            h1 = sampleHeightTriplanarW(worldPos, worldNormal, triplanarWeights, texIndices.y, uv);
        } else {
            vec2 uvX, uvY, uvZ;
            vec3 mappingWeights;
            computeMaterialUVs(texTypes.y, texIndices.y, worldPos, worldNormal, uv, ubo.triplanarThreshold, ubo.triplanarExponent, uvX, uvY, uvZ, mappingWeights);
            h1 = sampleHeight(dominantMappingUV(mappingWeights, uvX, uvY, uvZ), texIndices.y);
        }
    }
    // Material 2
    if (matZ.mappingEnabled) {
        if (mappingUsesTriplanar(texTypes.z) && !mappedHit) {
            h2 = sampleHeightTriplanarW(worldPos, worldNormal, triplanarWeights, texIndices.z, uv);
        } else {
            vec2 uvX, uvY, uvZ;
            vec3 mappingWeights;
            computeMaterialUVs(texTypes.z, texIndices.z, worldPos, worldNormal, uv, ubo.triplanarThreshold, ubo.triplanarExponent, uvX, uvY, uvZ, mappingWeights);
            h2 = sampleHeight(dominantMappingUV(mappingWeights, uvX, uvY, uvZ), texIndices.z);
        }
    }

    // Blend heights and per-material height scales
    float h = h0 * weights.x + h1 * weights.y + h2 * weights.z;
    float scale = matX.tessHeightScale * weights.x +
                  matY.tessHeightScale * weights.y +
                  matZ.tessHeightScale * weights.z;

    // Convert to signed displacement centered at 0.5 and apply scale
    float displacement = (h - 0.5) * scale;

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
    MaterialNamed mat = materialNamed(materials[brushBaseIndex(texIndex)]);
    if (!mat.mappingEnabled) return 0.0;

    float h = 0.5;
    if (mappingUsesTriplanar(texType)) {
        bool mapped = false;
        if (ubo.mappingFlags.x != 0u) {
            SurfaceMappingResult sm = surfaceMappingEvaluatePoint(worldPos, worldNormal);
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
    return (h - 0.5) * mat.tessHeightScale;
}