#ifndef MATERIAL_MIX_SAMPLE_GLSL
#define MATERIAL_MIX_SAMPLE_GLSL

#include "MaterialMixCore.glsl"

// Per-corner evaluation of the hierarchical material mix: resolves the brush's
// contributions once, then samples each contribution's albedo/normal and the
// dominant contribution's roughness/AO. The four-contribution cap is enforced
// by MaterialMixCore, so a legacy single material costs exactly one fetch per
// map and a fully mixed corner costs at most four.
struct CornerMix {
    vec3 albedo;
    vec3 normal;
    float roughness;
    float ao;
    float mappingEnabled;
    float foliageWeight;
    vec4 materialFlags;
    vec4 roughnessAOParams;
    vec4 specularParams;
    float reflectionStrength;
    // Debug: dominant contribution and the participating material groups.
    int dominantMaterial;
    int dominantGroup;
    int contributionCount;
    int groupCount;
    vec4 groupWeights;
    ivec4 groupIds;
    vec4 vegetation;   // x grass, y bush, z ground, w tree
    float canopy;
};

CornerMix evaluateCornerMix(int brush, vec2 uvX, vec2 uvY, vec2 uvZ, vec3 mw,
                            bool triplanar, vec3 pos, vec3 geomN,
                            vec3 surfaceN, bool sampleNormal) {
    CornerMix result;
    result.albedo = vec3(0.0);
    result.normal = normalize(surfaceN);
    result.roughness = 0.0;
    result.ao = 0.0;
    result.mappingEnabled = 0.0;
    result.foliageWeight = 0.0;
    result.materialFlags = vec4(0.0);
    result.roughnessAOParams = vec4(0.0);
    result.specularParams = vec4(0.0);
    result.reflectionStrength = 0.0;
    result.dominantMaterial = brush;
    result.dominantGroup = -1;
    result.contributionCount = 0;
    result.groupCount = 0;
    result.groupWeights = vec4(0.0);
    result.groupIds = ivec4(-1);
    result.vegetation = vec4(0.0);
    result.canopy = 0.0;

    const MaterialMixResult mix = mixEvaluateBrush(brush, pos, geomN, pos.y);
    result.contributionCount = mix.count;

    // Non-triplanar normals use the screen-space TBN established by the
    // existing shading path; triplanar normals use the shared projection basis.
    vec3 T = vec3(0.0);
    vec3 B = vec3(0.0);
    if (sampleNormal && !triplanar) {
        T = normalize(dFdx(pos));
        B = normalize(cross(surfaceN, T));
        T = normalize(cross(B, surfaceN));
    }

    vec3 normalAccum = vec3(0.0);
    float dominantWeight = -1.0;
    int dominantMaterial = brush;
    // Find the dominant contribution first: normal maps are only sampled for
    // contributions carrying a meaningful share, which keeps the mixed path at
    // ~2 normal fetches while albedo still blends all four variations.
    for (int i = 0; i < mix.count; ++i) {
        if (mix.contributions[i].weight > dominantWeight)
            dominantWeight = mix.contributions[i].weight;
    }
    const float normalCutoff = max(dominantWeight * 0.35, 0.02);

    for (int i = 0; i < mix.count; ++i) {
        const MixContribution c = mix.contributions[i];
        const int m = c.material;
        const float s = c.scale;
        const vec2 sx = uvX * s;
        const vec2 sy = uvY * s;
        const vec2 sz = uvZ * s;

        result.albedo += computeTriplanarAlbedoUVs(mw, m, sx, sy, sz) * c.weight;

        if (sampleNormal && c.weight >= normalCutoff) {
            if (triplanar) {
                normalAccum += computeTriplanarNormalBlended(mw, m, surfaceN,
                                                             sx, sy, sz) * c.weight;
            } else {
                const vec2 nuv = dominantMappingUV(mw, sx, sy, sz);
                vec3 ntex = texture(normalArray,
                                    vec3(nuv, float(brushLayer(m)))).rgb * 2.0 - 1.0;
                ntex = applyNormalConvention(normalize(ntex),
                                             materials[m].normalParams);
                normalAccum += normalize(mat3(T, B, surfaceN) * ntex) * c.weight;
            }
        }

        const Material mat = materials[m];
        result.materialFlags += mat.materialFlags * c.weight;
        result.roughnessAOParams += mat.roughnessAOParams * c.weight;
        result.specularParams += mat.specularParams * c.weight;
        result.mappingEnabled += mat.mappingParams.x * c.weight;
        result.reflectionStrength += materialNamed(mat).reflectionStrength * c.weight;
        if (materialNamed(mat).kind == 3) result.foliageWeight += c.weight;

        if (c.weight > dominantWeight) {
            dominantWeight = c.weight;
            dominantMaterial = m;
            result.dominantMaterial = m;
            result.dominantGroup = c.group;
            result.roughness = computeTriplanarRoughnessDominant(mw, m, sx, sy, sz);
            result.ao = computeTriplanarAODominant(mw, m, sx, sy, sz);
        }

        // Vegetation compatibility and debug group bookkeeping.
        if (c.group >= 0) {
            result.vegetation += materialGroups[c.group].vegetation * c.weight;
            result.canopy += materialGroups[c.group].vegetationTint.w * c.weight;
            int slot = -1;
            for (int g = 0; g < result.groupCount; ++g)
                if (result.groupIds[g] == c.group) slot = g;
            if (slot < 0 && result.groupCount < 4) {
                slot = result.groupCount;
                result.groupIds[slot] = c.group;
                ++result.groupCount;
            }
            if (slot >= 0) result.groupWeights[slot] += c.weight;
        }
    }

    if (sampleNormal && length(normalAccum) > 1.0e-5)
        result.normal = normalize(normalAccum);
    return result;
}

// Stable hue per Material Group id for the debug views.
vec3 mixGroupDebugColor(int group) {
    if (group < 0) return vec3(0.5);
    float h = fract(float(group) * 0.6180339887);
    // HSV -> RGB with s=0.75, v=1.
    vec3 k = abs(fract(vec3(h) + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0);
    vec3 rgb = clamp(k - 1.0, 0.0, 1.0);
    return mix(vec3(1.0), rgb, 0.75);
}

#endif // MATERIAL_MIX_SAMPLE_GLSL
