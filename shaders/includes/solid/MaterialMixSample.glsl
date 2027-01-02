#ifndef MATERIAL_MIX_SAMPLE_GLSL
#define MATERIAL_MIX_SAMPLE_GLSL

#include "MaterialMixCore.glsl"
#ifdef OCTREE_AUTOMOTIVE_PBR
#include "../types/AutomotiveMaterialNamed.glsl"
#endif
#ifndef OCTREE_NO_PROCEDURAL_SDF
#include "../procedural/ProceduralMaterialScene.glsl"
#endif
#include "../surfaceeffects/SurfaceEffectShading.glsl"

// Union of the surface-mapping mode bits reachable by one brush's material
// mix, resolved from the mix tables without evaluating noise. The shading path
// prepares these modes once per hit so each contribution samples with its own
// per-material algorithm.
uint surfaceMappingModeMaskForBrush(int brush) {
    if (!brushIsValid(brush)) return 0u;
    const int baseBrush = brushBaseIndex(brush);
    const int idx = clamp(baseBrush, 0, int(materialMixRefs.length()) - 1);
    const MaterialMixRefGpu ref = materialMixRefs[idx];
    uint mask = 1u << surfaceMappingModeForMaterial(baseBrush);
    if (ref.mode == 0u) return mask;
    if (ref.mode == 1u) {
        const int gid = clamp(int(ref.index), 0,
                              int(materialGroups.length()) - 1);
        const MaterialGroupGpu g = materialGroups[gid];
        const int count = clamp(int(g.counts.x), 1, 4);
        for (int i = 0; i < count; ++i)
            mask |= 1u << surfaceMappingModeForMaterial(
                int(g.variations[i].materialIndex));
        if (ref.primary != 0u)
            mask |= 1u << surfaceMappingModeForMaterial(int(ref.primary));
        return mask;
    }
    if (ref.mode == 3u) {
        const int mid = clamp(int(ref.index), 0,
                              int(textureMixers.length()) - 1);
        const TextureMixerGpu mixer = textureMixers[mid];
        const int count = clamp(int(mixer.counts.x), 0, 4);
        for (int i = 0; i < count; ++i)
            mask |= 1u << surfaceMappingModeForMaterial(
                int(mixer.entries[i].material));
        if (ref.primary != 0u)
            mask |= 1u << surfaceMappingModeForMaterial(int(ref.primary));
        return mask;
    }
    const int tid = clamp(int(ref.index), 0,
                          int(terrainMixers.length()) - 1);
    const TerrainMixerGpu mixer = terrainMixers[tid];
    const int groupCount = clamp(int(mixer.counts.x), 1, 4);
    for (int i = 0; i < groupCount; ++i) {
        if (mixer.groups[i].primaryMaterial != 0u)
            mask |= 1u << surfaceMappingModeForMaterial(
                int(mixer.groups[i].primaryMaterial));
        const int gid = clamp(int(mixer.groups[i].group), 0,
                              int(materialGroups.length()) - 1);
        const MaterialGroupGpu g = materialGroups[gid];
        const int count = clamp(int(g.counts.x), 1, 4);
        for (int j = 0; j < count; ++j)
            mask |= 1u << surfaceMappingModeForMaterial(
                int(g.variations[j].materialIndex));
    }
    if (ref.primary != 0u)
        mask |= 1u << surfaceMappingModeForMaterial(int(ref.primary));
    return mask;
}

