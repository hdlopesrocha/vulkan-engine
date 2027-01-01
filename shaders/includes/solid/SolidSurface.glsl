
#include "../weather/Clouds.glsl"
#include "../weather/AtmosphereLut.glsl"
#include "../weather/Snow.glsl"
#include "../weather/Lightning.glsl"
#include "../weather/SurfaceWater.glsl"
#include "../weather/Foliage.glsl"
#include "../vegetation/VegetationClump.glsl"
#include "../TextureMapping.glsl"
#include "MaterialMixSample.glsl"
#ifdef OCTREE_AUTOMOTIVE_PBR
#include "AutomotiveBrdf.glsl"
#endif
#include "../lighting/SceneLighting.glsl"
// Snow coverage computed by the raymarch hit (base-normal driven). The raster
// path leaves this at -1 and computes it from the geometry normal below.
#ifndef FRAG_SNOW_COVERAGE_DECLARED
#define FRAG_SNOW_COVERAGE_DECLARED
float fragSnowCoverage = -1.0;
#endif
// Solid (terrain) surface shading — extracted from SolidRenderer.frag so the
// fragment entry point stays a thin dispatcher (see Phase-1 water-in-main
// migration). Writes the global outColor; early returns (debug views,
// shadow fast path callers) behave exactly as before.
// Requires: ubo, textures, varyings, shadows, triplanar, hsv (as declared
// by SolidRenderer.frag before this include).
void shadeSolidSurface(vec3 geomNormalOverride) {
    // Texture indices, optionally overridden by PAINT/REMOVE mode
    ivec3 texIndices = fragTexIndices;
    vec3 hsvColor = fragHSV;
    float brushRedFade = 0.0;
    bool isPaintMode = ubo.brushMode > 1u;
    bool isRemoveMode = ubo.brushMode == 1u;
    if (isPaintMode || isRemoveMode) {
        // Direct SDF intersection: the fragment is inside the brush volume
        // when the brush field is negative at its world position. This is the
        // exact evaluation the brush preview raymarches, so preview and
        // painted result always agree (sweep + effects included).
        if (brushInsideBounds(fragPosWorld) && brushDistance(fragPosWorld) < 0.0) {
            int brushTexIndex = clamp(int(brush.xFlags.z), 0,
                                      max(textureSize(albedoArray, 0).z - 1, 0));
            texIndices = ivec3(brushTexIndex);
            // Override vertex HSV with the brush's HSV so painted areas get the brush tint
            hsvColor = brush.xHsv.xyz;
            if (isRemoveMode) {
                brushRedFade = (sin(ubo.brushPhase * 6.28318) + 1.0) * 0.5;
            }
        }
    }

    // Use the three tex indices and barycentric weights provided by the TES for blending
    vec3 w = fragTexWeights;
    vec2 uv = fragUV;

    // Geometry normal (world-space) and geometric face normal from derivatives.
    // A raymarched caller may either pass its analytic SDF normal or zero; zero
    // differentiates the marched hit positions exactly like the raster path
    // differentiates its displaced triangles (the raymarch uses zero for full
    // parity, including the tessellation bump).
    vec3 N = normalize(fragNormal);
    vec3 geomN = (dot(geomNormalOverride, geomNormalOverride) > 0.0)
        ? normalize(geomNormalOverride)
        : normalize(cross(dFdx(fragPosWorld), dFdy(fragPosWorld)));
    if (length(geomN) < 1e-5) geomN = N;
    // The screen-space derivative cross product has no guaranteed winding
    // relative to the shading normal. For a raymarched hit it can point into
    // the surface, which flips the snow slope gate off and makes the base
    // terrain show through; make it face the same way as the shading normal.
    if (dot(geomN, N) < 0.0) geomN = -geomN;
    // Per-material surface mapping: prepare the hit cache once from the
    // canonical undisplaced hit with every mode reachable by the three corner
    // material mixes (plus dynamic snow when enabled). Contributions then read
    // their own material's cached table result.
    uint mappingMask = surfaceMappingModeMaskForBrush(texIndices.x);
    if (w.y > 0.0) mappingMask |= surfaceMappingModeMaskForBrush(texIndices.y);
    if (w.z > 0.0) mappingMask |= surfaceMappingModeMaskForBrush(texIndices.z);
    if (sky.snowEnabled != 0u && sky.snowAmount > 0.0)
        mappingMask |= 1u << surfaceMappingModeForMaterial(SNOW_MATERIAL_INDEX);
    surfaceMappingPrepare(fragPosWorldNotDisplaced, geomN, mappingMask);
    vec3 worldNormal = N;

    // Precompute triplanar blend weights from geometric normal (abs^2 normalized)
    // Compute triplanar weights with a configurable dead-zone threshold and adjustable steepness
    vec3 triW = abs(geomN);

    // Subtract threshold and clamp so small components remain zero until threshold is exceeded
    float t = ubo.triplanarThreshold; // threshold (0..1)
    vec3 wt = max(vec3(0.0), triW - vec3(t));

    // Apply exponent to make transitions steeper. L13: skip the per-pixel
    // pow() at the default exponent 1.0 — uniform branch (no divergence),
    // exact for wt >= 0 (pow(x, 1) == x).
    float e = max(1.0, ubo.triplanarExponent);
    if (e > 1.0) wt = pow(wt, vec3(e));
    float triWSum = wt.x + wt.y + wt.z + 1e-6;
    triW = wt / triWSum;

    // Per-corner material views. Each corner keeps its own mapping mode
    // (triplanar / single projection / angular / custom) and its own raw
    // material index; the hierarchical mixer resolves those into up to four
    // sampled contributions.
    ivec3 texTypes = fragTextureTypes;

    // Compute the UVs and blend weights for each corner's own mapping mode
    // and reuse them across all map fetches below.
    vec2 uv0X = vec2(0.0), uv0Y = vec2(0.0), uv0Z = vec2(0.0);
    vec2 uv1X = vec2(0.0), uv1Y = vec2(0.0), uv1Z = vec2(0.0);
    vec2 uv2X = vec2(0.0), uv2Y = vec2(0.0), uv2Z = vec2(0.0);
    vec3 mw0 = vec3(1.0, 0.0, 0.0);
    vec3 mw1 = vec3(1.0, 0.0, 0.0);
    vec3 mw2 = vec3(1.0, 0.0, 0.0);
    // Each corner keeps its own scale. Projecting first and blending the
    // sampled results (barycentric blend below) avoids the cross-term produced
    // by interpolating two different scales before the world-space projection.
    if (w.x > 0.0) computeMaterialUVs(texTypes.x, texIndices.x, fragPosWorldNotDisplaced, geomN, fragUVScale0, ubo.triplanarThreshold, ubo.triplanarExponent, uv0X, uv0Y, uv0Z, mw0);
    if (w.y > 0.0) computeMaterialUVs(texTypes.y, texIndices.y, fragPosWorldNotDisplaced, geomN, fragUVScale1, ubo.triplanarThreshold, ubo.triplanarExponent, uv1X, uv1Y, uv1Z, mw1);
    if (w.z > 0.0) computeMaterialUVs(texTypes.z, texIndices.z, fragPosWorldNotDisplaced, geomN, fragUVScale2, ubo.triplanarThreshold, ubo.triplanarExponent, uv2X, uv2Y, uv2Z, mw2);

    // Normal mapping is enabled per material or globally. The effective flag
    // is the corner-weight blend of the participating materials' settings.
    MaterialMappingNamed matA = materialMappingNamed(materials[brushBaseIndex(texIndices.x)]);
    MaterialMappingNamed matB = materialMappingNamed(materials[brushBaseIndex(texIndices.y)]);
    MaterialMappingNamed matC = materialMappingNamed(materials[brushBaseIndex(texIndices.z)]);
    float mapFlag = matA.mappingEnabled ? w.x : 0.0;
    mapFlag += matB.mappingEnabled ? w.y : 0.0;
    mapFlag += matC.mappingEnabled ? w.z : 0.0;
    const bool sampleNormals = (mapFlag > 0.5) || (ubo.normalMappingEnabled != 0u);

    // Hierarchical material evaluation (level 1 group variations, level 2
    // terrain group blend). One call per corner; the returned contributions
    // are already normalized and capped at four.
    // Uniform patches (the common case) evaluate once: a corner whose
    // (brush, mapping mode) slot equals an earlier corner reuses its result,
    // and zero-weight corners reuse c0. The loop keeps one static
    // evaluateCornerMix() call site so the inliner expands it once rather than
    // once per corner.
    const int cornerBrush[3] = int[3](texIndices.x, texIndices.y, texIndices.z);
    const int cornerType[3] = int[3](texTypes.x, texTypes.y, texTypes.z);
    const vec2 cornerUvX[3] = vec2[3](uv0X, uv1X, uv2X);
    const vec2 cornerUvY[3] = vec2[3](uv0Y, uv1Y, uv2Y);
    const vec2 cornerUvZ[3] = vec2[3](uv0Z, uv1Z, uv2Z);
    const vec3 cornerMw[3] = vec3[3](mw0, mw1, mw2);
    const float cornerW[3] = float[3](w.x, w.y, w.z);
    const vec2 cornerScale[3] = vec2[3](fragUVScale0, fragUVScale1, fragUVScale2);
    CornerMix cornerMix[3];
    for (int ci = 0; ci < 3; ++ci) {
        int src = -1;
        if (ci > 0 && cornerW[ci] <= 0.0) {
            src = 0;
        } else if (ci > 0) {
            for (int j = 0; j < ci; ++j) {
                if (cornerBrush[j] == cornerBrush[ci] &&
                    cornerType[j] == cornerType[ci]) {
                    src = j;
                    break;
                }
            }
        }
        if (src >= 0) {
            cornerMix[ci] = cornerMix[src];
        } else {
            cornerMix[ci] = evaluateCornerMix(
                cornerBrush[ci], cornerUvX[ci], cornerUvY[ci], cornerUvZ[ci],
                cornerMw[ci], mappingUsesTriplanar(cornerType[ci]),
                fragPosWorldNotDisplaced, fragPosWorld, geomN, N,
                sampleNormals, cornerScale[ci]);
        }
    }
    CornerMix c0 = cornerMix[0];
    CornerMix c1 = cornerMix[1];
    CornerMix c2 = cornerMix[2];

    vec3 albedoColor = c0.albedo * w.x + c1.albedo * w.y + c2.albedo * w.z;
    // Material opacity sampled from the existing RGBA8 albedo textures. It is
    // blended with the same barycentric weights as albedo; opaque textures
    // carry alpha = 1, so the existing scenes stay fully opaque.
    float albedoOpacity = clamp(c0.opacity * w.x + c1.opacity * w.y +
                                c2.opacity * w.z, 0.0, 1.0);

#ifdef OCTREE_AUTOMOTIVE_PBR
    // Automotive PBR activation (vehicle/studio reserved material slots).
    const float autoActive = c0.autoActive * w.x + c1.autoActive * w.y +
                             c2.autoActive * w.z;
    const bool autoShade = autoActive > 0.5;
    const float autoClearcoatWeight =
        c0.autoClearcoat * w.x + c1.autoClearcoat * w.y +
        c2.autoClearcoat * w.z;
    const float autoClearcoatRough =
        c0.autoClearcoatRoughness * w.x + c1.autoClearcoatRoughness * w.y +
        c2.autoClearcoatRoughness * w.z;
    const float autoF0 =
        c0.autoF0 * w.x + c1.autoF0 * w.y + c2.autoF0 * w.z;
    const float autoTransmission =
        c0.autoTransmission * w.x + c1.autoTransmission * w.y +
        c2.autoTransmission * w.z;
    const float autoThickness =
        c0.autoThickness * w.x + c1.autoThickness * w.y +
        c2.autoThickness * w.z;
    const float autoMicroAmount =
        c0.autoMicro * w.x + c1.autoMicro * w.y + c2.autoMicro * w.z;
#endif

    if (sampleNormals) {
        worldNormal = normalize(c0.normal * w.x + c1.normal * w.y + c2.normal * w.z);

        // Diagnostic: detect invalid/degenerate normals and show red so we can find broken pixels.
        if (ubo.debugMode != 0 && (isnan(worldNormal.x) || isnan(worldNormal.y) || isnan(worldNormal.z) || length(worldNormal) < 1e-6)) {
            outColor = vec4(1.0, 0.0, 0.0, 1.0);
            return;
        }
    }

    // Roughness and AO use the dominant contribution of each corner (the same
    // single-fetch optimisation the legacy path used per material).
    float roughnessValue = clamp(c0.roughness * w.x + c1.roughness * w.y + c2.roughness * w.z, 0.0, 1.0);
    if (!roughnessEnabled) roughnessValue = 0.0;

    float ambientOcclusion = clamp(c0.ao * w.x + c1.ao * w.y + c2.ao * w.z, 0.0, 1.0);
    float metallicValue = clamp(c0.metallic * w.x + c1.metallic * w.y +
                                c2.metallic * w.z, 0.0, 1.0);
    vec3 emissiveValue = c0.emissive * w.x + c1.emissive * w.y + c2.emissive * w.z;
    float composedHeight = c0.height * w.x + c1.height * w.y + c2.height * w.z;
    // Displacement-aware SDF occlusion supplied by the octree raymarch
    // (fragSdfAO is declared by OctreeRaymarch.frag; the raster path leaves it
    // at 1). It only affects the ambient term through the material AO gate
    // below, exactly like the texture channel.
    ambientOcclusion *= clamp(fragSdfAO, 0.0, 1.0);

    // ── Seasonal foliage tint (weather) ──
    // Only Foliage-kind contributions (grass biome layers/tree leaves) receive
    // the season colour; rock/soil/snow keep their authored albedo.
    float foliageWeight = c0.foliageWeight * w.x + c1.foliageWeight * w.y + c2.foliageWeight * w.z;
    if (foliageWeight > 0.0) {
        albedoColor = applyFoliageTint(albedoColor, foliageWeight);
    }

    // ── Dynamic snow layer ──
    // The raymarch already evaluated the exact snow coverage from the base
    // normal; the raster path derives it from the geometry normal and bends
    // the shading normal by the same snow-height gradient.
    float snowCoverage = fragSnowCoverage;
    vec3 snowBaseN = normalize(worldNormal);
    if (snowCoverage < 0.0) {
        // The screen-space derivative normal jitters on the marched snow
        // surface; the analytic shading normal is stable across cells and is
        // the correct base for the slope gate.
        snowCoverage = snowPresence(fragPosWorld, snowBaseN);
        if (snowCoverage > 0.001) {
            worldNormal = snowAdjustNormal(fragPosWorld, snowBaseN, worldNormal);
        }
    }
    float snowWetAmount = 0.0;
    if (snowCoverage > 0.001) {
        // Amount controls accumulation, not a linear 25%-white wash: even a
        // thin snow layer should read as the authored snow material rather
        // than letting the underlying rock/grass patches dominate. The
        // smoothstep keeps the coverage edge organic while making the
        // interior snow opaque.
        // Blend over the whole coverage range and anti-alias the boundary by
        // the screen-space coverage derivative. The old 0.005..0.15 ramp made
        // partial snow almost binary, so per-pixel coverage noise read as
        // dark speckles inside the snowfield.
        float coverageAA = clamp(fwidth(snowCoverage), 1.0e-4, 0.25);
        float snowOpacity =
            smoothstep(0.02 - coverageAA, 0.45 + coverageAA, snowCoverage);
        // Snow is an opaque layer on top of the surface.
        albedoOpacity = mix(albedoOpacity, 1.0, snowOpacity);
        // Use the authored Snow_001 material for the visible snow surface.
        // The dynamic layer owns the depth/silhouette; the texture supplies
        // albedo detail, normal breakup, roughness and AO. World-space
        // triplanar mapping keeps the snow readable on every slope without a
        // UV seam, and the user's snowColor remains the tint/brightness.
        // Snow is a global layer, not a painted material: its UV scale must
        // not follow fragUV (the per-node terrain mapping scale). A fixed
        // world-space scale gives one seamless snowfield; when a global
        // surface-following algorithm is active it uses the same canonical
        // hit mapping and tangent frame as the terrain material.
        vec2 snowScale = vec2(0.01);
        vec3 snowAlbedo;
        float snowRough;
        float snowAO;
        vec3 snowNormal;
        bool snowMapped = false;
        vec2 snowUV = vec2(0.0);
        {
            const uint snowMode =
                surfaceMappingModeForMaterial(SNOW_MATERIAL_INDEX);
            if (surfaceMappingModeSelected(snowMode)) {
                const SurfaceMappingResult snowSm =
                    surfaceMappingGetForMode(snowMode);
                if (snowSm.valid > 0.5) {
                    snowMapped = true;
                    snowUV = snowSm.uv * snowScale;
                }
            }
        }
        if (snowMapped) {
            snowAlbedo = computeSurfaceMappedAlbedo(SNOW_MATERIAL_INDEX, snowUV);
            snowRough = computeSurfaceMappedRoughness(SNOW_MATERIAL_INDEX, snowUV);
            snowAO = computeSurfaceMappedAO(SNOW_MATERIAL_INDEX, snowUV);
            snowNormal = computeSurfaceMappedNormal(SNOW_MATERIAL_INDEX, snowUV,
                                                    geomN);
        } else {
            vec3 snowWeights = computeMappingTriplanarWeights(
                geomN, ubo.triplanarThreshold, ubo.triplanarExponent);
            vec2 snowUVX = textureMappingUV(TEXTURE_AXIS_X, fragPosWorld,
                                                  geomN, snowScale);
            vec2 snowUVY = textureMappingUV(TEXTURE_AXIS_Y, fragPosWorld,
                                                  geomN, snowScale);
            vec2 snowUVZ = textureMappingUV(TEXTURE_AXIS_Z, fragPosWorld,
                                                  geomN, snowScale);
            snowAlbedo = computeTriplanarAlbedoUVs(
                snowWeights, SNOW_MATERIAL_INDEX, snowUVX, snowUVY, snowUVZ);
            snowRough = computeTriplanarRoughnessDominant(
                snowWeights, SNOW_MATERIAL_INDEX, snowUVX, snowUVY, snowUVZ);
            snowAO = computeTriplanarAODominant(
                snowWeights, SNOW_MATERIAL_INDEX, snowUVX, snowUVY, snowUVZ);
            snowNormal = computeTriplanarNormalBlended(
                snowWeights, SNOW_MATERIAL_INDEX, geomN, snowUVX, snowUVY,
                snowUVZ);
        }

        // Snow_001 is a grey detail map; keep the authored color as the base
        // and use the texel luminance as ±25% break-up so the snow stays
        // white rather than taking the texture's raw mid-grey value.
        float snowLuma = clamp(
            dot(snowAlbedo, vec3(0.299, 0.587, 0.114)) / 0.45, 0.0, 1.0);
        vec3 snowTint = sky.snowColor * mix(0.85, 1.15, snowLuma);
        // Wet/melting snow: darker, slightly cooler and glossier crust. The
        // factor is zero below freezing, so dry snow keeps its authored look.
        float snowWet = snowWetness(fragPosWorld, snowBaseN) * snowOpacity;
        snowWetAmount = snowWet;
        snowTint = mix(snowTint, snowTint * vec3(0.60, 0.66, 0.74), snowWet);
        albedoColor = mix(albedoColor, snowTint, snowOpacity);
        float snowRoughnessValue = clamp(
            sky.snowRoughness * (0.75 + 0.5 * snowRough), 0.0, 1.0);
        snowRoughnessValue = mix(snowRoughnessValue, 0.24, snowWet);
        roughnessValue = mix(roughnessValue, snowRoughnessValue, snowOpacity);
        // Snow bridges fine crevices; retain the texture AO only as a light
        // break-up on top of the lifted procedural floor.
        ambientOcclusion = mix(
            ambientOcclusion,
            max(ambientOcclusion, mix(0.85, snowAO, 0.5)),
            snowOpacity);
        worldNormal = normalize(mix(worldNormal, snowNormal,
                                    snowOpacity * 0.6));
    }

    // ── Dynamic surface water + wet material response ────────────────────
    // Wetness (thin film) and standing depth are separate fields from the
    // world-space sparse simulation. Wetness reuses the existing wet-material
    // response (albedo darkening, roughness down, reflection boost) while
    // standing water blends the same shading path toward a shallow mirror.
    float surfaceWaterWetness = clamp(c0.wet * w.x + c1.wet * w.y +
                                      c2.wet * w.z, 0.0, 1.0);
    float surfaceWaterPuddle = 0.0;
    const float climateWet = (sky.climateSnow.x > 0.5)
        ? clamp(sky.climateSnowMelt.z, 0.0, 1.0) : 0.0;
    if (climateWet > 0.001) {
        // Temporary environmental wetness from the Phase 8 climate field:
        // same wet-material response (darker/glossier), geological identity
        // and material weights unchanged.
        surfaceWaterWetness = clamp(
            max(surfaceWaterWetness, 0.55 * climateWet), 0.0, 1.0);
    }
    if (sky.surfaceWaterLayout.w > 0.5 || climateWet > 0.001) {
        SurfaceWaterShading sw = sampleSurfaceWaterShading(fragPosWorld);
        if (sky.surfaceWaterLayout.w > 0.5) {
            float intrinsicWater = clamp(c0.water * w.x + c1.water * w.y +
                                         c2.water * w.z, 0.0, 1.0);
            surfaceWaterWetness = clamp(max(surfaceWaterWetness, sw.wetness) +
                                        intrinsicWater * 0.35, 0.0, 1.0);
            surfaceWaterPuddle = sw.puddle;
        } else {
            sw.depth = 0.0;
            sw.wetness = 0.0;
            sw.puddle = 0.0;
            sw.ripple = 0.0;
            sw.depthScale = 1.0;
            sw.rippleXZ = vec2(0.0);
        }
        if (surfaceWaterWetness > 0.001 || sw.puddle > 0.001) {
            // Material-specific wet response: porous/rough surfaces (soil,
            // grass, organic ground) darken more and keep a higher wet
            // roughness; dense stone/rock/sand take a glossier film.
            float dryRough = clamp(roughnessValue, 0.0, 1.0);
            float porous = clamp(dryRough * 0.85 + 0.10, 0.0, 1.0);
            float wetland = clamp(surfaceWaterWetness, 0.0, 1.0);
            float darken = mix(1.0, mix(0.68, 0.46, porous), wetland * 0.85);
            vec3 wetTint = vec3(0.92, 0.95, 1.0);
            albedoColor = mix(albedoColor, albedoColor * darken * wetTint,
                              clamp(wetland * 0.85 + sw.puddle * 0.15, 0.0, 1.0));
            float wetRoughness = mix(0.05, 0.24, porous);
            roughnessValue = mix(roughnessValue, wetRoughness,
                                 clamp(wetland * 0.85 + sw.puddle * 0.2, 0.0, 1.0));
            if (sw.puddle > 0.001) {
                float deep = clamp(sw.depth / max(sw.depthScale * 4.0, 1e-4), 0.0, 1.0);
                vec3 waterAbsorb = vec3(0.045, 0.075, 0.10);
                albedoColor = mix(albedoColor, albedoColor * waterAbsorb * 5.0,
                                  sw.puddle * (0.35 + 0.35 * deep));
                roughnessValue = mix(roughnessValue, 0.02, sw.puddle);
                worldNormal = normalize(worldNormal +
                    vec3(sw.rippleXZ.x, 0.0, sw.rippleXZ.y) * sw.puddle);
            }
            // Keep the material reflection strength path aware of wetness.
            c0.reflectionStrength = mix(c0.reflectionStrength, max(c0.reflectionStrength, 0.42),
                                        surfaceWaterWetness * 0.5);
            c1.reflectionStrength = mix(c1.reflectionStrength, max(c1.reflectionStrength, 0.42),
                                        surfaceWaterWetness * 0.5);
            c2.reflectionStrength = mix(c2.reflectionStrength, max(c2.reflectionStrength, 0.42),
                                        surfaceWaterWetness * 0.5);
        }
    }

    // ── Painted river surface overlay ────────────────────────────────────
    // RiverPaintBrush preserves the underlying terrain material and writes
    // the reserved HSV marker (-720, 4, 4). Composite the flowing procedural
    // water over the sampled terrain shading before lighting, GI publication
    // and reflections consume albedo/normal/roughness/reflection strength.
    bool riverSurfaceOverlay = false;
    if (riverSurfaceMarkerPresent(hsvColor)) {
        riverSurfaceOverlay = true;
        const float riverMask = riverSurfaceHsvMask(hsvColor);
        const RiverSurfaceResult river = riverSurfaceShadeDefault(
            albedoColor, worldNormal, geomN, fragPosWorld,
            normalize(ubo.viewPosition - fragPosWorld),
            roughnessValue,
            clamp(c0.reflectionStrength * w.x + c1.reflectionStrength * w.y +
                  c2.reflectionStrength * w.z, 0.0, 1.0),
            sky.windTime, riverMask);
        albedoColor = river.albedo;
        worldNormal = river.normal;
        roughnessValue = river.roughness;
        c0.reflectionStrength = c1.reflectionStrength = c2.reflectionStrength =
            river.reflectionStrength;
        c0.specularParams.x = max(c0.specularParams.x, river.specularStrength);
        c1.specularParams.x = max(c1.specularParams.x, river.specularStrength);
        c2.specularParams.x = max(c2.specularParams.x, river.specularStrength);
        hsvColor = vec3(0.0, 0.5, 0.5); // consume the marker tint
    }

    // ── Scene-owned lighting ─────────────────────────────────────────────
    // The UBO carries every enabled light of the scene being rendered. The
    // legacy single-sun fields hold its first enabled directional, so the sky,
    // environment-reflection and raster paths keep their fast path; direct
    // shading below iterates the full directional + point set.
    vec3 toLight = -normalize(ubo.lightDirection);
    // Phase 9 environmental lighting: LUT extinction attenuates the primary
    // directional sun and the ambient term receives the physical sky tint.
    vec3 sunAtmo = atmosphereSunAttenuation(toLight, fragPosWorld.y);
    vec3 ambientAtmo = atmosphereAmbientTint(toLight, fragPosWorld.y);
    float NdotL = max(dot(worldNormal, toLight), 0.0);

    // Primary directional visibility, kept for the shadow debug views. The
    // actual march happens once in the unified light loop below; this variable
    // is filled with that loop's primary-light result.
    float shadow = 0.0;
    if (ubo.lightCounts.x > 0u && NdotL <= 0.01) {
        shadow = 1.0;
    }
    float totalShadow = 0.0;
    // Volumetric cloud shadows: project the fragment along the scene's primary
    // sun onto the three cloud slabs. Clouds only attenuate that sun, not local
    // point lights. Moonlight reuses the same shared transmittance along the
    // physical Moon direction (clouds never dim ambient terms).
    float cloudShadow = 0.0;
    if (ubo.lightCounts.x > 0u && (sky.cloudsEnabled != 0u) && NdotL > 0.01) {
        cloudShadow = cloudShadowAt(fragPosWorld);
    }
    const bool moonLightOn = ubo.moonLight.directionEnabled.w > 0.5;
    const vec3 toMoon = moonLightOn
        ? -normalize(ubo.moonLight.directionEnabled.xyz)
        : vec3(0.0, 1.0, 0.0);
    float moonCloudShadow = 0.0;
    if (moonLightOn && ubo.moonLight.colorShadow.w > 0.5 &&
        (sky.cloudsEnabled != 0u) && dot(worldNormal, toMoon) > 0.01) {
        moonCloudShadow = 1.0 - cloudSunTransmittance(fragPosWorld, toMoon);
    }

    // Blend material parameters (ambient/specular) by barycentric weights.
    // Each corner already blended the parameters of its own hierarchical mix,
    // so rock->grass seams keep the correct ambient/roughness response instead
    // of inheriting the dominant material's constants.
    vec4 blendedMatFlags = c0.materialFlags * w.x + c1.materialFlags * w.y + c2.materialFlags * w.z;
    vec4 blendedRA = c0.roughnessAOParams * w.x + c1.roughnessAOParams * w.y + c2.roughnessAOParams * w.z;
    
    float useAOf = blendedRA.z;
    float aoFactor = blendedRA.y;
    float roughnessFactor = blendedRA.x;
    
    float aoBlend = (useAOf > 0.5 && aoEnabled) ? ambientOcclusion : 1.0;
    aoBlend = mix(1.0, aoBlend, aoFactor);
    vec3 ambient = albedoColor * blendedMatFlags.z * aoBlend * ambientAtmo;

    // Publish the inputs of the one-bounce diffuse GI term. The octree entry
    // point adds the bounce once after this function returns (see
    // RaymarchShadeBody), so the GI march is not cloned into every
    // shadeSolidSurface() call site. The raster path compiles this out.
#ifdef SOLID_INDIRECT_DIFFUSE
    fragIndirectAlbedo = albedoColor;
    fragIndirectNormal = normalize(worldNormal);
    fragIndirectAO = aoBlend;
#endif

    // Specular parameters shared by every light. Gate specular on NdotL to
    // prevent non-physical specular on dark-side surfaces (normal-mapped
    // worldNormal can make NdotL == 0 while still reflecting toward the
    // viewer). Clamp shininess to >= 1.0 so pow(x, 0) == 1 never fires.
    vec3 viewDir = normalize(ubo.viewPosition - fragPosWorld);
    vec4 blendedSpec = c0.specularParams * w.x + c1.specularParams * w.y + c2.specularParams * w.z;
    float shininess = max(blendedSpec.y, 1.0);
    // Roughness modulates specular exponent: 0 = smooth (glossy), 1 = rough.
    float specPower = mix(shininess, 1.0, roughnessValue * roughnessFactor);
    specPower = max(specPower, 1.0);

    vec3 directDiffuse = vec3(0.0);
    vec3 directSpecular = vec3(0.0);

#ifdef OCTREE_AUTOMOTIVE_PBR
    float autoMicro = 0.0;
    // Automotive surface record: built from the resolved/weighted channels so
    // snow/wetness overlays above remain coherent if ever applied.
    AutomotiveMaterial autoMat;
    autoMat.albedo = clamp(albedoColor, 0.0, 1.0);
    autoMat.metallic = clamp(metallicValue, 0.0, 1.0);
    autoMat.roughness = clamp(roughnessValue, 0.02, 1.0);
    autoMat.clearcoat = clamp(autoClearcoatWeight, 0.0, 1.0);
    autoMat.clearcoatRoughness = clamp(autoClearcoatRough, 0.02, 1.0);
    autoMat.f0 = clamp(autoF0, 0.0, 0.16);
    autoMat.transmission = clamp(autoTransmission, 0.0, 1.0);
    autoMat.opacity = clamp(albedoOpacity, 0.05, 1.0);
    autoMat.thickness = max(autoThickness, 0.0);
    autoMat.microVariation = clamp(autoMicroAmount, 0.0, 1.0);
    autoMat.emission = max(emissiveValue, vec3(0.0));
    autoMat.emissionIntensity = 0.0;
    const float autoPixelWorld = rmPixelWorldSize(
        length(fragPosWorld - ubo.viewPosition));
    autoMicro = autoShade
        ? autoMicroVariation(fragPosWorldNotDisplaced,
                             autoMat.microVariation, autoPixelWorld)
        : 0.0;
#endif

    // Directional lights. Index 0 is the scene's primary sun and is the only
    // one that receives the volumetric cloud shadow (the cloud model is
    // authored for that direction). Each light owns its shadow opt-in.
    // Host-side packing guarantees directionalCount <= LIGHT_MAX_DIRECTIONAL
    // and pointCount <= LIGHT_MAX_POINT. Do NOT wrap these in min(count, const):
    // that gives the driver a compile-time trip bound and it may unroll the
    // loop, duplicating the (very large) shadow march per light.
    uint directionalCount = ubo.lightCounts.x;
    uint pointCount = ubo.lightCounts.y;
    uint lightCount = directionalCount + pointCount + (moonLightOn ? 1u : 0u);
    float moonShadowVisibility = 0.0;

    // Publish the sampled opacity for the visibility tests inside this shading
    // call (shadow and GI weights are bounded by the layer's visible weight).
    rmShadeOpacity = albedoOpacity;

    // One shared loop for all scene directional/point lights plus the derived
    // Moon directional entry. Keeping a single solidShadowTraceRange call site
    // is deliberate: the SDF shadow march is the largest inlined helper in this
    // module, and cloning it per type made RADV cold compile much slower.
    for (uint i = 0u; i < lightCount; ++i) {
        vec3 L;
        vec3 radiance;
        float shadowMaxT = 0.0;
        float lightSoftness = ubo.shadowSoftness;
        bool castShadows = false;
        bool primaryDirectional = false;
        bool moonDirectional = false;

        if (i < directionalCount) {
            DirectionalLightData light = ubo.directionalLights[i];
#ifndef OCTREE_NO_PROCEDURAL_SDF
            const float spotFactor =
                sceneDirectionalSpotFactor(light, fragPosWorld, L) *
                sceneDirectionalSpotLiveGain(light);
            radiance = light.colorShadow.rgb * spotFactor;
            castShadows = light.colorShadow.w > 0.5 && spotFactor > 0.001;
#else
            L = -normalize(light.directionEnabled.xyz);
            radiance = light.colorShadow.rgb;
            castShadows = light.colorShadow.w > 0.5;
#endif
            primaryDirectional = (i == 0u);
            shadowMaxT = (ubo.shadowMaxDistance > 0.0)
                ? min(ubo.shadowMaxDistance, max(ubo.farPlane, 1.0))
                : max(ubo.farPlane, 1.0);
        } else if (i == directionalCount && moonLightOn) {
            DirectionalLightData light = ubo.moonLight;
            L = -normalize(light.directionEnabled.xyz);
            radiance = light.colorShadow.rgb;
            castShadows = light.colorShadow.w > 0.5;
            lightSoftness = light.params.y;
            moonDirectional = true;
            shadowMaxT = (ubo.shadowMaxDistance > 0.0)
                ? min(ubo.shadowMaxDistance, max(ubo.farPlane, 1.0))
                : max(ubo.farPlane, 1.0);
        } else {
            uint pointIndex = i - directionalCount - (moonLightOn ? 1u : 0u);
            PointLightData light = ubo.pointLights[pointIndex];
            vec3 delta = light.positionRange.xyz - fragPosWorld;
            float distanceSquared = dot(delta, delta);
            if (distanceSquared < 1.0e-8) continue;
            float distanceToLight = sqrt(distanceSquared);
            float range = light.positionRange.w;
            if (range > 0.0 && distanceToLight > range) continue;
            L = delta / distanceToLight;
            radiance = light.colorShadow.rgb *
                       sceneLightAttenuation(light.attenuation.xyz,
                                             distanceToLight);
            castShadows = light.colorShadow.w > 0.5;
            shadowMaxT = max(distanceToLight - 1.0e-3, 0.0);
        }

        float ndl = max(dot(worldNormal, L), 0.0);
        if (ndl <= 0.0) continue;

        float visibility = 0.0;
        if (ubo.shadowsEnabled != 0u && castShadows && shadowMaxT > 0.0) {
#ifdef SOLID_SHADOW_TRACE
            int shadowHint = 0;
            float shadowWeight = rmLayerRemainingT * rmShadeOpacity * ndl *
                max(max(radiance.r, radiance.g), radiance.b);
#ifdef RAY_VISIBILITY_GLSL
            visibility = solidShadowTraceRange(fragPosWorld, worldNormal, L,
                                               shadowMaxT, RV_CLASS_SHADOW,
                                               shadowWeight, lightSoftness,
                                               shadowHint);
#else
            visibility = solidShadowTraceRange(fragPosWorld, worldNormal, L,
                                               shadowMaxT, lightSoftness,
                                               shadowHint);
#endif
#endif
        }
        if (primaryDirectional) {
            radiance *= sunAtmo;
            shadow = visibility;
            visibility = 1.0 - (1.0 - visibility) * (1.0 - cloudShadow);
        } else if (moonDirectional) {
            visibility = 1.0 - (1.0 - visibility) * (1.0 - moonCloudShadow);
        }
        float lit = 1.0 - visibility;
        if (moonDirectional) moonShadowVisibility = lit;
#ifdef OCTREE_AUTOMOTIVE_PBR
        if (autoShade) {
            // Energy-conscious automotive base + clearcoat direct lighting.
            const vec3 autoLobe =
                autoEvaluateDirect(autoMat, worldNormal, viewDir, L,
                                   albedoColor, autoMicro);
            directSpecular += radiance * lit * ndl * autoLobe;
        } else {
#endif
            directDiffuse += albedoColor * radiance * ndl * lit;
            vec3 reflectDir = reflect(-L, worldNormal);
            float spec = (ndl > 0.0) ? pow(max(dot(viewDir, reflectDir), 0.0), specPower) : 0.0;
            // Contact/cavity occlusion also attenuates direct specular; the
            // diffuse term keeps its own albedo/AO energy.
            directSpecular += radiance * spec * lit * blendedSpec.x *
                              mix(1.0, aoBlend, 0.55);
#ifdef OCTREE_AUTOMOTIVE_PBR
        }
#endif
    }
    totalShadow = 1.0 - (1.0 - shadow) * (1.0 - cloudShadow);

    // Lightning: distant directional flash illuminates albedo + specular (and
    // the reflection below) with zero cost when no strike is active.
    directDiffuse += lightningSurfaceLighting(worldNormal, viewDir, albedoColor,
                                              specPower);

    // Environment reflection: procedural sky gradient plus the cheap
    // single-sample cloud approximation, evaluated along the mirror direction.
    // Terrain is SDF raymarched, so there is no rasterized scene color to
    // trace against; the sky is the environment for every reflective surface.
    vec3 envReflection = vec3(0.0);
    float blendedRefStrength = 0.0;
    float envFresnelFactor = 0.0;
    if (ubo.cubemapCapture == 0u && ubo.reflectionsEnabled != 0u) {
        blendedRefStrength = c0.reflectionStrength * w.x + c1.reflectionStrength * w.y + c2.reflectionStrength * w.z;
        if (surfaceWaterPuddle > 0.001) {
            blendedRefStrength = mix(blendedRefStrength, 1.0,
                                     clamp(surfaceWaterPuddle * 0.92, 0.0, 1.0));
        } else if (surfaceWaterWetness > 0.001) {
            blendedRefStrength = mix(blendedRefStrength,
                                     max(blendedRefStrength, 0.55),
                                     surfaceWaterWetness * 0.55);
        }
        // Wet snow adds a thin water-like Fresnel sheen; dry snow keeps the
        // underlying material's reflection strength unchanged.
        if (snowWetAmount > 0.0) {
            blendedRefStrength = mix(blendedRefStrength,
                                     max(blendedRefStrength, 0.50),
                                     snowWetAmount);
        }
        // Skip non-reflective surfaces (the mix factor below collapses to zero).
        if (blendedRefStrength > 1e-4) {
#ifdef OCTREE_AUTOMOTIVE_PBR
            if (autoShade) {
                vec3 reflN = normalize(worldNormal);
                vec3 reflV = normalize(viewDir);
                float roughAuto = clamp(roughnessValue * roughnessFactor, 0.0, 1.0);
                vec3 reflDir = reflect(-reflV, reflN);
                vec3 reflD = normalize(reflDir);
                vec3 skyApprox = atmosphereSkyEnvironment(
                    reflD, toLight, fragPosWorld.y);
                vec3 skyAverage = mix(sky.horizonColor, sky.zenithColor, 0.5) *
                                  (0.70 + 0.30 * aoBlend);
                skyApprox = mix(skyApprox, skyAverage,
                                clamp(roughAuto, 0.0, 1.0) * 0.72);
                skyApprox *= aoBlend;
                if (sky.cloudsEnabled != 0u) {
                    float reflDay = smoothstep(-0.2, 0.2, -ubo.lightElevation);
                    skyApprox += cloudApproxForReflection(reflD,
                        normalize(-ubo.lightDirection), reflDay) *
                        aoBlend * (1.0 - roughAuto * 0.5);
                }
                skyApprox += lightningSkyRadiance(reflD);
                envReflection = autoEvaluateEnvironment(
                    autoMat, normalize(worldNormal), viewDir, skyApprox,
                    skyAverage, albedoColor, autoMicro);
                envFresnelFactor = 1.0;
            } else {
#endif

            vec3 reflN = normalize(surfaceWaterPuddle > 0.001 ||
                                   surfaceWaterWetness > 0.001 ||
                                   riverSurfaceOverlay
                                       ? worldNormal : fragNormal);
            vec3 reflV = normalize(viewDir);
            float cosTheta = clamp(dot(reflN, reflV), 0.0, 1.0);
#ifdef OCTREE_NO_PROCEDURAL_SDF
            float fresnel = 0.04 + 0.96 * pow(1.0 - cosTheta, 5.0);
#endif
            float rough = clamp(roughnessValue * roughnessFactor, 0.0, 1.0);
            vec3 reflDir = reflect(-reflV, reflN);
            vec3 reflD = normalize(reflDir);
            vec3 skyApprox = atmosphereSkyEnvironment(
                reflD, toLight, fragPosWorld.y);
            // Rough-lobe prefilter approximation: blend the mirror sample
            // toward the average sky/horizon radiance as roughness rises
            // instead of multiplying the reflection away to zero. This keeps
            // broad rough-surface energy while smoothing the sky gradient.
            vec3 skyAverage = mix(sky.horizonColor, sky.zenithColor, 0.5) *
                              (0.70 + 0.30 * aoBlend);
            skyApprox = mix(skyApprox, skyAverage, clamp(rough, 0.0, 1.0) * 0.72);
            skyApprox *= aoBlend;
            if (sky.cloudsEnabled != 0u) {
                float reflDay = smoothstep(-0.2, 0.2, -ubo.lightElevation);
                skyApprox += cloudApproxForReflection(reflD,
                    normalize(-ubo.lightDirection), reflDay) *
                    aoBlend * (1.0 - rough * 0.5);
            }
            skyApprox += lightningSkyRadiance(reflD);
            // Metals tint their environment reflection by the base albedo;
            // dielectric/glass reflections remain untinted.
#ifndef OCTREE_NO_PROCEDURAL_SDF
            vec3 metalTint = mix(vec3(1.0),
                clamp(albedoColor * 1.6 + vec3(0.12), 0.0, 1.0),
                clamp(metallicValue * 0.72, 0.0, 0.72));
            envReflection = skyApprox * metalTint;
            envFresnelFactor = sceneReflectionMix(
                blendedRefStrength, metallicValue, rough, cosTheta,
                clamp(aoBlend, 0.0, 1.0));
#else
            envReflection = skyApprox;
            envFresnelFactor = mix(fresnel, 1.0, clamp(blendedRefStrength, 0.0, 1.0))
                * mix(1.0, 0.28, clamp(rough, 0.0, 1.0));
#endif
        
#ifdef OCTREE_AUTOMOTIVE_PBR
            }
#endif
        }
    }

    // ── Unified debug views (IDs shared with the water path) ──
    // Canonical IDs live in includes/DebugModes.glsl (mirror of
    // src/render/gpu/includes/debug/DebugMode.hpp). Water-only views (sky/refraction/
    // noise/displacement/thickness/absorption/caustics/depth/compose) fall
    // through to normal shading here; 0 = normal render.
    int debugMode = ubo.debugMode;
    if (debugMode >= DEBUG_MODE_SURFACE_EFFECT_STACK &&
        debugMode <= DEBUG_MODE_SURFACE_EFFECT_RAY_CONSISTENCY) {
        vec3 seCol = vec3(0.0);
        if (debugMode == DEBUG_MODE_SURFACE_EFFECT_STACK) {
            float layerActive = clamp(gSeActiveLayerCount / 8.0, 0.0, 1.0);
            float layerEval = clamp(gSeEvaluatedLayerCount / 8.0, 0.0, 1.0);
            float geo = fragDisplacementBound > 0.0 ? 1.0 : 0.0;
            seCol = vec3(layerActive, layerEval, geo);
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_LAYER_MASK ||
                   debugMode == DEBUG_MODE_SURFACE_EFFECT_COVERAGE) {
            seCol = vec3(clamp(gSeLastCoverage, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_MASK_DISTANCE) {
            float d = clamp(0.5 + 0.5 * gSeLastMaskDistance, 0.0, 1.0);
            seCol = vec3(d, 1.0 - d, 0.25);
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_SCRATCH) {
            seCol = vec3(clamp(gSeScratchField, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_EROSION) {
            seCol = vec3(clamp(gSeErosionField, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_CRACKS) {
            seCol = vec3(clamp(gSeCrackField, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_POLISH) {
            seCol = vec3(clamp(gSePolishMask, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_ADDITIONAL_MATERIAL) {
            seCol = clamp(gSeAdditionalAlbedo * max(gSeAdditionalWeight, 0.15),
                          0.0, 1.0);
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_ALBEDO) {
            seCol = clamp(albedoColor, 0.0, 1.0);
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_NORMAL) {
            seCol = normalize(worldNormal) * 0.5 + 0.5;
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_ROUGHNESS) {
            seCol = vec3(clamp(roughnessValue, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_HEIGHT) {
            seCol = vec3(clamp(0.5 + composedHeight * 8.0, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_AO) {
            seCol = vec3(clamp(ambientOcclusion, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_LOD) {
            float evalRatio = gSeActiveLayerCount > 0.0
                ? clamp(gSeEvaluatedLayerCount / gSeActiveLayerCount, 0.0, 1.0)
                : 0.0;
            seCol = vec3(evalRatio, clamp(gSeLastCoverage, 0.0, 1.0),
                         clamp(gSeActiveLayerCount / 8.0, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_GEOMETRIC_DISPLACEMENT) {
            float b = clamp(fragDisplacementBound * 20.0, 0.0, 1.0);
            seCol = vec3(b, b > 0.001 ? 1.0 : 0.0,
                         clamp(fragShadowBias * 100.0, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_COMBINED_FIELD) {
            float b = clamp(fragDisplacementBound * 20.0, 0.0, 1.0);
            seCol = vec3(b, clamp(fragSdfAO, 0.0, 1.0),
                         clamp(1.0 - fragSdfAO, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_LIPSCHITZ ||
                   debugMode == DEBUG_MODE_SURFACE_EFFECT_CLEARANCE) {
            seCol = vec3(clamp(fragDisplacementBound * 10.0, 0.0, 1.0),
                         clamp(fragSdfAO, 0.0, 1.0),
                         clamp(fragShadowBias * 80.0, 0.0, 1.0));
        } else if (debugMode == DEBUG_MODE_SURFACE_EFFECT_RAY_CONSISTENCY) {
            float evalRatio = gSeActiveLayerCount > 0.0
                ? clamp(gSeEvaluatedLayerCount / gSeActiveLayerCount, 0.0, 1.0)
                : 0.0;
            seCol = vec3(evalRatio,
                         fragDisplacementBound > 0.0 ? 1.0 : 0.0,
                         clamp(fragSdfAO, 0.0, 1.0));
        }
        outColor = vec4(seCol, 1.0);
        return;
    }
    // Procedural Texture Lab preview modes. All values come from the same
    // shader-side composition evaluator used by the final render.
    if (debugMode == DEBUG_MODE_LAB_METALLIC) {
        outColor = vec4(vec3(metallicValue), 1.0);
        return;
    }
#ifndef OCTREE_NO_PROCEDURAL_SDF
    const bool labPreviewMode =
        debugMode == DEBUG_MODE_LAB_HEIGHT_RELIEF ||
        debugMode == DEBUG_MODE_LAB_MATERIAL_DISTRIBUTION ||
        debugMode == DEBUG_MODE_LAB_SDF_GEOMETRY ||
        debugMode == DEBUG_MODE_LAB_NOISE_VISUALIZATION;
    const bool sdfDiagMode =
        debugMode >= DEBUG_MODE_SDF_COMBINED && debugMode <= DEBUG_MODE_SDF_SEAM;
    if (labPreviewMode ||
        (sdfDiagMode && proc3IsLabBrush(texIndices.x) &&
         proc3BrushEnabled(texIndices.x))) {
        if (proc3IsLabBrush(texIndices.x)) {
            ProcLabDebug ld = procLabDebugSample(
                texIndices.x, fragPosWorldNotDisplaced, fragUVScale0, 1.0);
            if (sdfDiagMode) {
                if (debugMode == DEBUG_MODE_SDF_NORMAL) {
                    outColor = vec4(normalize(worldNormal) * 0.5 + 0.5, 1.0);
                } else if (debugMode == DEBUG_MODE_SDF_DISTANCE ||
                           debugMode == DEBUG_MODE_SDF_GEOMETRIC_RELIEF) {
                    outColor = vec4(
                        vec3(clamp(0.5 + 0.5 * ld.relief, 0.0, 1.0)), 1.0);
                } else if (debugMode == DEBUG_MODE_SDF_WIREFRAME ||
                           debugMode == DEBUG_MODE_SDF_COMBINED) {
                    outColor = vec4(mix(vec3(0.08, 0.10, 0.14),
                                        vec3(0.95, 0.80, 0.30),
                                        ld.contour * 0.85), 1.0);
                } else {
                    outColor = vec4(clamp(ld.distributionColor, 0.0, 1.0), 1.0);
                }
                return;
            }
            if (debugMode == DEBUG_MODE_LAB_MATERIAL_DISTRIBUTION) {
                outColor = vec4(clamp(ld.distributionColor, 0.0, 1.0), 1.0);
            } else if (debugMode == DEBUG_MODE_LAB_NOISE_VISUALIZATION) {
                float n = clamp(ld.noise, 0.0, 1.0);
                outColor = vec4(vec3(n), 1.0);
            } else {
                float t = clamp(0.5 + 0.5 * ld.relief, 0.0, 1.0);
                vec3 heat = mix(vec3(0.02, 0.10, 0.62), vec3(0.10, 0.82, 0.24),
                                clamp(t * 2.0, 0.0, 1.0));
                heat = mix(heat, vec3(0.95, 0.22, 0.04),
                           clamp(t * 2.0 - 1.0, 0.0, 1.0));
                if (debugMode == DEBUG_MODE_LAB_SDF_GEOMETRY) {
                    heat = mix(heat,
                               mix(vec3(0.10, 0.22, 0.26),
                                   vec3(0.80, 0.55, 0.18),
                                   ld.dominantCellHash),
                               0.18);
                    heat = mix(heat, vec3(1.0), ld.contour * 0.75);
                }
                outColor = vec4(heat, 1.0);
            }
            return;
        }
        if (debugMode == DEBUG_MODE_LAB_MATERIAL_DISTRIBUTION ||
            debugMode == DEBUG_MODE_LAB_NOISE_VISUALIZATION) {
            outColor = vec4(0.05, 0.05, 0.07, 1.0);
        } else if (debugMode == DEBUG_MODE_LAB_HEIGHT_RELIEF) {
            float h = clamp(roughnessValue, 0.0, 1.0);
            outColor = vec4(vec3(h), 1.0);
        } else {
            outColor = vec4(normalize(worldNormal) * 0.5 + 0.5, 1.0);
        }
        return;
    }
#else
    if (debugMode == DEBUG_MODE_LAB_HEIGHT_RELIEF ||
        debugMode == DEBUG_MODE_LAB_MATERIAL_DISTRIBUTION ||
        debugMode == DEBUG_MODE_LAB_SDF_GEOMETRY ||
        debugMode == DEBUG_MODE_LAB_NOISE_VISUALIZATION) {
        outColor = debugMode == DEBUG_MODE_LAB_HEIGHT_RELIEF
            ? vec4(vec3(clamp(roughnessValue, 0.0, 1.0)), 1.0)
            : vec4(normalize(worldNormal) * 0.5 + 0.5, 1.0);
        return;
    }
#endif
    if (debugMode == DEBUG_MODE_SCENE_DEPTH) {
        // Linear eye-space depth / far (white = far/clear). Shows whether the
        // opaque pass actually writes the terrain (e.g. the lake bed) behind
        // the water.
        float nearP = max(ubo.nearPlane, 1e-4);
        float farP = max(ubo.farPlane, nearP + 1.0);
        float zEye = (nearP * farP) / (farP - gl_FragCoord.z * (farP - nearP));
        outColor = vec4(vec3(clamp(zEye / farP, 0.0, 1.0)), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_SHADING_NORMAL) {
        // Final material-perturbed normal actually used for lighting.
        vec3 nm = normalize(worldNormal);
        outColor = vec4(nm * 0.5 + 0.5, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_GEOMETRIC_NORMAL) {
        // Interpolated base-surface normal before material perturbation.
        outColor = vec4(normalize(N) * 0.5 + 0.5, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_FACE_NORMAL) {
        // Rasterizer-visible facet normal from screen-space derivatives.
        vec3 fn = normalize(cross(dFdy(fragPosWorld), dFdx(fragPosWorld)));
        outColor = vec4(fn * 0.5 + 0.5, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_ALBEDO) {
        outColor = vec4(albedoColor, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_NORMAL_MAP) {
        // Raw normal-map samples at each corner's dominant mapped UV, blended
        // by barycentric weights. A corner whose material selects an active
        // surface mapping uses that corner's mapped coordinate.
        vec2 nuv0 = dominantMappingUV(mw0, uv0X, uv0Y, uv0Z);
        vec2 nuv1 = dominantMappingUV(mw1, uv1X, uv1Y, uv1Z);
        vec2 nuv2 = dominantMappingUV(mw2, uv2X, uv2Y, uv2Z);
        if (mappingUsesTriplanar(texTypes.x)) {
            const uint m0 = surfaceMappingModeForMaterial(texIndices.x);
            if (surfaceMappingModeSelected(m0)) {
                const SurfaceMappingResult s0 = surfaceMappingGetForMode(m0);
                if (s0.valid > 0.5) nuv0 = s0.uv * fragUVScale0;
            }
        }
        if (mappingUsesTriplanar(texTypes.y)) {
            const uint m1 = surfaceMappingModeForMaterial(texIndices.y);
            if (surfaceMappingModeSelected(m1)) {
                const SurfaceMappingResult s1 = surfaceMappingGetForMode(m1);
                if (s1.valid > 0.5) nuv1 = s1.uv * fragUVScale1;
            }
        }
        if (mappingUsesTriplanar(texTypes.z)) {
            const uint m2 = surfaceMappingModeForMaterial(texIndices.z);
            if (surfaceMappingModeSelected(m2)) {
                const SurfaceMappingResult s2 = surfaceMappingGetForMode(m2);
                if (s2.valid > 0.5) nuv2 = s2.uv * fragUVScale2;
            }
        }
        vec3 rn0 = texture(normalArray, vec3(nuv0, float(brushLayer(texIndices.x)))).rgb;
        vec3 rn1 = texture(normalArray, vec3(nuv1, float(brushLayer(texIndices.y)))).rgb;
        vec3 rn2 = texture(normalArray, vec3(nuv2, float(brushLayer(texIndices.z)))).rgb;
        outColor = vec4(rn0 * w.x + rn1 * w.y + rn2 * w.z, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_HEIGHT_MAP) {
        // Final height/bump sample driving displacement. Triplanar materials
        // keep the world-space triplanar fetch unless their per-material
        // mapping mode has a valid mapped coordinate; every other mapping
        // mode samples at its dominant mapped UV.
        vec2 huv0 = dominantMappingUV(mw0, uv0X, uv0Y, uv0Z);
        vec2 huv1 = dominantMappingUV(mw1, uv1X, uv1Y, uv1Z);
        vec2 huv2 = dominantMappingUV(mw2, uv2X, uv2Y, uv2Z);
        bool hm0 = false, hm1 = false, hm2 = false;
        if (mappingUsesTriplanar(texTypes.x)) {
            const uint m0 = surfaceMappingModeForMaterial(texIndices.x);
            if (surfaceMappingModeSelected(m0)) {
                const SurfaceMappingResult s0 = surfaceMappingGetForMode(m0);
                if (s0.valid > 0.5) { hm0 = true; huv0 = s0.uv * fragUVScale0; }
            }
        }
        if (mappingUsesTriplanar(texTypes.y)) {
            const uint m1 = surfaceMappingModeForMaterial(texIndices.y);
            if (surfaceMappingModeSelected(m1)) {
                const SurfaceMappingResult s1 = surfaceMappingGetForMode(m1);
                if (s1.valid > 0.5) { hm1 = true; huv1 = s1.uv * fragUVScale1; }
            }
        }
        if (mappingUsesTriplanar(texTypes.z)) {
            const uint m2 = surfaceMappingModeForMaterial(texIndices.z);
            if (surfaceMappingModeSelected(m2)) {
                const SurfaceMappingResult s2 = surfaceMappingGetForMode(m2);
                if (s2.valid > 0.5) { hm2 = true; huv2 = s2.uv * fragUVScale2; }
            }
        }
        float h0 = 0.0;
        float h1 = 0.0;
        float h2 = 0.0;
        if (w.x > 0.0) {
            h0 = hm0
                ? sampleSurfaceMappedHeight(texIndices.x, huv0, 0.0, false)
                : (mappingUsesTriplanar(texTypes.x)
                    ? sampleHeightTriplanar(fragPosWorld, worldNormal, texIndices.x, uv)
                    : texture(heightArray, vec3(huv0, float(brushLayer(texIndices.x)))).r);
        }
        if (w.y > 0.0) {
            h1 = hm1
                ? sampleSurfaceMappedHeight(texIndices.y, huv1, 0.0, false)
                : (mappingUsesTriplanar(texTypes.y)
                    ? sampleHeightTriplanar(fragPosWorld, worldNormal, texIndices.y, uv)
                    : texture(heightArray, vec3(huv1, float(brushLayer(texIndices.y)))).r);
        }
        if (w.z > 0.0) {
            h2 = hm2
                ? sampleSurfaceMappedHeight(texIndices.z, huv2, 0.0, false)
                : (mappingUsesTriplanar(texTypes.z)
                    ? sampleHeightTriplanar(fragPosWorld, worldNormal, texIndices.z, uv)
                    : texture(heightArray, vec3(huv2, float(brushLayer(texIndices.z)))).r);
        }
        float h = h0 * w.x + h1 * w.y + h2 * w.z;
        outColor = vec4(vec3(h), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_ROUGHNESS) {
        // Roughness that actually drives the specular/mirror mix.
        outColor = vec4(vec3(clamp(roughnessValue * roughnessFactor, 0.0, 1.0)), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_AMBIENT_OCCLUSION) {
        outColor = vec4(vec3(ambientOcclusion), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_TRIPLANAR_WEIGHTS) {
        // Triplanar blend weights RGB (X/Y/Z projections).
        outColor = vec4(triW, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_MATERIAL_INDEX) {
        // Palette-blended brush/texture index: each corner's index selects a
        // color, barycentric weights blend them.
        const int PALETTE_SIZE = 16;
        const vec3 palette[PALETTE_SIZE] = vec3[](
            vec3(0.90, 0.10, 0.10), // red
            vec3(0.10, 0.90, 0.10), // green
            vec3(0.10, 0.10, 0.90), // blue
            vec3(0.90, 0.90, 0.10), // yellow
            vec3(0.90, 0.10, 0.90), // magenta
            vec3(0.10, 0.90, 0.90), // cyan
            vec3(1.00, 0.55, 0.10), // orange
            vec3(0.55, 0.35, 0.15), // brown
            vec3(0.60, 0.20, 0.80), // purple
            vec3(1.00, 0.50, 0.70), // pink
            vec3(0.70, 1.00, 0.30), // lime
            vec3(0.00, 0.45, 0.55), // teal
            vec3(0.05, 0.10, 0.35), // navy
            vec3(0.45, 0.50, 0.10), // olive
            vec3(0.60, 0.60, 0.60), // gray
            vec3(1.00, 1.00, 1.00)  // white
        );
        vec3 c0 = palette[int(mod(float(brushLayer(texIndices.x)), float(PALETTE_SIZE)) + 0.5)];
        vec3 c1 = palette[int(mod(float(brushLayer(texIndices.y)), float(PALETTE_SIZE)) + 0.5)];
        vec3 c2 = palette[int(mod(float(brushLayer(texIndices.z)), float(PALETTE_SIZE)) + 0.5)];
        outColor = vec4(c0 * w.x + c1 * w.y + c2 * w.z, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_UV) {
        outColor = vec4(uv.x, uv.y, 0.0, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_N_DOT_L) {
        outColor = vec4(vec3(NdotL), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_LIGHT_VECTOR) {
        vec3 tl = normalize(toLight);
        outColor = vec4(tl * 0.5 + 0.5, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_SHADOW) {
        // R = SDF sun visibility, G = unused (channel stability), B = combined
        // term actually shaded (sun + clouds).
        outColor = vec4(shadow, shadow, totalShadow, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_MOON_SHADOW_CONTRIBUTION) {
        // Moon directional visibility actually shaded on this surface
        // (1 = moonlit, 0 = moon shadowed / no Moonlight / N.L = 0).
        outColor = vec4(vec3(moonShadowVisibility), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_REFLECTION_COLOR) {
        // Environment reflection contribution mixed into the final color.
        outColor = vec4(envReflection * envFresnelFactor, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_REFLECTION_VECTOR) {
        vec3 rv = normalize(reflect(-viewDir, worldNormal));
        outColor = vec4(rv * 0.5 + 0.5, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_FRESNEL) {
        outColor = vec4(vec3(envFresnelFactor), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_TESS_HEAT) {
        // Tessellation-level heatmap (tess levels / 16: black = 1 inactive,
        // blue→green→red = increasing subdivision). Proves per-fragment which
        // src/geometry/materials/distances actually subdivide.
        float t = clamp(fragTessLevel.x, 0.0, 4.0);
        vec3 heat = mix(vec3(0.0), vec3(0.0, 0.0, 1.0), clamp(t * 4.0, 0.0, 1.0));
        heat = mix(heat, vec3(0.0, 1.0, 0.0), clamp((t - 0.25) * 4.0, 0.0, 1.0));
        heat = mix(heat, vec3(1.0, 0.0, 0.0), clamp((t - 0.5) * 2.0, 0.0, 1.0));
        outColor = vec4(heat, 1.0);
        return;
    }

    // ── Surface texture mapping diagnostics ─────────────────────────────
    if (debugMode >= DEBUG_MODE_SURFACE_MAPPING_CHECKERBOARD &&
        debugMode <= DEBUG_MODE_SURFACE_MAPPING_DISTORTION) {
        // Diagnostics describe the dominant corner's material mode.
        int debugBrush = texIndices.x;
        if (w.y > w.x && w.y >= w.z) debugBrush = texIndices.y;
        else if (w.z > w.x && w.z > w.y) debugBrush = texIndices.z;
        const uint debugMappingMode = surfaceMappingModeForMaterial(debugBrush);
        const SurfaceMappingResult sm = surfaceMappingGetForMode(debugMappingMode);
        const bool selected = surfaceMappingSelectedForMode(debugMappingMode);
        const bool valid = selected && sm.valid > 0.5;
        const vec3 p0 = fragPosWorldNotDisplaced;
        if (debugMode == DEBUG_MODE_SURFACE_MAPPING_CHECKERBOARD) {
            vec2 cuv;
            vec3 col;
            if (selected && !valid) {
                outColor = vec4(1.0, 0.0, 1.0, 1.0);
                return;
            }
            if (valid) {
                cuv = sm.uv;
            } else {
                // Triplanar reference: 1 m checker in the dominant world plane.
                vec3 an = abs(geomN);
                if (an.y >= an.x && an.y >= an.z) cuv = p0.xz;
                else if (an.x >= an.z) cuv = p0.zy;
                else cuv = p0.xy;
            }
            float sq = mod(floor(cuv.x) + floor(cuv.y), 2.0);
            col = mix(vec3(0.86, 0.84, 0.80), vec3(0.16, 0.24, 0.40), sq);
            vec2 f = abs(fract(cuv) - 0.5);
            float line = smoothstep(0.45, 0.50, max(f.x, f.y));
            col = mix(col, vec3(0.05), line * 0.5);
            outColor = vec4(col, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SURFACE_MAPPING_UV_DENSITY) {
            if (!valid) {
                outColor = vec4(selected ? vec3(0.8, 0.0, 0.4) : vec3(0.15), 1.0);
                return;
            }
            vec2 duvdx = dFdx(sm.uv);
            vec2 duvdy = dFdy(sm.uv);
            float d = length(duvdx) + length(duvdy);
            float tHeat = clamp(d / max(fwidth(p0).x + fwidth(p0).y, 1.0e-5), 0.0, 4.0) * 0.25;
            vec3 heat = mix(vec3(0.05, 0.05, 0.35), vec3(0.1, 0.9, 0.2), clamp(tHeat * 2.0, 0.0, 1.0));
            heat = mix(heat, vec3(0.95, 0.15, 0.05), clamp(tHeat * 2.0 - 1.0, 0.0, 1.0));
            outColor = vec4(heat, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SURFACE_MAPPING_TANGENT ||
            debugMode == DEBUG_MODE_SURFACE_MAPPING_BITANGENT ||
            debugMode == DEBUG_MODE_SURFACE_MAPPING_NORMAL) {
            if (!valid) {
                outColor = vec4(selected ? vec3(0.5, 0.0, 0.25) : vec3(0.15), 1.0);
                return;
            }
            vec3 v = debugMode == DEBUG_MODE_SURFACE_MAPPING_TANGENT ? sm.tangent
                    : (debugMode == DEBUG_MODE_SURFACE_MAPPING_BITANGENT ? sm.bitangent
                                                                          : sm.normal);
            outColor = vec4(v * 0.5 + 0.5, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SURFACE_MAPPING_SEEDS) {
            if (!selected) {
                outColor = vec4(0.15, 0.15, 0.2, 1.0);
                return;
            }
            if (!valid || sm.mode != 1.0) {
                outColor = vec4(0.8, 0.0, 0.3, 1.0);
                return;
            }
            vec3 col = surfaceMappingHashColor(sm.seedId) * 0.55;
            float d = distance(p0, sm.seedPos);
            float marker = 1.0 - smoothstep(0.8, 1.6, d);
            col = mix(col, vec3(1.0, 0.45, 0.05), marker);
            outColor = vec4(col, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SURFACE_MAPPING_CHART_ORIGINS ||
            debugMode == DEBUG_MODE_SURFACE_MAPPING_CHART_BOUNDARIES ||
            debugMode == DEBUG_MODE_SURFACE_MAPPING_CHART_OVERLAP ||
            debugMode == DEBUG_MODE_SURFACE_MAPPING_CHART_IDS) {
            if (!selected) {
                outColor = vec4(0.15, 0.15, 0.2, 1.0);
                return;
            }
            if (!valid || sm.mode != 2.0) {
                outColor = vec4(0.8, 0.0, 0.3, 1.0);
                return;
            }
            if (debugMode == DEBUG_MODE_SURFACE_MAPPING_CHART_ORIGINS ||
                debugMode == DEBUG_MODE_SURFACE_MAPPING_CHART_IDS) {
                vec3 col = surfaceMappingHashColor(sm.chartId) * 0.55;
                if (debugMode == DEBUG_MODE_SURFACE_MAPPING_CHART_ORIGINS) {
                    float cellSize = max(ubo.mappingChartGridMin.w, 1.0e-3);
                    ivec3 baseCell = ivec3(floor((p0 - ubo.mappingChartGridMin.xyz) / cellSize));
                    uint chartCount = min(ubo.mappingFlags.w, SM_MAX_CHARTS);
                    float best = 1.0e30;
                    for (int dz = -1; dz <= 1; ++dz)
                        for (int dy = -1; dy <= 1; ++dy)
                            for (int dx = -1; dx <= 1; ++dx) {
                                int gi = smChartGridIndex(baseCell + ivec3(dx, dy, dz));
                                if (gi < 0) continue;
                                uint slot = mappingGrid[gi];
                                for (int guard = 0; guard < 16 && slot != SM_EMPTY_GRID; ++guard) {
                                    if (slot >= chartCount) break;
                                    int chart = int(slot);
                                    best = min(best, distance(p0, smChartHeader(chart, 0).xyz));
                                    float nextF = smChartHeader(chart, 4).w;
                                    if (nextF < 0.0) break;
                                    slot = uint(nextF + 0.5);
                                }
                            }
                    float marker = 1.0 - smoothstep(0.8, 1.6, best);
                    col = mix(col, vec3(1.0, 0.9, 0.15), marker);
                }
                outColor = vec4(col, 1.0);
                return;
            }
            if (debugMode == DEBUG_MODE_SURFACE_MAPPING_CHART_BOUNDARIES) {
                float b = sm.chartBoundary;
                vec3 col = vec3(0.1, 0.3, 0.85);
                col = mix(col, vec3(0.95, 0.2, 0.1), smoothstep(0.75, 1.0, b));
                col = mix(col, vec3(1.0, 1.0, 1.0),
                          smoothstep(0.96, 1.0, b) * (1.0 - smoothstep(1.0, 1.02, b)));
                outColor = vec4(col, 1.0);
                return;
            }
            // Overlap: number of valid blended chart candidates.
            float t = clamp(sm.overlapWeight / 4.0, 0.0, 1.0);
            vec3 heat = mix(vec3(0.05, 0.08, 0.4), vec3(0.1, 0.9, 0.25), clamp(t * 2.0, 0.0, 1.0));
            heat = mix(heat, vec3(0.95, 0.25, 0.05), clamp(t * 2.0 - 1.0, 0.0, 1.0));
            outColor = vec4(heat, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SURFACE_MAPPING_INVALID ||
            debugMode == DEBUG_MODE_SURFACE_MAPPING_FALLBACK) {
            if (!selected) {
                outColor = vec4(0.15, 0.15, 0.2, 1.0);
                return;
            }
            if (debugMode == DEBUG_MODE_SURFACE_MAPPING_INVALID) {
                outColor = valid ? vec4(0.05, 0.45, 0.10, 1.0)
                                 : vec4(0.95, 0.05, 0.05, 1.0);
            } else {
                outColor = valid ? vec4(0.02, 0.02, 0.05, 1.0)
                                 : vec4(0.95, 0.80, 0.05, 1.0);
            }
            return;
        }
        if (debugMode == DEBUG_MODE_SURFACE_MAPPING_STEPS) {
            if (!valid) {
                outColor = vec4(selected ? vec3(0.6, 0.0, 0.2) : vec3(0.15), 1.0);
                return;
            }
            float denom = sm.mode == 1.0 ? 32.0 : 8.0;
            float t = clamp(sm.steps / denom, 0.0, 1.0);
            vec3 heat = mix(vec3(0.05, 0.05, 0.35), vec3(0.1, 0.9, 0.2), clamp(t * 2.0, 0.0, 1.0));
            heat = mix(heat, vec3(0.95, 0.15, 0.05), clamp(t * 2.0 - 1.0, 0.0, 1.0));
            outColor = vec4(heat, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SURFACE_MAPPING_CURVATURE) {
            if (!valid) {
                outColor = vec4(selected ? vec3(0.4, 0.0, 0.2) : vec3(0.15), 1.0);
                return;
            }
            float c = surfaceMappingCurvatureEstimate(p0, sm.tangent);
            float t = clamp(c / 2.0, 0.0, 1.0);
            vec3 heat = mix(vec3(0.05, 0.05, 0.35), vec3(0.1, 0.9, 0.2), clamp(t * 2.0, 0.0, 1.0));
            heat = mix(heat, vec3(0.95, 0.15, 0.05), clamp(t * 2.0 - 1.0, 0.0, 1.0));
            outColor = vec4(heat, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SURFACE_MAPPING_DISTORTION) {
            if (!valid) {
                outColor = vec4(selected ? vec3(0.4, 0.0, 0.2) : vec3(0.15), 1.0);
                return;
            }
            vec2 dux = dFdx(sm.uv);
            vec2 duy = dFdy(sm.uv);
            vec3 pdx = dFdx(p0);
            vec3 pdy = dFdy(p0);
            float wx = max(length(pdx), 1.0e-5);
            float wy = max(length(pdy), 1.0e-5);
            float sx = length(dux) / wx;
            float sy = length(duy) / wy;
            float ratio = max(sx, 1.0e-4) / max(sy, 1.0e-4);
            float norm = clamp((abs(log2(ratio)) + 0.5 * abs(sx - 1.0) +
                                0.5 * abs(sy - 1.0)) / 2.0, 0.0, 1.0);
            vec3 heat = mix(vec3(0.05, 0.35, 0.1), vec3(1.0, 0.9, 0.1), clamp(norm * 2.0, 0.0, 1.0));
            heat = mix(heat, vec3(0.95, 0.1, 0.05), clamp(norm * 2.0 - 1.0, 0.0, 1.0));
            outColor = vec4(heat, 1.0);
            return;
        }
    }

    // ── Hierarchical material mixing diagnostics ──
    if (debugMode == DEBUG_MODE_MATERIAL_GROUP) {
        int g = c0.dominantGroup;
        if (w.y > w.x && w.y >= w.z) g = c1.dominantGroup;
        else if (w.z > w.x && w.z > w.y) g = c2.dominantGroup;
        outColor = vec4(mixGroupDebugColor(g), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_GROUP_MIXER_MASK) {
        vec4 m = mixGroupVariationWeights(texIndices.x, fragPosWorldNotDisplaced, geomN, fragPosWorld.y) * w.x +
                 mixGroupVariationWeights(texIndices.y, fragPosWorldNotDisplaced, geomN, fragPosWorld.y) * w.y +
                 mixGroupVariationWeights(texIndices.z, fragPosWorldNotDisplaced, geomN, fragPosWorld.y) * w.z;
        outColor = vec4(m.rgb, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_TERRAIN_MIXER_MASK) {
        vec4 m = mixTerrainGroupWeights(texIndices.x, fragPosWorldNotDisplaced, geomN, fragPosWorld.y) * w.x +
                 mixTerrainGroupWeights(texIndices.y, fragPosWorldNotDisplaced, geomN, fragPosWorld.y) * w.y +
                 mixTerrainGroupWeights(texIndices.z, fragPosWorldNotDisplaced, geomN, fragPosWorld.y) * w.z;
        outColor = vec4(m.rgb, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_FINAL_BLEND_WEIGHTS) {
        vec4 m = c0.groupWeights * w.x + c1.groupWeights * w.y + c2.groupWeights * w.z;
        outColor = vec4(m.rgb, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_MATERIAL_VARIATION) {
        int dominant = c0.dominantMaterial;
        if (w.y > w.x && w.y >= w.z) dominant = c1.dominantMaterial;
        else if (w.z > w.x && w.z > w.y) dominant = c2.dominantMaterial;
        outColor = vec4(mixGroupDebugColor(dominant), 1.0);
        return;
    }

    // ── Forest coverage ──
    // Green where the shaded material is one of the Forest Floor Material
    // Group's packs, which is exactly what the OSM woodland brushes paint
    // (InlandWaterStamp's sibling OsmBrush: Forest_Floor_004, Ground_Forest_002,
    // Ground_Forest_003). Dark red = not forest, so the mapped woodland
    // boundary and the painted coverage can be compared with the OSM mask.
    if (debugMode == DEBUG_MODE_FOREST) {
        const float weightSum = max(w.x + w.y + w.z, 1.0e-4);
        float forest = 0.0;
        for (int i = 0; i < 3; ++i) {
            const int material = brushLayer(
                i == 0 ? texIndices.x : (i == 1 ? texIndices.y : texIndices.z));
            const float weight = i == 0 ? w.x : (i == 1 ? w.y : w.z);
            const bool isForest = (material == 67 || material == 68 ||
                                   material == 69);
            forest += isForest ? weight : 0.0;
        }
        forest = clamp(forest / weightSum, 0.0, 1.0);
        // Green = forest, dark red = outside. The green channel carries the
        // coverage so a mixed fragment reads as a blend instead of a binary.
        outColor = vec4(0.35 * (1.0 - forest), 0.15 + 0.85 * forest, 0.10, 1.0);
        return;
    }

    // ── Material-driven vegetation diagnostics ──
    // The densities are exactly the group-compatibility values the placement
    // pass consumes, so a mismatch between this view and the visible tufts
    // separates a mixing problem from a placement problem.
    if (debugMode == DEBUG_MODE_VEGETATION_GRASS_DENSITY ||
        debugMode == DEBUG_MODE_VEGETATION_BUSH_DENSITY ||
        debugMode == DEBUG_MODE_VEGETATION_GROUND_DENSITY ||
        debugMode == DEBUG_MODE_VEGETATION_TREE_DENSITY ||
        debugMode == DEBUG_MODE_VEGETATION_CANOPY ||
        debugMode == DEBUG_MODE_VEGETATION_TYPE) {
        vec4 veg = c0.vegetation * w.x + c1.vegetation * w.y + c2.vegetation * w.z;
        float canopy = c0.canopy * w.x + c1.canopy * w.y + c2.canopy * w.z;
        if (debugMode == DEBUG_MODE_VEGETATION_GRASS_DENSITY)
            outColor = vec4(vec3(veg.x), 1.0);
        else if (debugMode == DEBUG_MODE_VEGETATION_BUSH_DENSITY)
            outColor = vec4(vec3(veg.y), 1.0);
        else if (debugMode == DEBUG_MODE_VEGETATION_GROUND_DENSITY)
            outColor = vec4(vec3(veg.z), 1.0);
        else if (debugMode == DEBUG_MODE_VEGETATION_TREE_DENSITY)
            outColor = vec4(vec3(veg.w), 1.0);
        else if (debugMode == DEBUG_MODE_VEGETATION_CANOPY)
            outColor = vec4(vec3(canopy), 1.0);
        else {
            int kind = 0;
            float best = veg.x;
            if (veg.y > best) { best = veg.y; kind = 1; }
            if (veg.z > best) { best = veg.z; kind = 2; }
            if (veg.w > best) { best = veg.w; kind = 3; }
            const vec3 kinds[4] = vec3[](vec3(0.25, 0.75, 0.20),
                                         vec3(0.10, 0.45, 0.12),
                                         vec3(0.65, 0.85, 0.30),
                                         vec3(0.55, 0.35, 0.15));
            outColor = vec4(kinds[kind], 1.0);
        }
        return;
    }

    // (legacy per-corner/per-projection material debug views removed — the
    // canonical MaterialIndex / NormalMap / HeightMap / TriplanarWeights
    // views above cover them)

    // ── Visual realism diagnostics ──────────────────────────────────────
    if (debugMode == DEBUG_MODE_SNOW_WETNESS) {
        vec3 dbgN = normalize(geomN);
        float cov = snowPresence(fragPosWorld, dbgN);
        float wet = snowWetness(fragPosWorld, dbgN);
        outColor = vec4(clamp(wet, 0.0, 1.0), clamp(cov, 0.0, 1.0),
                        0.0, 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_SURFACE_WETNESS) {
        float procFilm = clamp(c0.wet * w.x + c1.wet * w.y + c2.wet * w.z,
                               0.0, 1.0);
        float procWater = clamp(c0.water * w.x + c1.water * w.y + c2.water * w.z,
                                0.0, 1.0);
        SurfaceWaterShading swDbg = sampleSurfaceWaterShading(fragPosWorld);
        float wetDbg = clamp(max(procFilm, swDbg.wetness), 0.0, 1.0);
        outColor = vec4(wetDbg, clamp(swDbg.puddle, 0.0, 1.0),
                        clamp(swDbg.ripple * 0.5 + procWater * 0.25, 0.0, 1.0), 1.0);
        return;
    }
    if (debugMode == DEBUG_MODE_VEGETATION_CLUMP) {
        outColor = vec4(vec3(clamp(vegetationClump(fragPosWorld), 0.0, 1.0)), 1.0);
        return;
    }

    // ── Universal procedural SDF diagnostics ────────────────────────────
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (debugMode >= DEBUG_MODE_SDF_COMBINED && debugMode <= DEBUG_MODE_SDF_SEAM) {
        const int dbgBrush = texIndices.x;
        if (!proc3BrushEnabled(dbgBrush)) {
            outColor = vec4(0.05, 0.05, 0.07, 1.0);
            return;
        }
        const ProceduralTextureParamsGpu pp = proc3BrushParams(dbgBrush);
        const float ws = proc3WorldScale(fragUVScale0, 1.0);
        const vec3 qd = fragPosWorldNotDisplaced * ws;
        const float tileWorld = 1.0 / max(ws, 1.0e-6);
        const int lastDbgBase = max(int(proceduralMaterialParams.length()) - 1, 0);
        const int dbgBase = clamp(brushBaseIndex(dbgBrush), 0, lastDbgBase);
        const uint dbgSeed = proceduralMaterialParams[dbgBase].header.w;
        const float rows = max(1.0, floor(pp.shapeA.x + 0.5));
        const float aspect = clamp(pp.shapeA.y, 0.2, 4.0);
        const vec3 counts = vec3(max(2.0, floor(rows * max(aspect, 0.5) + 0.5)),
                                 rows, max(2.0, floor(rows * 0.55 + 0.5)));
        const vec3 cc = qd * counts;
        const vec3 cf = fract(cc);
        const vec3 cellId = floor(cc);
        const float edgeDist = 0.5 - max(max(abs(cf.x - 0.5), abs(cf.y - 0.5)),
                                         abs(cf.z - 0.5));
        const float gridLine = 1.0 - smoothstep(0.0, 0.045, edgeDist);
        const float ch = procSdfHash3(mod(cellId, counts), float(pp.header.w % 100000u));
        const vec3 cellColor = vec3(ch, fract(ch * 7.13 + 0.17),
                                    fract(ch * 13.7 + 0.41));
        Proc3Fields df;
        Proc3Sample ds;
#ifdef OCTREE_NO_LEGACY_PROCEDURAL
        if (!surfGraphPresent(false, dbgBase)) {
            outColor = vec4(0.05, 0.05, 0.07, 1.0);
            return;
        }
        // Diagnostics need the structural field; all sample queries for the
        // SDF views share one geometry-evaluator call site.
        const bool dbgShadow = debugMode == DEBUG_MODE_SDF_SHADOW_CONSISTENCY;
        const bool dbgSeam = debugMode == DEBUG_MODE_SDF_SEAM;
        const int dbgSampleCount = dbgShadow ? 1 : (dbgSeam ? 2 : 0);
        vec3 dbgLd = vec3(0.0);
        float dbgEps = 0.0;
        vec3 dbgQs[2] = vec3[2](vec3(0.0), vec3(0.0));
        if (dbgShadow) {
            dbgLd = normalize(-ubo.lightDirection);
            dbgQs[0] = qd + dbgLd * (0.02 * max(ws, 1.0e-6));
        } else if (dbgSeam) {
            dbgEps = 0.04 / max(counts.x, 1.0);
            const float sgn = cf.x < 0.5 ? -1.0 : 1.0;
            dbgQs[0] = qd + vec3(sgn * dbgEps, 0.0, 0.0);
            dbgQs[1] = qd - vec3(sgn * dbgEps, 0.0, 0.0);
        }
        float dbgSamples[3] = float[3](0.0, 0.0, 0.0);
        for (int si = 0; si <= dbgSampleCount; ++si) {
            const vec3 sq = si == 0 ? qd : dbgQs[si - 1];
            dbgSamples[si] = procGraphEvaluateSdf(false, dbgBase, dbgSeed, sq);
        }
        const float dbgSd = dbgSamples[0];
        ProcGraphSample gdbg;
        gdbg.sd = dbgSd;
        gdbg.validity = 1.0;
        gdbg.albedo = vec3(0.5);
        gdbg.roughness = 0.7;
        gdbg.metallic = 0.0;
        gdbg.ao = 1.0;
        gdbg.water = 0.0;
        gdbg.wet = 0.0;
        gdbg.height = 0.5;
        gdbg.primaryWeight = 1.0;
        gdbg.secondaryWeight = 0.0;
        gdbg.jointWeight = 0.0;
        gdbg.accentWeight = 0.0;
        ds = procGraphSampleToProc3Convert(gdbg);
        df.sdSolid = gdbg.sd;
        df.sdAccent = gdbg.sd;
        df.sdWater = 1.0;
        df.accentMask = 0.0;
        df.gapEstimate = 0.0;
        df.bump = 0.0;
        df.cellHash = fract(float(dbgBase) * 0.137 + 0.5);
        df.macro = 0.0;
        df.accentBias = 0.0;
        df.secondaryMix = 0.0;
        df.jointMask = 0.0;
        df.strata = 0.0;
        df.motif = 0.0;
        df.waterMask = 0.0;
        df.wetMask = 0.0;
#else
        df = proc3FamilyFields(pp, qd);
        ds = proc3EvaluateFieldsLod(pp, df, qd, 0.0);
#endif
        if (debugMode == DEBUG_MODE_SDF_DISTANCE) {
            const float d = clamp(ds.relief, -1.0, 1.0);
            const vec3 col = d >= 0.0 ? mix(vec3(0.55), vec3(0.0, 1.0, 0.2), d)
                                      : mix(vec3(0.55), vec3(1.0, 0.05, 0.05), -d);
            outColor = vec4(col, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SDF_NORMAL) {
            outColor = vec4(normalize(worldNormal) * 0.5 + 0.5, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SDF_LAYERS || debugMode == DEBUG_MODE_SDF_COMPONENTS ||
            debugMode == DEBUG_MODE_SDF_MATERIAL_WEIGHTS) {
            vec3 w = vec3(clamp(ds.primaryWeight, 0.0, 1.0),
                          clamp(ds.secondaryWeight, 0.0, 1.0),
                          clamp(ds.jointWeight, 0.0, 1.0));
            w = mix(w, vec3(1.0, 0.85, 0.1), clamp(ds.accentWeight, 0.0, 1.0));
            if (debugMode == DEBUG_MODE_SDF_LAYERS) {
                w = mix(w, vec3(0.1, 0.75, 1.0), clamp(ds.water, 0.0, 1.0));
                w = mix(w, vec3(0.9, 0.95, 1.0), clamp(ds.wet * 0.5, 0.0, 0.5));
            }
            outColor = vec4(w, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SDF_REPETITION_CELLS ||
            debugMode == DEBUG_MODE_SDF_CELL_IDS) {
            vec3 col = debugMode == DEBUG_MODE_SDF_CELL_IDS
                ? cellColor * 0.65 : vec3(0.12, 0.14, 0.18);
            col = mix(col, vec3(0.95, 0.95, 0.95), gridLine * 0.85);
            outColor = vec4(col, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SDF_GEOMETRIC_RELIEF) {
            const float t = clamp(0.5 + 0.5 * ds.relief, 0.0, 1.0);
            vec3 heat = mix(vec3(0.0, 0.1, 0.8), vec3(0.1, 0.9, 0.2),
                            clamp(t * 2.0, 0.0, 1.0));
            heat = mix(heat, vec3(0.95, 0.1, 0.05), clamp(t * 2.0 - 1.0, 0.0, 1.0));
            outColor = vec4(heat, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SDF_LIPSCHITZ) {
            const float L = max(pp.lipParams.x, 1.0e-4);
            const float t = clamp((L - 1.0) / 1.5, 0.0, 1.0);
            outColor = vec4(mix(vec3(0.05, 0.25, 0.9), vec3(1.0, 0.15, 0.05), t), 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SDF_LAYER_THICKNESS) {
            const float snowT = snowHeight(fragPosWorld, geomN) /
                                max(sky.snowMaxHeight, 1.0e-3);
            outColor = vec4(clamp(snowT, 0.0, 1.0),
                            clamp(df.waterMask, 0.0, 1.0),
                            clamp(df.wetMask, 0.0, 1.0), 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SDF_DETAIL_LOD) {
            const float pixelWorld = rmPixelWorldSize(
                length(fragPosWorldNotDisplaced - ubo.viewPosition));
            const float sampleLod = proc3DetailLod01(
                pp, proc3WorldScale(fragUVScale0, 1.0), pixelWorld);
            outColor = vec4(sampleLod,
                            clamp(pp.qualityParams.x / 2.0, 0.0, 1.0),
                            clamp(pp.qualityParams.z / 5.0, 0.0, 1.0), 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SDF_EVALUATION_COUNT ||
            debugMode == DEBUG_MODE_SDF_EMPTY_SKIP) {
            outColor = vec4(vec3(debugMode == DEBUG_MODE_SDF_EVALUATION_COUNT
                                     ? df.cellHash
                                     : smoothstep(-0.02, 0.08, df.sdSolid)),
                            1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SDF_SHADOW_CONSISTENCY ||
            debugMode == DEBUG_MODE_SDF_SEAM) {
#ifdef OCTREE_NO_LEGACY_PROCEDURAL
            const bool shadowCase = dbgShadow;
            const vec3 ld = dbgLd;
            const float eps = dbgEps;
            const float extra0 = dbgSamples[1];
            const float extra1 = dbgSamples[2];
#else
            const bool shadowCase =
                debugMode == DEBUG_MODE_SDF_SHADOW_CONSISTENCY;
            vec3 qs[2] = vec3[2](vec3(0.0), vec3(0.0));
            int sampleCount = 0;
            vec3 ld = vec3(0.0);
            float eps = 0.0;
            float sign = 0.0;
            if (shadowCase) {
                ld = normalize(-ubo.lightDirection);
                qs[0] = qd + ld * (0.02 * max(ws, 1.0e-6));
                sampleCount = 1;
            } else {
                eps = 0.04 / max(counts.x, 1.0);
                sign = cf.x < 0.5 ? -1.0 : 1.0;
                qs[0] = qd + vec3(sign * eps, 0.0, 0.0);
                qs[1] = qd - vec3(sign * eps, 0.0, 0.0);
                sampleCount = 2;
            }
            float extra[2] = float[2](0.0, 0.0);
            for (int si = 0; si < 2; ++si) {
                if (si >= sampleCount) break;
                extra[si] = proc3FamilySd(pp, qs[si]);
            }
            const float extra0 = extra[0];
            const float extra1 = extra[1];
#endif
            if (shadowCase) {
                // Sample the same combined SDF (+ snow shell) slightly along
                // the light direction and compare with the hit field.
                const float f0 = min(df.sdSolid, df.sdAccent);
                const float f1 = extra0;
                const float diff = abs(f1 - f0);
                const float snow0 = snowHeight(fragPosWorld, geomN);
                const float snow1 = snowHeight(fragPosWorld + ld * 0.05, geomN);
                const float sdiff = abs(snow1 - snow0);
                const float err = clamp(diff * 4.0 + sdiff * 4.0, 0.0, 1.0);
                outColor = vec4(err, 1.0 - err, 0.15, 1.0);
            } else {
                // Compare the field on both sides of the nearest X repetition
                // face.
                const float invL = pp.lipParams.y > 0.0
                    ? pp.lipParams.y : 1.0 / max(pp.lipParams.x, 1.0e-4);
                const float fa = extra0 * max(tileWorld, 1.0e-6) * invL;
                const float fb = extra1 * max(tileWorld, 1.0e-6) * invL;
                const float jump =
                    abs(fa - fb) / max(eps * ws * 4.0, 1.0e-5);
                const float err = clamp(jump, 0.0, 1.0);
                outColor = vec4(vec3(err, 1.0 - err, 0.1), 1.0);
            }
            return;
        }
        if (debugMode == DEBUG_MODE_SDF_WIREFRAME) {
            const float contour = 1.0 - smoothstep(0.0, 0.05,
                abs(fract(ds.relief * 6.0) - 0.5));
            vec3 col = vec3(0.03, 0.04, 0.06);
            col = mix(col, vec3(0.15, 0.85, 0.95), gridLine * 0.85);
            col = mix(col, vec3(1.0, 0.72, 0.15), contour * 0.65);
            col = mix(col, cellColor * 0.35, 0.25);
            outColor = vec4(col, 1.0);
            return;
        }
        if (debugMode == DEBUG_MODE_SDF_COMBINED) {
            const vec3 col = mix(vec3(0.06, 0.07, 0.09), cellColor,
                                 clamp(0.25 + 0.5 * (0.5 + 0.5 * ds.relief), 0.0, 1.0));
            const float contour = 1.0 - smoothstep(0.0, 0.05,
                abs(fract(ds.relief * 6.0) - 0.5));
            outColor = vec4(mix(col, vec3(1.0), contour * 0.35), 1.0);
            return;
        }
    }
#endif

    // Metallic response is preserved through the composed material sample:
    // metallic surfaces shift energy from diffuse to tinted specular. The
    // automotive path already applies its own energy-conserving base/coat
    // split, so the legacy post-scale is skipped there.
#ifdef OCTREE_AUTOMOTIVE_PBR
    if (!autoShade) {
        directDiffuse *= (1.0 - 0.60 * metallicValue);
        directSpecular *= mix(1.0, 1.8, metallicValue);
    }
#else
    directDiffuse *= (1.0 - 0.60 * metallicValue);
    directSpecular *= mix(1.0, 1.8, metallicValue);
#endif

    // Energy-conserving blend between lit color and environment reflection.
    // reflectionStrength=0 → lit color only; =1 → physical Fresnel mirror
    // (~4% at normal incidence, full mirror at grazing angles).
    vec3 litColor = ambient + directDiffuse + directSpecular;
#ifdef OCTREE_AUTOMOTIVE_PBR
    vec3 finalColor = autoShade
        ? (litColor + envReflection + emissiveValue)
        : (mix(litColor, envReflection, envFresnelFactor) + emissiveValue);
#else
    vec3 finalColor = mix(litColor, envReflection, envFresnelFactor) +
                      emissiveValue;
#endif

    // REMOVE mode: smoothly fade between red tint and brush texture at 1Hz
    if (brushRedFade > 0.0) {
        vec3 redTint = vec3(finalColor.r, 0.0, 0.0);
        finalColor = mix(redTint, finalColor, brushRedFade);
    }
    
    // DEBUG: Visualize lighting components
    // Uncomment to debug:
    // if (length(albedoColor) < 0.01) { outColor = vec4(1.0, 0.0, 0.0, 1.0); return; } // Red if no albedo
    // if (length(finalColor) < 0.01) { outColor = vec4(0.0, 1.0, 0.0, 1.0); return; } // Green if no lighting
    // outColor = vec4(albedoColor, 1.0); return; // Show raw albedo
    // outColor = vec4(vec3(NdotL), 1.0); return; // Show N·L term
    
    // Apply per-vertex HSV: rotate hue, offset saturation, scale value
    // In paint mode, hsvColor is overridden with the brush's HSV from the UBO.
    // H5: skip the round-trip for the identity tint (0, 0.5, 0.5), which the
    // conversion pair leaves unchanged. Baked non-identity tints
    // (Simple/NormalBrush paintHSV) and brush-tint pixels still convert; the
    // compare is uniform wherever the tint is uniform, and inexact
    // interpolation safely falls into the conversion path.
#ifdef OCTREE_AUTOMOTIVE_PBR
    if (!autoShade && (hsvColor.x != 0.0 || hsvColor.y != 0.5 || hsvColor.z != 0.5)) {
#else
    if (hsvColor.x != 0.0 || hsvColor.y != 0.5 || hsvColor.z != 0.5) {
#endif
        vec3 texHSV = rgbToHsv(finalColor);
        texHSV.x = mod(texHSV.x + hsvColor.x, 360.0);
        texHSV.y = clamp(texHSV.y * (hsvColor.y * 2.0), 0.0, 1.0);
        texHSV.z *= hsvColor.z * 2.0;
        finalColor = hsvToRgb(texHSV);
    }
    
    // Optional surface-mapping texture-fetch counter (mapping-related fetches
    // counted by the single-mapping fetch helpers across all contributions).
    if (smStatsOn() && gSurfaceMapTextureFetchCount > 0u)
        smStatAdd(SM_STAT_TEXTURE_FETCHES, gSurfaceMapTextureFetchCount);
    // Final output (single color target). Alpha is the sampled material
    // opacity; fully opaque materials keep alpha 1 and the historical output.
    outColor = vec4(finalColor, albedoOpacity);
}