// Per-corner evaluation of the hierarchical material mix: resolves the brush's
// contributions once, then samples each contribution's albedo/normal and the
// dominant contribution's roughness/AO. The four-contribution cap is enforced
// by MaterialMixCore, so a legacy single material costs exactly one fetch per
// map and a fully mixed corner costs at most four.
struct CornerMix {
    vec3 albedo;
    // Sampled albedo alpha (material opacity) blended with the same weights as
    // albedo. Opaque textures carry alpha = 1.
    float opacity;
    vec3 normal;
    float roughness;
    float ao;
    float mappingEnabled;
    float foliageWeight;
    vec4 materialFlags;
    vec4 roughnessAOParams;
    vec4 specularParams;
    float reflectionStrength;
    // Procedural surface wetness response (water puddle / thin film) blended
    // across contributions; used by wetness inspection and future weather
    // coupling without changing the SSBO layout.
    float water;
    float wet;
    float metallic;
    // Debug: dominant contribution and the participating material groups.
    int dominantMaterial;
    int dominantGroup;
    int contributionCount;
    int groupCount;
    vec4 groupWeights;
    ivec4 groupIds;
    vec4 vegetation;   // x grass, y bush, z ground, w tree
    float canopy;
    // Surface-effect composed channels (weighted contributions).
    vec3 emissive;
    float height;
    // Live procedural graph height (weighted) used by the octree shade path
    // for cheap screen-space bump normal perturbation.
    float procHeight;
#ifdef OCTREE_AUTOMOTIVE_PBR
    // Automotive PBR extra parameters (0 for legacy/non-vehicle materials).
    float autoActive;
    float autoClearcoat;
    float autoClearcoatRoughness;
    float autoF0;
    float autoTransmission;
    float autoThickness;
    float autoMicro;
#endif
};

#if defined(OCTREE_STADIUM_COMPACT_SHADE) && !defined(OCTREE_NO_PROCEDURAL_SDF)
// Compact RADV live-stadium shading: the dedicated stadium profiles
// (material bases 199..252) have no GPU SDF definition graph in the base
// procedural variant. Their runtime-generated procedural cache layer supplies
// the base albedo/roughness/AO/normal pattern, while this helper executes the
// profile-driven stadium procedural microgeometry, geometry-aware weathering,
// optical clamps and LED/lamp emission live from the profile table record.
void proc3ApplyStadiumLiveOverlay(
        int material, vec3 worldPos, vec3 surfaceN, vec2 uvScale,
        float contributionScale, float pixelWorld, uvec4 surfaceRuntime,
        inout vec3 albedo, inout float roughness, inout float metallic,
        inout float ao, inout float wet, inout float water,
        inout float reflectionStrength, inout vec3 emissive,
        inout float height, inout float opacity) {
    if (!brushIsValid(material) || !proc3BrushEnabled(material)) return;
    const ProceduralTextureParamsGpu p = proc3BrushParams(material);
    if (!proc3StadiumMaterialSlot(p)) return;
    const int id = proc3StadiumId(p);
    const float ws = proc3WorldScale(uvScale, contributionScale);
    const vec3 q = proc3CoordinateTransform(p, worldPos, ws);
    const float qPixel = max(pixelWorld, 0.0) * proc3CoordinateWorldScale(p, ws);
    const float micro = proc3StadiumMicroHeight(p, id, q, qPixel);
    const float microAmp = 0.018 + 0.022 * clamp(p.surfaceB.y, 0.0, 1.0);
    Proc3Sample s;
    s.height = 0.5;
    s.relief = 0.0;
    s.albedo = albedo;
    s.roughness = clamp(roughness, 0.02, 1.0);
    s.metallic = clamp(metallic, 0.0, 1.0);
    s.ao = clamp(ao, 0.0, 1.0);
    s.primaryWeight = 1.0;
    s.secondaryWeight = 0.0;
    s.jointWeight = 0.0;
    s.accentWeight = 0.0;
    s.water = clamp(water, 0.0, 1.0);
    s.wet = clamp(wet, 0.0, 1.0);
    s.emissive = emissive;
    s.height = clamp(s.height + micro * microAmp, 0.0, 1.0);
    s.relief = clamp(s.relief + micro * microAmp * 0.45, -1.0, 1.0);
    s.albedo *= 1.0 + micro * 0.055 *
                (0.4 + 0.6 * clamp(p.surfaceB.z, 0.0, 1.0));
    s.roughness = clamp(s.roughness + micro * 0.035 *
                        clamp(p.surfaceB.z, 0.0, 1.0), 0.02, 1.0);
    s.ao = clamp(s.ao * (1.0 - max(-micro, 0.0) * 0.08 *
                         clamp(p.surfaceB.x, 0.0, 1.0)), 0.10, 1.0);
    if (proc3StadiumIsMetal(id)) {
        // Compact metallic uses the full authored metallic (wet attenuation
        // only); no 0.70 scaling, matching the profile table and full path.
        s.metallic = clamp(proc3StadiumCompactMetallic(p), 0.0, 1.0);
    } else {
        s.metallic = 0.0;
    }
    if (proc3StadiumIsOptical(id)) {
        s.metallic = 0.0;
        s.roughness = clamp(min(s.roughness, 0.22), 0.02, 1.0);
        if (id == PROC3_ST_ACRYLIC_ROOF)
            proc3StadiumCompactAcrylicOptical(p, s.albedo, opacity,
                                              reflectionStrength);
    }
    if (proc3StadiumIsLed(id)) {
        s.metallic = 0.0;
        s.roughness = clamp(s.roughness, 0.08, 0.45);
        s.albedo = mix(s.albedo, vec3(0.018, 0.020, 0.023), 0.78);
    }
    const Proc3WeatherControls wc = proc3StadiumDecodeWeather(surfaceRuntime);
    proc3StadiumApplyWeathering(p, id, q, worldPos, normalize(surfaceN), true,
                                wc, qPixel, s);
    if (proc3StadiumIsLed(id)) {
        const float dim = 1.0 - 0.10 * clamp(wc.intensity * wc.dust, 0.0, 1.0);
        s.emissive = max(s.emissive,
                         proc3StadiumLedEmission(p, id, q, qPixel) * dim);
    }
    albedo = clamp(s.albedo, 0.0, 1.0);
    roughness = clamp(s.roughness, 0.02, 1.0);
    metallic = clamp(s.metallic, 0.0, 1.0);
    ao = clamp(s.ao, 0.10, 1.0);
    wet = clamp(s.wet, 0.0, 1.0);
    water = clamp(s.water, 0.0, 1.0);
    emissive = s.emissive;
    height = clamp(s.height, 0.0, 1.0);
    reflectionStrength = max(reflectionStrength,
                             clamp(s.water * 0.92 + s.wet * 0.28, 0.0, 1.0));
}
#endif

CornerMix evaluateCornerMix(int brush, vec2 uvX, vec2 uvY, vec2 uvZ, vec3 mw,
                            bool triplanar, vec3 pos, vec3 hitPos, vec3 geomN,
                            vec3 surfaceN, bool sampleNormal, vec2 uvScale,
                            vec3 hsvPigment) {
    CornerMix result;
    result.albedo = vec3(0.0);
    result.opacity = 0.0;
    result.normal = normalize(surfaceN);
    result.roughness = 0.0;
    result.ao = 0.0;
    result.mappingEnabled = 0.0;
    result.foliageWeight = 0.0;
    result.materialFlags = vec4(0.0);
    result.roughnessAOParams = vec4(0.0);
    result.specularParams = vec4(0.0);
    result.reflectionStrength = 0.0;
    result.water = 0.0;
    result.wet = 0.0;
    result.metallic = 0.0;
    result.dominantMaterial = brush;
    result.dominantGroup = -1;
    result.contributionCount = 0;
    result.groupCount = 0;
    result.groupWeights = vec4(0.0);
    result.groupIds = ivec4(-1);
    result.vegetation = vec4(0.0);
    result.canopy = 0.0;
    result.emissive = vec3(0.0);
    result.height = 0.0;
    result.procHeight = 0.0;
#ifdef OCTREE_AUTOMOTIVE_PBR
    result.autoActive = 0.0;
    result.autoClearcoat = 0.0;
    result.autoClearcoatRoughness = 0.08;
    result.autoF0 = 0.04;
    result.autoTransmission = 0.0;
    result.autoThickness = 0.0;
    result.autoMicro = 0.0;

    const int autoBaseIdx = brushBaseIndex(brush);
    if (isAutomotiveMaterialBase(autoBaseIdx)) {
        // Automotive PBR material path: values come from the shared material
        // table slot (no texture/blending/catalogue sampling at all). CornerMix
        // carries the scalar appearance channels; SolidSurface evaluates the
        // microfacet BRDF and separate clearcoat/transmission lobes.
        const Material autoMat = materials[autoBaseIdx];
        const AutomotiveMaterial a = decodeAutomotiveMaterial(autoMat);
        result.albedo = a.albedo;
        result.opacity = a.opacity;
        result.normal = normalize(surfaceN);
        result.roughness = a.roughness;
        result.ao = 1.0;
        result.metallic = a.metallic;
        result.materialFlags = vec4(0.0, 0.0, 0.30, 0.0);
        result.roughnessAOParams = vec4(1.0, 1.0, 1.0, 1.0);
        result.specularParams = vec4(1.0, 64.0, 1.0, 0.0);
        result.reflectionStrength = 1.0;
        result.dominantMaterial = autoBaseIdx;
        result.dominantGroup = -1;
        result.contributionCount = 1;
        result.emissive = a.emission * a.emissionIntensity;
        result.autoActive = 1.0;
        result.autoClearcoat = a.clearcoat;
        result.autoClearcoatRoughness = a.clearcoatRoughness;
        result.autoF0 = a.f0;
        result.autoTransmission = a.transmission;
        result.autoThickness = a.thickness;
        result.autoMicro = a.microVariation;
        return result;
    }
#endif // OCTREE_AUTOMOTIVE_PBR

    const MaterialMixResult mixResult = mixEvaluateBrush(brush, pos, geomN, pos.y);
    result.contributionCount = mixResult.count;

    // Evaluate each procedural contribution once: the shading sample and the
    // bump-dominance height both come from the same underlying 3D field.
#ifndef OCTREE_NO_PROCEDURAL_SDF
    Proc3Sample procSamples[4];
    float procHeights[4];
    const float procPixelWorld = rmPixelWorldSize(length(pos - ubo.viewPosition));
    for (int i = 0; i < mixResult.count; ++i) {
        const MixContribution pc = mixResult.contributions[i];
        float gh = 0.5;
        if (proc3BrushEnabled(pc.material) &&
            proc3BrushLiveSampleEnabled(pc.material)) {
            procSamples[i] = proc3EvaluateBrushSampleAndHeightLodAt(
                pc.material, pos, uvScale, pc.scale, procPixelWorld,
                surfaceN, ubo.surfaceRuntime, gh);
        }
        procHeights[i] = gh;
    }
#endif

    // Non-triplanar normals use the screen-space TBN established by the
    // existing shading path; triplanar normals use the shared projection basis.
    vec3 T = vec3(0.0);
    vec3 B = vec3(0.0);
    if (sampleNormal && !triplanar) {
        T = normalize(dFdx(pos));
        B = normalize(cross(surfaceN, T));
        T = normalize(cross(B, surfaceN));
    }

    // Optional bump-driven dominance. The mix weights themselves stay untouched
    // (vegetation uses them); only the visible texture contribution is reshaped
    // by each material's height/bump and the authored blend region.
    float weights[4];
    const bool bumpMode = mixUsesBump(brush);
    const vec4 region = mixBumpRegion(brush);
    if (bumpMode) {
        float bumpHeights[4];
        float lowest = 1.0e9;
        float highest = -1.0e9;
        for (int i = 0; i < mixResult.count; ++i) {
            const MixContribution bc = mixResult.contributions[i];
            const vec2 bsx = uvX * bc.scale;
            const vec2 bsy = uvY * bc.scale;
            const vec2 bsz = uvZ * bc.scale;
            vec2 buv = dominantMappingUV(mw, bsx, bsy, bsz);
            if (triplanar) {
                const uint bmode = surfaceMappingModeForMaterial(bc.material);
                if (surfaceMappingModeSelected(bmode)) {
                    const SurfaceMappingResult bsm =
                        surfaceMappingGetForMode(bmode);
                    if (bsm.valid > 0.5)
                        buv = bsm.uv * uvScale * bc.scale;
                }
            }
            const MaterialSurfaceNamed bmat = materialSurfaceNamed(materials[brushBaseIndex(bc.material)]);
            // Procedural materials use their live 3D SDF relief field as the
            // bump gate; loaded materials keep the height-array fetch. The
            // flat shader variant evaluates the baked height layer for all.
#ifndef OCTREE_NO_PROCEDURAL_SDF
            const float h = proc3BrushEnabled(bc.material)
                ? procHeights[i]
                : texture(heightArray, vec3(buv, float(brushLayer(bc.material)))).r;
#else
            const float h = texture(heightArray,
                                    vec3(buv, float(brushLayer(bc.material)))).r;
#endif
            bumpHeights[i] = clamp(h, 0.0, 1.0) * max(bmat.bumpMixScale, 0.0) +
                             bmat.bumpMixBias;
            lowest = min(lowest, bumpHeights[i]);
            highest = max(highest, bumpHeights[i]);
        }
        const float span = max(highest - lowest, 1.0e-4);
        float sum = 0.0;
        for (int i = 0; i < mixResult.count; ++i) {
            const float d = (bumpHeights[i] - lowest) / span;
            const float t = smoothstep(region.x - region.y, region.x + region.y, d);
            const MaterialSurfaceNamed cmat = materialSurfaceNamed(materials[brushBaseIndex(mixResult.contributions[i].material)]);
            const float ownWidth = clamp(cmat.bumpMixTransition, 0.01, 1.0);
            const float shaped = smoothstep(0.5 - ownWidth, 0.5 + ownWidth, t);
            weights[i] = mixResult.contributions[i].weight *
                         mix(1.0, shaped * float(mixResult.count), clamp(region.z, 0.0, 1.0));
            sum += weights[i];
        }
        const float original = max(1.0e-6,
            dot(vec4(mixResult.contributions[0].weight, mixResult.contributions[1].weight,
                     mixResult.contributions[2].weight, mixResult.contributions[3].weight), vec4(1.0)));
        // Re-normalize only the four live slots; loop bound matches the cap.
        sum = max(sum, 1.0e-6);
        for (int i = 0; i < mixResult.count; ++i) weights[i] *= original / sum;
    } else {
        for (int i = 0; i < mixResult.count; ++i) weights[i] = mixResult.contributions[i].weight;
    }

    vec3 normalAccum = vec3(0.0);
    float dominantWeight = -1.0;
    int dominantIndex = 0;
    int dominantMaterial = brush;
    // Find the dominant contribution first: normal maps are only sampled for
    // contributions carrying a meaningful share, which keeps the mixed path at
    // ~2 normal fetches while albedo still blends all four variations.
    for (int i = 0; i < mixResult.count; ++i) {
        if (weights[i] > dominantWeight) {
            dominantWeight = weights[i];
            dominantIndex = i;
        }
    }
    const float normalCutoff = max(dominantWeight * 0.35, 0.02);
    const float effectPixelWorld = rmPixelWorldSize(length(pos - ubo.viewPosition));
    vec3 emissiveAccum = vec3(0.0);
    float heightAccum = 0.0;
    float procHeightAccum = 0.0;

    for (int i = 0; i < mixResult.count; ++i) {
        const MixContribution c = mixResult.contributions[i];
        const int m = c.material;
        const float s = c.scale;
        const float cw = weights[i];
        // Per-profile physical feature scale for the generated procedural
        // cache base: stadium profiles author coordinateFrequency (e.g. 0.5 ->
        // 2 m architectural panels) so the 1024^2 base slice is not locked to
        // a 1 m world repeat. Live overlay/micro uses the same frequency.
        float cacheScale = s;
#if !defined(OCTREE_NO_PROCEDURAL_SDF)
        if (brushIsProcedural(m) && proc3BrushEnabled(m)) {
            const ProceduralTextureParamsGpu cp = proc3BrushParams(m);
            if (proc3StadiumMaterialSlot(cp)) {
                cacheScale *= proc3CoordinateFrequencyField(cp.lipParams.z);
            }
        }
#endif
        const vec2 sx = uvX * cacheScale;
        const vec2 sy = uvY * cacheScale;
        const vec2 sz = uvZ * cacheScale;

        // Per-material surface mapping: each contribution resolves its own
        // effective mode and uses that mode's cached hit coordinate (scaled by
        // the per-vertex UV scale and this contribution's mix scale). Missing
        // patches fall through to the raw Triplanar projection below.
        bool surfaceMapped = false;
        vec2 surfaceUV = vec2(0.0);
        vec2 mappedCoord = vec2(0.0);
        vec3 mappedT = vec3(0.0);
        vec3 mappedB = vec3(0.0);
        if (triplanar) {
            const uint cmode = surfaceMappingModeForMaterial(m);
            if (surfaceMappingModeSelected(cmode)) {
                const SurfaceMappingResult csm =
                    surfaceMappingGetForMode(cmode);
                if (csm.valid > 0.5) {
                    surfaceMapped = true;
                    surfaceUV = csm.uv * uvScale * s;
                    mappedCoord = csm.uv;
                    mappedT = csm.tangent;
                    mappedB = csm.bitangent;
                }
            }
        }

        // Live 3D SDF procedural contribution: evaluate the four-component
        // volumetric material at the undisplaced world position. Albedo,
        // roughness and AO come from the same 3D composition that displaces
        // the ray-marched surface; the hit normal already contains the SDF
        // relief normal from rmDisplacedNormal().
        vec4 albedoAlpha;
        float procRough = 0.7;
        float procAo = 1.0;
        float procWater = 0.0;
        float procWet = 0.0;
        float procMetallic = 0.0;
        vec3 procEmissive = vec3(0.0);
#ifndef OCTREE_NO_PROCEDURAL_SDF
        const bool p3 = proc3BrushEnabled(m) &&
                        proc3BrushLiveSampleEnabled(m);
        if (p3) {
            // Per-sample distance LOD was evaluated once with the contribution.
            Proc3Sample ps = procSamples[i];
            albedoAlpha = vec4(ps.albedo, 1.0);
            procRough = ps.roughness;
            procAo = ps.ao;
            procMetallic = clamp(ps.metallic, 0.0, 1.0);
            procWater = clamp(ps.water, 0.0, 1.0);
            procWet = clamp(ps.wet, 0.0, 1.0);
            procEmissive = ps.emissive;
            procHeightAccum += clamp(ps.height, 0.0, 1.0) * cw;
        } else
#else
        const bool p3 = false;
#endif
        {
            albedoAlpha = surfaceMapped
                ? computeSurfaceMappedAlbedoAlpha(m, surfaceUV)
                : computeTriplanarAlbedoAlphaUVs(mw, m, sx, sy, sz);
        }

        // Pigment HSV is applied to the material albedo before weathering,
        // lighting, specular and reflection. Reserved river markers and the
        // neutral (0, 0.5, 0.5) sentinel are left untouched.
        albedoAlpha.rgb = applyHsvPigment(albedoAlpha.rgb, hsvPigment);
        const Material mat = materials[brushBaseIndex(m)];
        albedoAlpha.a *= clamp(materialSurfaceNamed(mat).surfaceOpacity, 0.0, 1.0);
        const float allowNormal = sampleNormal && cw >= normalCutoff ? 1.0 : 0.0;
        vec3 sampleNormal = normalize(surfaceN);
        if (allowNormal > 0.5) {
            if (p3) {
                // The marched hit normal is the 3D SDF field normal; keep it.
                // Standing water flattens the micro-normal toward the hit
                // normal so the reflective puddle reads smooth.
                vec3 procN = normalize(surfaceN);
                vec3 baseN = normalize(geomN);
                if (dot(baseN, baseN) > 1e-6 && procWater > 0.0)
                    procN = normalize(mix(procN, baseN, procWater * 0.5));
                sampleNormal = procN;
            } else if (surfaceMapped) {
                sampleNormal = computeSurfaceMappedNormal(m, surfaceUV, surfaceN);
            } else if (triplanar) {
                sampleNormal = computeTriplanarNormalBlended(mw, m, surfaceN,
                                                             sx, sy, sz);
            } else {
                const vec2 nuv = dominantMappingUV(mw, sx, sy, sz);
                vec3 ntex = texture(normalArray,
                                    vec3(nuv, float(brushLayer(m)))).rgb * 2.0 - 1.0;
                ntex = applyNormalConvention(normalize(ntex),
                                             materials[brushBaseIndex(m)].normalParams);
                sampleNormal = normalize(mat3(T, B, surfaceN) * ntex);
            }
        }
        float sampleRough = (i == dominantIndex)
            ? (p3 ? procRough
                  : (surfaceMapped
                        ? computeSurfaceMappedRoughness(m, surfaceUV)
                        : computeTriplanarRoughnessDominant(mw, m, sx, sy, sz)))
            : 0.7;
        float sampleAo = (i == dominantIndex)
            ? (p3 ? procAo
                  : (surfaceMapped
                        ? computeSurfaceMappedAO(m, surfaceUV)
                        : computeTriplanarAODominant(mw, m, sx, sy, sz)))
            : 1.0;
        float sampleMetal = p3 ? clamp(procMetallic, 0.0, 1.0) : 0.0;
        float sampleWet = p3 ? clamp(procWet, 0.0, 1.0) : 0.0;
        float sampleWater = p3 ? clamp(procWater, 0.0, 1.0) : 0.0;
        float sampleRefl = materialSurfaceNamed(mat).reflectionStrength;
        if (p3) {
            // Procedural water: puddles are near-mirror reflectors, wet films
            // add a softer Fresnel sheen. The marched CSG hit normal is the
            // water-surface normal when a puddle fills the recessed area.
            sampleRefl = max(sampleRefl,
                             clamp(procWater * 0.92 + procWet * 0.28,
                                   0.0, 1.0));
        }
        vec3 sampleEmissive = p3 ? procEmissive : vec3(0.0);
        float sampleHeight = 0.0;

#ifndef OCTREE_STADIUM_COMPACT_SHADE
        SurfaceEffectContext seCtx;
        seCtx.basePos = pos;
        seCtx.hitPos = hitPos;
        seCtx.geomN = normalize(geomN);
        seCtx.surfaceN = normalize(surfaceN);
        seCtx.triW = mw;
        seCtx.uvX = uvX;
        seCtx.uvY = uvY;
        seCtx.uvZ = uvZ;
        seCtx.uvScale = uvScale;
        seCtx.contributionScale = s;
        seCtx.pixelWorld = effectPixelWorld;
        seCtx.triplanar = triplanar;
        seCtx.surfaceMapped = surfaceMapped;
        seCtx.mappedTextureUV = surfaceUV;
        seCtx.mappedCoord = mappedCoord;
        seCtx.T = mappedT;
        seCtx.B = mappedB;
        vec3 sampleAlbedo = albedoAlpha.rgb;
        seApplySurfaceEffects(m, seCtx, allowNormal > 0.5, i == dominantIndex,
                              sampleAlbedo, sampleNormal, sampleRough,
                              sampleMetal, sampleAo, sampleWet, sampleWater,
                              sampleRefl, sampleEmissive, sampleHeight);
        albedoAlpha.rgb = sampleAlbedo;
#else
        vec3 sampleAlbedo = albedoAlpha.rgb;
#if defined(OCTREE_STADIUM_COMPACT_SHADE) && !defined(OCTREE_NO_PROCEDURAL_SDF)
        proc3ApplyStadiumLiveOverlay(
            m, pos, normalize(surfaceN), uvScale, s, effectPixelWorld,
            ubo.surfaceRuntime, sampleAlbedo, sampleRough, sampleMetal,
            sampleAo, sampleWet, sampleWater, sampleRefl, sampleEmissive,
            sampleHeight, albedoAlpha.a);
        procHeightAccum += clamp(sampleHeight, 0.0, 1.0) * cw;
#endif
        albedoAlpha.rgb = sampleAlbedo;
#endif

        result.albedo += albedoAlpha.rgb * cw;
        result.opacity += albedoAlpha.a * cw;
        if (allowNormal > 0.5) normalAccum += sampleNormal * cw;

        result.materialFlags += mat.materialFlags * cw;
        result.roughnessAOParams += mat.roughnessAOParams * cw;
        result.specularParams += mat.specularParams * cw;
        result.mappingEnabled += mat.mappingParams.x * cw;
        result.reflectionStrength += sampleRefl * cw;
        result.water += clamp(sampleWater, 0.0, 1.0) * cw;
        result.wet += clamp(sampleWet, 0.0, 1.0) * cw;
        result.metallic += clamp(sampleMetal, 0.0, 1.0) * cw;
        emissiveAccum += sampleEmissive * cw;
        heightAccum += sampleHeight * cw;
        if (materialSurfaceNamed(mat).kind == 3) result.foliageWeight += cw;

        if (i == dominantIndex) {
            dominantMaterial = m;
            result.dominantMaterial = m;
            result.dominantGroup = c.group;
            result.roughness = sampleRough;
            result.ao = sampleAo;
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
    result.emissive = emissiveAccum;
    result.height = heightAccum;
    result.procHeight = clamp(procHeightAccum, 0.0, 1.0);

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
