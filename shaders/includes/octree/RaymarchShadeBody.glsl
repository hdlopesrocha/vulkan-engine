// ── Octree SDF raymarch: shading body (pass 2 of the split) ───────────────
//
// Declares the final colour output and the raster-parity solid shading body,
// then resolves the marched hit exactly as the original single-pass shader
// did: water interface normal blend, solid material/ring reconstruction, the
// displacement diagnostics, the LOD-locked sun-shadow march (through
// shadeSolidSurface) and the water composition. rmShadeResolvedHit is the
// whole "after the hit" half of the old main(), verbatim. The two split
// shading modules and the dormant pre-split source therefore cannot drift
// through a copy of the post-hit code.

#ifndef OCTREE_RAYMARCH_SHADE_BODY_GLSL
#define OCTREE_RAYMARCH_SHADE_BODY_GLSL

layout(location = FRAG_OUT_COLOR) out vec4 outColor;

// Solid surface shading (extracted): writes outColor; debug branches return.
#ifndef OCTREE_WATER_ONLY_SHADE
#include "../solid/SolidSurface.glsl"
#else
// The water-only shading pipeline needs the material-mix sampler and the
// sky/cloud helpers used by the water composition, but not the full solid
// surface debug/snow/GI body. Keeping its reachable call graph compact is
// what keeps the RADV cold compile memory within bounds.
#include "../weather/SkyView.glsl"
#include "../weather/Clouds.glsl"
#include "../weather/Foliage.glsl"
#include "../lighting/SceneLighting.glsl"
#include "../solid/MaterialMixSample.glsl"
#endif

// ── Water secondary-lobe distance budget (T2) ──────────────────────────────
// The water surface owns the lower half of both reference water frames, from
// the near shore to the horizon, so the accepted primary hit distance
// (nearestT, world metres) spans a few hundred metres to several kilometres
// across that half-screen. Both secondary water lobes are SDF marches whose
// cost is per pixel and independent of what they find, so the hit distance is
// the bound that makes the shading pass follow the visible water work.
//
// The values come from the reference cameras: Lisbon sits 450 m above the
// Tagus (visible water from ~600 m to the far shore at ~4 km), Madeira 2.2 km
// above the ocean (every default-frame water pixel is >= 3 km away). A
// horizontal water plane sends the mirror ray off at the camera's depression
// angle, so a 450 m eye at 900 m already mirrors ~27 deg above the horizon
// (~68 deg from the Madeira eye): past RM_WATER_REFLECTION_MAX_DIST the
// reflection lobe was marching empty sky and landing on its own procedural-sky
// fallback anyway. The water there is open river/ocean too, so the surface sun
// shadow past RM_WATER_SHADOW_MAX_DIST is unshadowed except where a distant
// ridge would have silhouetted it.
//
// Contract:
//   * inside a cap the exact pre-T2 path runs, so the near water is identical;
//   * reflection past its cap takes the R4 skip path (procedural sky + clouds)
//     instead of a march, so far water keeps a sky reflection (no black/NaN);
//   * surface shadow past its cap keeps the unshadowed value (0.0 in this
//     convention: solidShadowTrace returns 1.0 when the light is blocked) and
//     the last band up to the cap fades the occlusion out, so the cap cannot
//     draw a shadow edge across the far water;
//   * the refracted bed keeps its own shading, unbounded: it is the surface
//     under the water, not a secondary lobe.
//
// The water A/B measured reflections at -56.46 ms and surface shadows at
// -38.58 ms of Lisbon's 123.18 ms shading pass; these caps remove the far-water
// share of both (in the Lisbon and Madeira default frames most water rows sit
// beyond the caps, and past ~1 km a horizontal water plane at these eye heights
// mirrors empty sky), while every pixel that carries a visible near-water
// reflection stays inside the cap. If a close-to-water camera still shows the
// reflection cut, fade the reflection lobe into the same sky fallback over a
// band ending at the cap instead of raising it: the march cost only returns
// inside the band.
// RM_WATER_SHADOW_FADE_START must stay below RM_WATER_SHADOW_MAX_DIST.
const float RM_WATER_REFLECTION_MAX_DIST = 900.0;  // metres, camera to water hit
const float RM_WATER_SHADOW_FADE_START = 1000.0;   // metres, fade starts here
const float RM_WATER_SHADOW_MAX_DIST = 1400.0;     // metres, no shadow past this
// Opt-in switch (OctreeRaymarchRenderer::kFlagsWaterDistanceCaps, set from
// VULKAN_WATER_DISTANCE_CAPS=1). The caps are OFF by default: the reference
// A/B shows they flatten the water surface because the reflection lobe also
// carries the sky/cloud detail at these camera heights. The renderer clears
// this bit unless the environment opts in, so the default frame is the
// pre-T2 image while the measured cost is one run away.
const uint RM_WATER_DISTANCE_CAPS_FLAG = 4u;

// ── Reflection march step LOD (T2, default path) ───────────────────────────
// The distance caps above are all-or-nothing (past the cap the lobe is not
// marched at all), which is what flattens the Tagus. This LOD is the
// quality-preserving alternative and is always active: it never removes the
// reflection lobe, it only bounds how many iterations the mirror march may
// spend once the water pixel is far from the camera.
//
// `nearestT` is the accepted camera-ray distance to this water hit, in metres,
// so the rule follows the visible water: a near/mid pixel keeps the full
// RM_SECONDARY_STEPS budget and its march is bit-for-bit the pre-T2 one, while
// a far pixel ramps down to RM_WATER_REFLECTION_LOD_MIN_STEPS (half). Half is
// the T2 expected-gain rate (the report's "half reflection" band), and the
// budget is an iteration ceiling rather than a step-size change, so a mirror
// ray that lands inside the budget produces the identical hit and colour.
// Only a ray that would have needed more iterations than the reduced budget
// falls back to the miss path's procedural sky - which is what far water
// reflects anyway at these eye heights: a horizontal water plane ~450 m below
// the Lisbon eye mirrors ~27 deg above the horizon (Madeira, at 2.2 km, is far
// steeper), i.e. empty sky rather than a silhouette.
//
// Refraction and the surface shadow are deliberately NOT derived from this
// value: the lobe loop passes the budget per lobe, the refracted bed keeps
// RM_SECONDARY_STEPS (it is the visible surface under the water) and the SDF
// sun shadow keeps its own LOD-locked budget in solidShadowTrace().
// Visual gate for the orchestrator: Lisbon and Madeira water screenshots at the
// default and a close camera; the close reflection must be unchanged.
const float RM_WATER_REFLECTION_LOD_FULL_DIST = 400.0;  // m, full budget
const float RM_WATER_REFLECTION_LOD_FAR_DIST = 2000.0;  // m, floor reached
const int RM_WATER_REFLECTION_LOD_MIN_STEPS = 256;      // floor (= half)
// RM_WATER_REFLECTION_LOD_FULL_DIST must stay below
// RM_WATER_REFLECTION_LOD_FAR_DIST.

// Step budget for the reflection lobe at one water pixel. A NaN or negative
// distance is not a proof of distance, so it keeps the full march.
int rmWaterReflectionBudget(float cameraToHit) {
    if (!(cameraToHit > RM_WATER_REFLECTION_LOD_FULL_DIST))
        return RM_SECONDARY_STEPS;
    if (cameraToHit >= RM_WATER_REFLECTION_LOD_FAR_DIST)
        return RM_WATER_REFLECTION_LOD_MIN_STEPS;
    const float k = (cameraToHit - RM_WATER_REFLECTION_LOD_FULL_DIST) /
                    (RM_WATER_REFLECTION_LOD_FAR_DIST -
                     RM_WATER_REFLECTION_LOD_FULL_DIST);
    // ceil(): a pixel just past the near band keeps the full budget, so the LOD
    // never shaves a single step exactly at the boundary.
    return clamp(int(ceil(mix(float(RM_SECONDARY_STEPS),
                              float(RM_WATER_REFLECTION_LOD_MIN_STEPS),
                              clamp(k, 0.0, 1.0)))),
                 RM_WATER_REFLECTION_LOD_MIN_STEPS, RM_SECONDARY_STEPS);
}

// Background radiance behind a water secondary lobe (deep-water/sky
// fallback), used for miss paths, the remaining transmittance tail of
// transparent secondary solid layers, and the compact primary-continuation
// water response in the solid shading pipeline. Both shading pipelines include
// this helper (the scene UBO/sky and water params are bound in both).
vec3 rmWaterLobeBackground(bool isReflection, vec3 dir, vec3 toSun,
                           WaterParamsNamed wp) {
    if (!isReflection) {
        vec3 deep = proceduralSkyGradient(dir, sky.horizonColor,
                                          sky.zenithColor, sky.exponent);
        return mix(deep, wp.waterColor, 0.85);
    }
    vec3 bg = proceduralSkyGradient(dir, sky.horizonColor,
                                    sky.zenithColor, sky.exponent);
    if (sky.cloudsEnabled != 0u) {
        float day = smoothstep(-0.2, 0.2, -ubo.lightElevation);
        bg += cloudApproxForReflection(dir, toSun, day);
    }
    return bg;
}

// Moonlight water specular lobe: incident lunar radiance reflected through
// the same wave-perturbed interface normal N, with a broadened exponent for
// water roughness so the highlight spreads/elongates across ripples instead of
// projecting a hard Moon disc. Zero when Moonlight is disabled/below horizon.
vec3 rmWaterMoonSpecular(vec3 N, vec3 V, vec3 toMoon, vec3 moonColor,
                         WaterParamsNamed wp) {
    if (sky.moonLightColor.w < 0.5) return vec3(0.0);
    vec3 col = max(moonColor, vec3(0.0));
    if (dot(col, col) <= 1.0e-10) return vec3(0.0);
    float ndl = max(dot(N, toMoon), 0.0);
    if (ndl <= 0.0) return vec3(0.0);
    vec3 H = normalize(toMoon + V);
    float power = max(mix(max(wp.specularPower, 1.0), 10.0, 0.55), 2.0);
    float spec = pow(max(dot(N, H), 0.0), power);
    float strength = max(wp.specularIntensity, 0.0) * 0.35;
    return col * (spec * strength * ndl);
}

#ifndef OCTREE_SOLID_ONLY_SHADE
// Shade one raymarched solid hit: reconstruct the material payload, fill the
// shared fragment globals and run the raster solid shading body. Returns the
// shaded color (outColor is the target shadeSolidSurface writes).
#ifdef OCTREE_WATER_ONLY_SHADE
vec4 rmShadeSolidHit(uint root, uint node, int brush, vec3 pos, vec3 rd,
                     vec3 acceptedNormal) {
    // Compact secondary-hit solid shading for water refraction/reflection:
    // full hierarchical material mix (albedo + normal + parameters), dynamic
    // snow, direct lights with SDF shadows, specular, an inline procedural-sky
    // environment reflection (no cloud add) and the debug invalid-normal
    // guard. The primary solid path (solid-only pipeline) still runs the full
    // debug-enabled shadeSolidSurface(); the remaining debug-mode dispatch is
    // deliberately not duplicated here to keep cold compile memory bounded.
    rmInheritedLodSize = rmNodeSize(node);
    RmHitShading h = rmResolveHitShading(rmRoots[root].node, node,
                                         brushIsValid(brush) ? brush : 0, pos, rd, acceptedNormal);
    vec3 N = normalize(h.normal);
    vec3 geomN = h.baseNormal;
    if (length(geomN) < 1e-5) geomN = N;
    if (dot(geomN, N) < 0.0) geomN = -geomN;
    ivec3 idx = h.blend.indices;
    ivec3 ttypes = h.blend.types;
    vec3 w = h.blend.weights;
    uint mappingMask = surfaceMappingModeMaskForBrush(idx.x);
    if (w.y > 0.0) mappingMask |= surfaceMappingModeMaskForBrush(idx.y);
    if (w.z > 0.0) mappingMask |= surfaceMappingModeMaskForBrush(idx.z);
    if (sky.snowEnabled != 0u && sky.snowAmount > 0.0)
        mappingMask |= 1u << surfaceMappingModeForMaterial(SNOW_MATERIAL_INDEX);
    surfaceMappingPrepare(h.basePos, geomN, mappingMask);
    vec2 uvX0 = vec2(0.0), uvY0 = vec2(0.0), uvZ0 = vec2(0.0);
    vec2 uvX1 = vec2(0.0), uvY1 = vec2(0.0), uvZ1 = vec2(0.0);
    vec2 uvX2 = vec2(0.0), uvY2 = vec2(0.0), uvZ2 = vec2(0.0);
    vec3 mw0 = vec3(1.0, 0.0, 0.0), mw1 = mw0, mw2 = mw0;
    if (w.x > 0.0) computeMaterialUVs(ttypes.x, idx.x, h.basePos, geomN, h.blend.uvScales[0], ubo.triplanarThreshold, ubo.triplanarExponent, uvX0, uvY0, uvZ0, mw0);
    if (w.y > 0.0) computeMaterialUVs(ttypes.y, idx.y, h.basePos, geomN, h.blend.uvScales[1], ubo.triplanarThreshold, ubo.triplanarExponent, uvX1, uvY1, uvZ1, mw1);
    if (w.z > 0.0) computeMaterialUVs(ttypes.z, idx.z, h.basePos, geomN, h.blend.uvScales[2], ubo.triplanarThreshold, ubo.triplanarExponent, uvX2, uvY2, uvZ2, mw2);
    MaterialNamed matA = materialNamed(materials[brushBaseIndex(idx.x)]);
    MaterialNamed matB = materialNamed(materials[brushBaseIndex(idx.y)]);
    MaterialNamed matC = materialNamed(materials[brushBaseIndex(idx.z)]);
    float mapFlag = matA.mappingEnabled ? w.x : 0.0;
    mapFlag += matB.mappingEnabled ? w.y : 0.0;
    mapFlag += matC.mappingEnabled ? w.z : 0.0;
    const bool sampleNormals = (mapFlag > 0.5) || (ubo.normalMappingEnabled != 0u);
    CornerMix c0 = evaluateCornerMix(idx.x, uvX0, uvY0, uvZ0, mw0, mappingUsesTriplanar(ttypes.x), h.basePos, geomN, N, sampleNormals, h.blend.uvScales[0]);
    const bool same1 = (idx.y == idx.x && ttypes.y == ttypes.x);
    const bool same20 = (idx.z == idx.x && ttypes.z == ttypes.x);
    const bool same21 = (idx.z == idx.y && ttypes.z == ttypes.y);
    CornerMix c1 = (w.y <= 0.0 || same1) ? c0
        : evaluateCornerMix(idx.y, uvX1, uvY1, uvZ1, mw1, mappingUsesTriplanar(ttypes.y), h.basePos, geomN, N, sampleNormals, h.blend.uvScales[1]);
    CornerMix c2 = (w.z <= 0.0 || same20) ? c0 : (same21 ? c1
        : evaluateCornerMix(idx.z, uvX2, uvY2, uvZ2, mw2, mappingUsesTriplanar(ttypes.z), h.basePos, geomN, N, sampleNormals, h.blend.uvScales[2]));
    vec3 albedoColor = c0.albedo * w.x + c1.albedo * w.y + c2.albedo * w.z;
    float albedoOpacity = clamp(c0.opacity * w.x + c1.opacity * w.y +
                                c2.opacity * w.z, 0.0, 1.0);
    vec3 worldNormal = N;
    if (sampleNormals) {
        vec3 nrm = c0.normal * w.x + c1.normal * w.y + c2.normal * w.z;
        if (dot(nrm, nrm) > 1e-10) worldNormal = normalize(nrm);
        else if (ubo.debugMode != 0u) return vec4(1.0, 0.0, 0.0, 1.0);
    }
    float roughnessValue = clamp(c0.roughness * w.x + c1.roughness * w.y + c2.roughness * w.z, 0.0, 1.0);
    if (!roughnessEnabled) roughnessValue = 0.0;
    float ambientOcclusion = clamp(c0.ao * w.x + c1.ao * w.y + c2.ao * w.z, 0.0, 1.0);
    ambientOcclusion *= clamp(h.ao, 0.0, 1.0);
    float foliageWeight = c0.foliageWeight * w.x + c1.foliageWeight * w.y + c2.foliageWeight * w.z;
    if (foliageWeight > 0.0) albedoColor = applyFoliageTint(albedoColor, foliageWeight);
    // Dynamic snow layer (same presence/normal logic as SolidSurface).
    vec3 snowBaseN = normalize(worldNormal);
    float snowCoverage = snowPresence(pos, snowBaseN);
    float snowWetAmount = 0.0;
    if (snowCoverage > 0.001) {
        float coverageAA = clamp(fwidth(snowCoverage), 1.0e-4, 0.25);
        float snowOpacity = smoothstep(0.02 - coverageAA, 0.45 + coverageAA, snowCoverage);
        vec2 snowScale = vec2(0.01);
        vec3 snowAlbedo;
        bool snowMapped = false;
        vec2 snowUV = vec2(0.0);
        const uint snowMode = surfaceMappingModeForMaterial(SNOW_MATERIAL_INDEX);
        if (surfaceMappingModeSelected(snowMode)) {
            const SurfaceMappingResult snowSm = surfaceMappingGetForMode(snowMode);
            if (snowSm.valid > 0.5) {
                snowMapped = true;
                snowUV = snowSm.uv * snowScale;
            }
        }
        if (snowMapped) {
            snowAlbedo = computeSurfaceMappedAlbedo(SNOW_MATERIAL_INDEX, snowUV);
        } else {
            vec3 snowWeights = computeMappingTriplanarWeights(geomN, ubo.triplanarThreshold, ubo.triplanarExponent);
            vec2 snowUVX = textureMappingUV(TEXTURE_AXIS_X, pos, geomN, snowScale);
            vec2 snowUVY = textureMappingUV(TEXTURE_AXIS_Y, pos, geomN, snowScale);
            vec2 snowUVZ = textureMappingUV(TEXTURE_AXIS_Z, pos, geomN, snowScale);
            snowAlbedo = computeTriplanarAlbedoUVs(snowWeights, SNOW_MATERIAL_INDEX, snowUVX, snowUVY, snowUVZ);
        }
        float snowLuma = clamp(dot(snowAlbedo, vec3(0.299, 0.587, 0.114)) / 0.45, 0.0, 1.0);
        vec3 snowTint = sky.snowColor * mix(0.85, 1.15, snowLuma);
        float snowWet = snowWetness(pos, snowBaseN) * snowOpacity;
        snowWetAmount = snowWet;
        snowTint = mix(snowTint, snowTint * vec3(0.60, 0.66, 0.74), snowWet);
        albedoColor = mix(albedoColor, snowTint, snowOpacity);
        albedoOpacity = mix(albedoOpacity, 1.0, snowOpacity);
        float snowRough = clamp(sky.snowRoughness, 0.0, 1.0);
        snowRough = mix(snowRough, 0.24, snowWet);
        roughnessValue = mix(roughnessValue, snowRough, snowOpacity);
    }
    rmShadeOpacity = albedoOpacity;
    vec4 blendedMatFlags = c0.materialFlags * w.x + c1.materialFlags * w.y + c2.materialFlags * w.z;
    vec4 blendedRA = c0.roughnessAOParams * w.x + c1.roughnessAOParams * w.y + c2.roughnessAOParams * w.z;
    vec4 blendedSpec = c0.specularParams * w.x + c1.specularParams * w.y + c2.specularParams * w.z;
    float aoBlend = (blendedRA.z > 0.5 && aoEnabled) ? ambientOcclusion : 1.0;
    aoBlend = mix(1.0, aoBlend, blendedRA.y);
    vec3 ambient = albedoColor * blendedMatFlags.z * aoBlend;
    vec3 viewDir = normalize(ubo.viewPosition - pos);
    float shininess = max(blendedSpec.y, 1.0);
    float specPower = max(mix(shininess, 1.0, roughnessValue * blendedRA.x), 1.0);
    vec3 directDiffuse = vec3(0.0);
    vec3 directSpecular = vec3(0.0);
    vec3 toSun = normalize(-ubo.lightDirection);
    float cloudShadow = 0.0;
    if (ubo.lightCounts.x > 0u && sky.cloudsEnabled != 0u && dot(worldNormal, toSun) > 0.01)
        cloudShadow = cloudShadowAt(pos);
    const bool moonLightOn = ubo.moonLight.directionEnabled.w > 0.5;
    const vec3 toMoon = moonLightOn
        ? -normalize(ubo.moonLight.directionEnabled.xyz)
        : vec3(0.0, 1.0, 0.0);
    float moonCloudShadow = 0.0;
    if (moonLightOn && ubo.moonLight.colorShadow.w > 0.5 &&
        sky.cloudsEnabled != 0u && dot(worldNormal, toMoon) > 0.01) {
        moonCloudShadow = 1.0 - cloudSunTransmittance(pos, toMoon);
    }
    uint directionalCount = ubo.lightCounts.x;
    uint pointCount = ubo.lightCounts.y;
    uint lightCount = directionalCount + pointCount + (moonLightOn ? 1u : 0u);
    const bool transportContribution = rmTransportContribution();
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
            L = -normalize(light.directionEnabled.xyz);
            radiance = light.colorShadow.rgb;
            castShadows = light.colorShadow.w > 0.5;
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
            vec3 delta = light.positionRange.xyz - pos;
            float d2 = dot(delta, delta);
            if (d2 < 1.0e-8) continue;
            float dist = sqrt(d2);
            float range = light.positionRange.w;
            if (range > 0.0 && dist > range) continue;
            L = delta / dist;
            radiance = light.colorShadow.rgb * sceneLightAttenuation(light.attenuation.xyz, dist);
            castShadows = light.colorShadow.w > 0.5;
            shadowMaxT = max(dist - 1.0e-3, 0.0);
        }
        float ndl = max(dot(worldNormal, L), 0.0);
        if (ndl <= 0.0) continue;
        float visibility = 0.0;
        if (ubo.shadowsEnabled != 0u && castShadows && shadowMaxT > 0.0) {
            int shadowHint = 0;
            // Contribution-aware conservative secondary-ray rejection (E):
            // bind the shadow test to the hit's actual visible weight. The
            // reference path keeps the historical unit weight.
            float shadowWeight = 1.0;
            if (transportContribution) {
                shadowWeight = rmLayerRemainingT * rmShadeOpacity * ndl *
                    max(max(radiance.r, radiance.g), radiance.b);
            }
            visibility = solidShadowTraceRange(pos, worldNormal, L, shadowMaxT,
                                               RV_CLASS_SHADOW, shadowWeight,
                                               lightSoftness, shadowHint);
        }
        if (primaryDirectional)
            visibility = 1.0 - (1.0 - visibility) * (1.0 - cloudShadow);
        else if (moonDirectional)
            visibility = 1.0 - (1.0 - visibility) * (1.0 - moonCloudShadow);
        float lit = 1.0 - visibility;
        directDiffuse += albedoColor * radiance * ndl * lit;
        vec3 reflDir = reflect(-L, worldNormal);
        float spec = (ndl > 0.0) ? pow(max(dot(viewDir, reflDir), 0.0), specPower) : 0.0;
        directSpecular += radiance * spec * lit * blendedSpec.x;
    }
    vec3 finalColor = ambient + directDiffuse + directSpecular;
    // Compact environment reflection: the procedural-sky gradient term matches
    // the full shadeSolidSurface() Reflection Strength / Fresnel / roughness /
    // AO mix through the shared Common helper, without adding a second inlined
    // cloud-approximation call site to the water module.
    if (ubo.cubemapCapture == 0u && ubo.reflectionsEnabled != 0u) {
        float blendedRefStrength =
            c0.reflectionStrength * w.x + c1.reflectionStrength * w.y +
            c2.reflectionStrength * w.z;
        if (snowWetAmount > 0.0) {
            blendedRefStrength = mix(blendedRefStrength,
                                     max(blendedRefStrength, 0.50),
                                     snowWetAmount);
        }
        if (blendedRefStrength > 1e-4) {
            vec3 reflN = normalize(N);
            vec3 reflV = normalize(viewDir);
            float cosTheta = clamp(dot(reflN, reflV), 0.0, 1.0);
            float fresnel = 0.04 + 0.96 * pow(1.0 - cosTheta, 5.0);
            float rough = clamp(roughnessValue * blendedRA.x, 0.0, 1.0);
            vec3 reflDir = reflect(-reflV, reflN);
            vec3 skyApprox = proceduralSkyGradient(
                normalize(reflDir), sky.horizonColor, sky.zenithColor,
                sky.exponent);
            vec3 skyAverage = mix(sky.horizonColor, sky.zenithColor, 0.5) *
                              (0.70 + 0.30 * aoBlend);
            skyApprox = mix(skyApprox, skyAverage, rough * 0.72);
            skyApprox *= aoBlend;
            float envFresnel = mix(fresnel, 1.0,
                                   clamp(blendedRefStrength, 0.0, 1.0)) *
                               mix(1.0, 0.28, rough);
            finalColor = mix(finalColor, skyApprox, envFresnel);
        }
    }
    if (any(isnan(finalColor)) || any(isinf(finalColor))) finalColor = vec3(0.0);
    vec3 hsvColor = h.blend.hsv;
    if (hsvColor.x != 0.0) {
        vec3 v = rgbToHsv(finalColor);
        v.x = mod(v.x + hsvColor.x, 360.0);
        v.y = clamp(v.y * (hsvColor.y * 2.0), 0.0, 1.0);
        v.z *= hsvColor.z * 2.0;
        finalColor = hsvToRgb(v);
    }
    return vec4(finalColor, albedoOpacity);
}
#else
vec4 rmShadeSolidHit(uint root, uint node, int brush, vec3 pos, vec3 rd,
                     vec3 acceptedNormal) {
    // The effective LOD of this surface hit is the cell that produced it. Any
    // shadow ray started by this shading pass inherits that exact cell size.
    rmInheritedLodSize = rmNodeSize(node);
    RmHitShading h = rmResolveHitShading(rmRoots[root].node, node,
                                         brushIsValid(brush) ? brush : 0, pos, rd, acceptedNormal);
    rmWriteFragGlobals(pos, h);
    // Secondary water lobes deliberately do not add diffuse GI: only the
    // camera-visible primary hit spawns bounce rays, so the cost stays
    // samples-per-pixel instead of samples-per-secondary-hit.
    shadeSolidSurface(vec3(0.0));
    return vec4(outColor.rgb, clamp(outColor.a, 0.0, 1.0));
}
#endif // OCTREE_WATER_ONLY_SHADE

// Water shading for a raymarched water-layer hit.
//
// The octree raymarch draws water inside the SOLID pass (opaque color+depth),
// so the raster water renderer's own targets, its separate underwater pass and
// the previous-frame screen-space sources do not exist for this surface.
// Both lobes are therefore traced through the SAME SDF octree the primary ray
// used (no SSR / no previous-frame color dependency):
//   * refraction: the Snell-bent ray continues through the water to the SOLID
//     lake bed, which is shaded with the raster path's shadeSolidSurface() and
//     attenuated by the water column (absorption + tint);
//   * reflection: a ray from the wave-displaced surface along the mirror
//     direction marches the solid roots and shades the hit, with procedural
//     sky + clouds as the miss value;
//   * the swell (wind-driven Gerstner slope) and the per-pixel FBM ripple
//     detail (shared with the raster surface) perturb the normal and move the
//     ray origins, so both images animate with the live wind;
//   * the two are composed with the raster surface's exact Fresnel/strength
//     mirror mix, and the SDF surface shadow darkens the result.
//
// Distance contract (T2): nearestT is the camera distance of the accepted
// primary water hit. The reflection march and the surface SDF shadow are
// bounded by it (RM_WATER_* above); inside the caps this function runs the
// unchanged pre-T2 path, past them the reflection lobe uses its miss-path sky
// fallback and the shadow uses the unshadowed value. The refracted bed is not
// distance bounded: it is the surface under the water, not a secondary lobe.
// Independently of the opt-in caps, the reflection march always takes the
// distance-scaled step budget from rmWaterReflectionBudget() (full near, half
// far), so the default path already scales its work with the visible water.
vec3 shadeRaymarchWaterSDF(WaterParamsNamed wp, vec3 hitPos, vec3 shadePos,
                           vec3 N, vec3 Nw, vec3 V, float nearestT,
                           float remainingTransmittance, RmWaterSurface wave,
                           out float foamCrestOut, out float foamContactOut,
                           out float waterDepthOut) {
    const uint pixel = rvmPixelIndex();
    const bool transportContribution = rmTransportContribution();
    const float transportContributionEps = transportContribution
        ? rmTransportContributionEpsilon() : 0.0;
    const bool transportDebug = rmTransportDebugActive();
    vec3 toSun = normalize(-ubo.lightDirection);
    const bool moonLightOn = ubo.moonLight.directionEnabled.w > 0.5;
    const vec3 toMoon = moonLightOn
        ? -normalize(ubo.moonLight.directionEnabled.xyz) : vec3(0.0, 1.0, 0.0);
    const vec3 moonColor = moonLightOn
        ? max(ubo.moonLight.colorShadow.rgb, vec3(0.0)) : vec3(0.0);
    foamCrestOut = 0.0;
    foamContactOut = 0.0;
    waterDepthOut = -1.0;
    float refrDepth = -1.0;
    vec3 rd = -V;
    float ndv = clamp(dot(Nw, V), 0.0, 1.0);
    // Raster water Fresnel: Schlick base + refraction/reflection mix.
    float fresnel = clamp(0.02 + 0.98 * pow(1.0 - ndv,
                          clamp(wp.fresnelPower, 1.0, 8.0)), 0.0, 1.0);

    // Mirror weight of the reflection lobe, composed exactly like the raster
    // water surface (Reflection Strength is the mirror amount: 1 = full
    // mirror, 0 = physical Fresnel only; uniformReflection drops the Fresnel
    // factor). Evaluated BEFORE the lobes so the reflection lobe can be gated
    // on the weight it would actually be composed with (R4).
    float reflMix = wp.uniformReflection
        ? clamp(wp.reflectionStrength, 0.0, 1.0)
        : mix(fresnel, 1.0, clamp(wp.reflectionStrength, 0.0, 1.0));

    // Global settings gates: when off, the matching lobe is not ray marched at
    // all (the point of the toggle is to remove the secondary cost), not just
    // mixed out. The per-layer WaterSettings toggles still apply on top.
    const bool reflectionAllowed =
        wp.enableReflection && ubo.reflectionsEnabled != 0u;
    const bool refractionAllowed =
        wp.enableRefraction && ubo.refractionsEnabled != 0u;

    // R4: the reflection lobe is mixed into the pixel with reflMix, so a lobe
    // below the layer's skip weight can only move the result by
    // reflMix * |marched reflection - sky fallback|. Skip its full secondary
    // march (solid traversal + shading + the shading's shadow ray) and use the
    // procedural sky gradient the miss path already falls back to. A zero
    // weight disables the gate (reflMix >= 0 always holds).
    // T2: the same skip now also covers distance. Past
    // RM_WATER_REFLECTION_MAX_DIST the mirror ray leaves the water plane above
    // every silhouette the scene has (see the constants at the top of this
    // file), so the march was finding sky with extra steps: take the identical
    // fallback instead. Inside the cap the gate is the pre-T2 one, so the near
    // water keeps its marched reflection bit for bit.
    const bool waterDistanceCaps =
        (pc.flags & RM_WATER_DISTANCE_CAPS_FLAG) != 0u;
    const bool traceReflection =
        reflectionAllowed && reflMix >= max(wp.reflectionSkipWeight, 0.0) &&
        (!waterDistanceCaps || nearestT <= RM_WATER_REFLECTION_MAX_DIST);

    // SDF sun shadow on the water surface (the refracted bed carries its own).
    // The ray inherits the water hit's effective LOD; no CSM/map is sampled.
    // T2: only water inside RM_WATER_SHADOW_MAX_DIST traces it. Past the cap
    // surfaceShadow keeps 0.0, which is this convention's UNshadowed value
    // (solidShadowTrace returns 1.0 when the light is blocked) and leaves the
    // composition factor mix(1.0, 0.55, 0.0) == 1.0. The last band before the
    // cap fades the occlusion out so the cap cannot draw an edge across the
    // far water; below the band start the multiplier is exactly 1.0.
    float surfaceShadow = 0.0;
    if (ubo.shadowsEnabled != 0u &&
        (!waterDistanceCaps || nearestT <= RM_WATER_SHADOW_MAX_DIST)) {
        int shadowHint;
        // Water primary hits have coverage 1, so the remaining transmittance
        // is the conservative contribution bound here; the surface-shadow
        // term modulates the whole composed water colour rather than just a
        // direct-light term, so no tighter weight would be image-conservative.
        surfaceShadow = solidShadowTrace(hitPos, Nw, toSun,
                                         RV_CLASS_WATER_SHADOW,
                                         remainingTransmittance, shadowHint);
        if (waterDistanceCaps) {
            surfaceShadow *= 1.0 - smoothstep(RM_WATER_SHADOW_FADE_START,
                                              RM_WATER_SHADOW_MAX_DIST,
                                              nearestT);
        }
    }

    // ── Secondary lobes: refraction (bed) and reflection ──
    // Both lobes march the SOLID roots and shade the hit with the shared solid
    // shading body. They run through ONE loop so this function keeps a single
    // rmMarchSolidRoots / rmShadeSolidHit call site: every extra site is a full
    // clone of the secondary march + shading graph once the driver inlines,
    // and those clones dominated the cold pipeline compile. The loop bound
    // (lobeCount) is read from the water params (runtime value), so the driver
    // keeps the loop instead of unrolling it back into two copies; the
    // per-iteration gates (R4 weight, T2 distance) only guard the march.
    vec3 snellDir = refract(rd, Nw, 1.0 / max(wp.waterIor, 1.0));
    if (dot(snellDir, snellDir) < 1e-6) snellDir = reflect(rd, Nw); // total internal
    snellDir = normalize(snellDir);
    // Refraction Strength = amount of bending (0 = straight through).
    vec3 refrDir = normalize(mix(rd, snellDir,
                                 clamp(wp.refractionStrength, 0.0, 1.0)));
    if (!refractionAllowed) refrDir = rd;

    float thickness = max(wp.maxThickness, 0.0);
    // The refracted ray starts just below the flat SDF surface: the swell is a
    // shading/rotational deformation here, not a geometric displacement of the
    // marched plane, so the origin must stay on the real interface.
    vec3 refrOrigin = hitPos - N * 0.02; // just inside the water volume

    vec3 reflDir = normalize(reflect(rd, Nw));
    // Water is a height field: a microfacet never mirrors below the horizon,
    // and a downward secondary ray would re-hit the lake bed.
    reflDir = (length(reflDir.xz) > 1e-6 || reflDir.y > 1e-6)
        ? normalize(vec3(reflDir.x, max(reflDir.y, 0.0), reflDir.z))
        : Nw;
    vec3 reflOrigin = shadePos + Nw * 0.05;

    // The refraction lobe is lobe 0 and reflection is lobe 1 below, so the
    // count must keep the reflection slot when refraction is disabled.
    // Baseline: if every lobe is disabled, the water keeps its authored tint.
    vec3 refrCol = wp.waterColor;
    vec3 reflCol = vec3(0.0);
    const int lobeCount = reflectionAllowed ? 2 : (refractionAllowed ? 1 : 0);
    for (int lobe = 0; lobe < lobeCount; ++lobe) {
        const bool isReflection = (lobe != 0);
        vec3 lobeOrigin = isReflection ? reflOrigin : refrOrigin;
        vec3 lobeDir = isReflection ? reflDir : refrDir;
        uint hitRoot;
        uint hitNode;
        float hitT;
        int hitBrush;
        vec3 hitNormal;
        // R4/T2: a reflection lobe below the skip weight or past the distance
        // cap does not run its secondary march nor the shading/shadow of a
        // mirror hit; it takes the procedural sky fallback of the miss path
        // below. Guarding the call (instead of the whole iteration) keeps the
        // single rmMarchSolidRoots/rmShadeSolidHit call site this loop exists
        // for, so the T2 gate adds no clone of the march graph.
        //
        // T2 reflection step LOD: the budget is per lobe at that same single
        // call site. Refraction keeps RM_SECONDARY_STEPS (the bed is a primary
        // visible surface); the reflection lobe scales it with the camera-to-
        // water-hit distance, full near and half at/beyond the far band. The
        // surface shadow above is untouched: it runs its own LOD-locked budget.
        const int lobeBudget = isReflection
            ? rmWaterReflectionBudget(nearestT) : RM_SECONDARY_STEPS;
        const uint lobeClass = isReflection
            ? RV_CLASS_REFLECTION : RV_CLASS_REFRACTION;
        const float lobeWeight = remainingTransmittance *
            (isReflection ? clamp(reflMix, 0.0, 1.0) : 1.0);
        // Contribution-aware transport (E): a lobe whose entire contribution
        // weight is below the configured epsilon takes the existing background
        // fallback without launching its secondary march.
        const bool contributionSkip = transportContribution &&
            lobeWeight <= transportContributionEps;
        const bool lobeGate = (isReflection ? traceReflection : refractionAllowed) &&
            !contributionSkip;
        vec3 lobeCol;
        if (lobeGate) {
            // Front-to-back accumulation across solid layers along this
            // secondary ray: transparent hits continue behind until the
            // configured opacity threshold, an opaque layer, or no further
            // solid hit. One rmMarchSolidRoots/rmShadeSolidHit call site is
            // shared by both lobes and every layer.
            int maxLobeLayers = rvmEnabled()
                ? clamp(int(pc.opacityLayers), 1, 16) : 1;
            vec3 accumCol = vec3(0.0);
            float accumA = 0.0;
            float layerT = 1.0;
            float tStart = 0.0;
            for (int layer = 0; layer < maxLobeLayers; ++layer) {
                // Contribution-aware early termination: the next layer's
                // weight is already below epsilon, so stop before its march.
                if (transportContribution &&
                    lobeWeight * layerT <= transportContributionEps) {
                    rvmStatAdd(RV_STAT_TRANSPORT_TERMINATED, 1u);
                    if (transportDebug) ++rmTransportTerminations;
                    break;
                }
                float trialWeight = lobeWeight * layerT;
                bool lobeHit = rmMarchSolidRoots(
                    lobeOrigin, lobeDir, lobeBudget, lobeClass, trialWeight,
                    tStart, hitRoot, hitNode, hitT, hitBrush, hitNormal);
                if (!lobeHit) break;
                vec3 lobePos = lobeOrigin + lobeDir * hitT;
                // The compact secondary shading uses the same contribution
                // inputs as the full solid body for its shadow-ray weight.
                rmLayerRemainingT = trialWeight;
                vec4 shaded = rmShadeSolidHit(hitRoot, hitNode, hitBrush,
                                              lobePos, lobeDir, hitNormal);
                float alpha = rvmEnabled() ? clamp(shaded.a, 0.0, 1.0) : 1.0;
                vec3 layerCol = shaded.rgb;
                if (!isReflection) {
                    thickness = min(hitT, max(wp.maxThickness, 0.0));
                    if (refrDepth < 0.0) {
                        // Measured normal water column depth for contact foam
                        // and volumetric in-scatter: the refracted ray's path
                        // length projected onto the interface normal.
                        refrDepth = hitT * abs(dot(lobeDir, N));
                    }
                    vec3 mediumTrans = exp(-min(
                        wp.absorption * max(thickness * wp.absorptionScale, 0.0),
                        vec3(2.5)));
                    float depthFade = 1.0 - exp(-thickness * max(wp.depthFalloff, 1e-4));
                    if (wp.tintShoreFadeDepth > 0.001 && thickness > 1e-4) {
                        depthFade *= smoothstep(0.0, max(wp.tintShoreFadeDepth, 1e-4),
                                                thickness);
                    }
                    float tintBlend = clamp(depthFade * wp.waterTint, 0.0,
                                            clamp(1.0 - wp.transparency, 0.0, 1.0));
                    layerCol = mix(layerCol * mediumTrans, wp.waterColor, tintBlend);
                }
                float wgt;
                float nextLayerT;
                rmTransportAddLayer(accumCol, accumA, layerCol, alpha,
                                    wgt, nextLayerT);
                if (!rvmEnabled()) {
                    accumCol = layerCol;
                    accumA = 1.0;
                    break;
                }
                rvmStatAdd(RV_STAT_TRANSPORT_LAYERS, 1u);
                if (transportDebug) {
                    ++rmTransportLayerCount;
                    rmTransportRemainingT = nextLayerT;
                }
                if (rmTransportTerminated(accumA, alpha)) {
                    rvmStatTerminated(lobeClass);
                    rvmStatAdd(RV_STAT_TRANSPORT_TERMINATED, 1u);
                    if (transportDebug) ++rmTransportTerminations;
                    break;
                }
                layerT = nextLayerT;
                if (layer + 1 >= maxLobeLayers) break;
                tStart = hitT + max(rmHitEpsilon(rmNodeSize(hitNode), hitT) * 2.0,
                                    1.0e-4);
            }
            layerT = max(1.0 - accumA, 0.0);
            if (layerT > 1.0e-5) {
                vec3 bg = rmWaterLobeBackground(isReflection, lobeDir, toSun, wp);
                accumCol += layerT * bg;
            }
            lobeCol = accumCol;
        } else {
            // Authored gate disabled the lobe; record the zero-weight test and
            // resolve this ray class for the pixel.
            rvmTestRay(pixel, lobeClass, 0.0, false, 0.0);
            lobeCol = rmWaterLobeBackground(isReflection, lobeDir, toSun, wp);
        }
        rvmMarkClassResolved(pixel, lobeClass);
        if (isReflection) reflCol = lobeCol; else refrCol = lobeCol;
    }

    // ── Compose exactly like the raster water surface ──
    // reflMix (computed above, identical expression) is the mirror amount
    // matching WaterSurface.glsl. A gated lobe (R4 skip weight or the T2
    // distance cap) contributes the procedural sky fallback it just took
    // instead of a marched hit.
    vec3 color = refrCol;
    if (reflectionAllowed) color = mix(refrCol, reflCol, reflMix);

    // Existing per-layer water authoring fields now drive the SDF water path:
    // single-scattering water-volume in-scatter on the refracted side, then
    // breaking-crest and shoreline-contact foam using the already-evaluated
    // Gerstner sample and the measured refracted column depth.
    const float time = sky.windTime;
    const float sunVisibility = clamp(1.0 - surfaceShadow, 0.0, 1.0);
    const vec3 sunColor = max(ubo.lightColor, vec3(0.0));
    const float volumetricDepth = max(refrDepth, 0.0);
    const vec3 inScatter = waterVolumetricInscatter(
        wp, -V, toSun, volumetricDepth, sunColor * sunVisibility);
    color += inScatter * (reflectionAllowed ? (1.0 - reflMix) : 1.0);
    if (moonLightOn) {
        // Moonlit water-column scattering (same scattering coefficients/phase)
        // and the BRDF highlight from the physical lunar direction.
        vec3 moonIn = waterVolumetricInscatter(
            wp, -V, toMoon, volumetricDepth, moonColor);
        color += moonIn * (reflectionAllowed ? (1.0 - reflMix) : 1.0) * 0.6;
        color += rmWaterMoonSpecular(Nw, V, toMoon, moonColor, wp);
    }

    foamCrestOut = waterCrestFoam(wave.crest, wave.slope, hitPos, time,
                                  refrDepth, wp);
    foamContactOut = waterContactFoam(refrDepth, wave.crest, hitPos, time, wp);
    waterDepthOut = refrDepth;
    const float foamMask = clamp(max(foamCrestOut, foamContactOut), 0.0, 1.0);
    if (foamMask > 0.0) {
        vec3 foamRadiance = waterFoamRadiance(wp, sunColor, sunVisibility);
        if (moonLightOn)
            foamRadiance += max(wp.foamColor, vec3(0.0)) * moonColor * 0.35;
        color = mix(color, foamRadiance, foamMask);
    }
    return color * mix(1.0, 0.55, surfaceShadow);
}

#endif // OCTREE_SOLID_ONLY_SHADE

#ifndef OCTREE_WATER_ONLY_SHADE
// Compact water-surface response for a water layer reached behind a
// transparent solid hit by the primary continuation trace. The solid shading
// pipeline deliberately does not compile shadeRaymarchWaterSDF (its
// refraction/reflection lobe marches and secondary solid shading), so this
// reproduces the opaque water composition from the shared background helper:
//   * deep-water tint + procedural sky (refraction side) and procedural sky +
//     optional cloud reflection (reflection side) via rmWaterLobeBackground,
//     composed with the same authored Fresnel/strength mirror mix and gates;
//   * the flat analytic SDF interface normal (no Gerstner swell/ripple) and
//     the same sun specular highlight as the primary water branch.
// No refracted bed, mirror-ray march or surface SDF shadow is traced here.
vec3 rmShadeCompactWaterHit(vec3 rd, vec3 acceptedNormal) {
    WaterParamsNamed wp = waterParamsNamed(waterParams[0]);
    vec3 N = normalize(acceptedNormal);
    if (dot(N, rd) > 0.0) N = -N;
    vec3 V = -rd;
    vec3 toSun = normalize(-ubo.lightDirection);
    const bool moonLightOn = ubo.moonLight.directionEnabled.w > 0.5;
    const vec3 toMoon = moonLightOn
        ? -normalize(ubo.moonLight.directionEnabled.xyz) : vec3(0.0, 1.0, 0.0);
    const vec3 moonColor = moonLightOn
        ? max(ubo.moonLight.colorShadow.rgb, vec3(0.0)) : vec3(0.0);
    float ndv = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = clamp(0.02 + 0.98 * pow(1.0 - ndv,
                          clamp(wp.fresnelPower, 1.0, 8.0)), 0.0, 1.0);
    float reflMix = wp.uniformReflection
        ? clamp(wp.reflectionStrength, 0.0, 1.0)
        : mix(fresnel, 1.0, clamp(wp.reflectionStrength, 0.0, 1.0));
    const bool reflectionAllowed =
        wp.enableReflection && ubo.reflectionsEnabled != 0u;
    vec3 color = rmWaterLobeBackground(false, rd, toSun, wp);
    if (reflectionAllowed) {
        vec3 reflDir = reflect(rd, N);
        reflDir = (length(reflDir.xz) > 1e-6 || reflDir.y > 1e-6)
            ? normalize(vec3(reflDir.x, max(reflDir.y, 0.0), reflDir.z))
            : N;
        vec3 reflCol = rmWaterLobeBackground(true, reflDir, toSun, wp);
        color = mix(color, reflCol, clamp(reflMix, 0.0, 1.0));
    }
    vec3 halfDir = normalize(toSun + V);
    float spec = pow(max(dot(N, halfDir), 0.0),
                     max(wp.specularPower, 1.0)) *
                 max(wp.specularIntensity, 0.0);
    color += vec3(1.0, 0.97, 0.90) * spec;
    if (moonLightOn)
        color += rmWaterMoonSpecular(N, V, toMoon, moonColor, wp);
    if (any(isnan(color)) || any(isinf(color))) color = wp.waterColor;
    return clamp(color, 0.0, 1.0);
}

// Front-to-back primary opacity accumulation for solid hits, plus the compact
// water response when the continuation reaches a later water layer. The first
// hit was already resolved by rmShadeResolvedHit (firstShading); continuation
// hits behind a partially transparent layer share the visibility-tested
// compact all-root trace (rmMarchIndirectRay with includeWaterRoots=true).
// Fully opaque textures (alpha = 1) stop after one layer and reproduce the
// historical output. A water continuation hit is shaded compactly and
// accumulated with the same transmittance/threshold; water is opaque in this
// composited response (alpha = 1), so it terminates the layer chain like the
// full primary water path's coverage.
vec4 rmShadeLayeredSolid(vec3 ro, vec3 rd, float firstT, uint firstNode,
                         uint firstRoot, int firstBrush, vec3 firstNormal,
                         RmHitShading firstShading) {
    const uint pixel = rvmPixelIndex();
    const bool vis = rvmEnabled();
    const bool transportContribution = rmTransportContribution();
    const float transportContributionEps = transportContribution
        ? rmTransportContributionEpsilon() : 0.0;
    const bool transportDebug = rmTransportDebugActive();
    const int maxLayers = vis ? clamp(int(pc.opacityLayers), 1, 16) : 1;
    vec3 accumColor = vec3(0.0);
    float accumOpacity = 0.0;
    float transmittance = 1.0;
    float t = firstT;
    uint node = firstNode;
    uint root = firstRoot;
    int brush = firstBrush;
    vec3 normal = firstNormal;

    for (int layer = 0; layer < maxLayers; ++layer) {
        vec3 curPos = ro + rd * t;
        vec3 layerColor;
        float alpha;
        const bool waterLayer = rmRoots[root].kind == 1u;
        if (waterLayer) {
            vec3 layerNormal = (dot(normal, normal) > 1e-12)
                ? normalize(normal) : vec3(0.0, 1.0, 0.0);
            layerColor = rmShadeCompactWaterHit(rd, layerNormal);
            alpha = 1.0;
        } else {
            rmInheritedLodSize = rmNodeSize(node);
            RmHitShading h;
            if (layer == 0) {
                h = firstShading;
            } else {
                h = rmResolveHitShading(rmRoots[root].node, node,
                                        brushIsValid(brush) ? brush : 0, curPos, rd, normal);
            }
            rmWriteFragGlobals(curPos, h);
            rmLayerRemainingT = transmittance;
            outColor = vec4(0.0);
            // Zero override: shadeSolidSurface derives the facet normal from the
            // marched hit positions, exactly like the raster path.
            shadeSolidSurface(vec3(0.0));
            layerColor = outColor.rgb;
            alpha = vis ? clamp(outColor.a, 0.0, 1.0) : 1.0;

            // One-bounce diffuse GI only on the camera-visible first layer, so
            // bounce rays are never multiplied by transparent layers.
#ifndef OCTREE_NO_DIFFUSE_GI
            if (layer == 0 && ubo.debugMode == 0 && ubo.diffuseGIEnabled != 0u) {
                layerColor += solidIndirectDiffuse(fragPosWorld,
                                                   fragIndirectNormal,
                                                   fragIndirectAlbedo,
                                                   fragIndirectAO);
            }
#endif
        }

        if (!vis) return vec4(layerColor, 1.0);

        // Shared front-to-back integration: C += T * alpha * layerColor,
        // A += T * alpha, T = 1 - A. The same helper drives the water lobe
        // layer chains so both transport paths share one recurrence.
        float weight;
        float remainingT;
        rmTransportAddLayer(accumColor, accumOpacity, layerColor, alpha,
                            weight, remainingT);
        rvmAccumulatePrimaryOpacity(pixel, alpha);
        transmittance = remainingT;
        if (transportDebug) {
            ++rmTransportLayerCount;
            rmTransportRemainingT = transmittance;
        }
        rvmStatAdd(RV_STAT_TRANSPORT_LAYERS, 1u);

        if (rmTransportTerminated(accumOpacity, alpha)) {
            if (transportDebug) ++rmTransportTerminations;
            rvmStatAdd(RV_STAT_TRANSPORT_TERMINATED, 1u);
            // With contribution-aware termination the pixel can stop below
            // the strict opacityThreshold; record the resolution in the map.
            if (transportContribution &&
                rmTransportTransmittance(accumOpacity) <=
                    transportContributionEps &&
                alpha < 0.9999 && accumOpacity < pc.opacityThreshold) {
                rvmMarkTerminated(pixel);
            }
            break;
        }
        if (layer + 1 >= maxLayers) {
            rvmMarkTerminated(pixel);
            rvmStatAdd(RV_STAT_TRANSPORT_TERMINATED, 1u);
            break;
        }

        // Continue the primary ray behind the accepted transparent hit with
        // the compact trilinear all-root trace (solid + water, no full
        // rmMarchRoot/displacement clone in the shading shader). The mandatory
        // visibility test runs inside rmMarchIndirectRay and rejects the
        // continuation with zero steps when the pixel has become resolved.
        // Under contribution-aware transport (E) the remaining transmittance
        // is the continuation's actual contribution weight; the reference
        // path keeps the historical unit weight.
        const float continuationWeight =
            transportContribution ? transmittance : 1.0;
        float eps = max(rmHitEpsilon(rmNodeSize(node), t) * 2.0, 1.0e-4);
        int steps = clamp(int(pc.primarySteps), RM_PRIMARY_MIN_STEPS,
                          RM_DISPLACEMENT_STEPS);
        vec3 nextPos;
        uint nextNode;
        uint nextRoot;
        vec3 nextNormal;
        if (!rmMarchIndirectRay(ro, rd, 1.0e30, steps, continuationWeight,
                                RV_CLASS_PRIMARY, t + eps, false, true,
                                nextPos, nextNode, nextRoot, nextNormal)) {
            break;
        }
        if (nextNode == RM_INVALID_NODE) break;
        t = dot(nextPos - ro, rd);
        node = nextNode;
        root = nextRoot;
        brush = (rmRoots[nextRoot].kind == 1u)
            ? RAYMARCH_DISCARD_BRUSH : rmCachedBrush(nextNode);
        normal = nextNormal;
    }

    if (transportDebug) rmTransportRemainingT = transmittance;
    return rmTransportFinalizeSolid(accumColor, accumOpacity);
}

#endif // OCTREE_WATER_ONLY_SHADE

// Final per-pixel visibility record for the two visibility debug views. This
// runs after the case's normal primary accumulation (solid layer chain or the
// opaque water primary), so state/opacity describe the resolved pixel rather
// than the traversal's initial UNRESOLVED record.
vec4 rmVisibilityDebugColor() {
    if (!rvmEnabled()) return vec4(0.15, 0.15, 0.15, 1.0);
    const uint word = rvmLoadWord(rvmPixelIndex());
    if (ubo.debugMode == DEBUG_MODE_VISIBILITY_STATE) {
        const uint state = rvmWordState(word);
        vec3 color = vec3(0.2);
        if (state == RV_STATE_OPAQUE) color = vec3(0.0, 1.0, 0.0);
        else if (state == RV_STATE_TRANSPARENT) color = vec3(1.0, 1.0, 0.0);
        else if (state == RV_STATE_TERMINATED) color = vec3(1.0, 0.0, 0.0);
        // Class-resolved bits tint the blue channel so the same view also
        // exposes which ray classes have already been rejected.
        color.b += 0.35 * float(rvmWordMask(word)) / 255.0;
        return vec4(color, 1.0);
    }
    return vec4(vec3(0.05 + 0.95 * rvmWordOpacity(word)), 1.0);
}

// Optional unified-ray-transport diagnostics (modes 134/135/137). These read
// the per-invocation transport counters above, which are only updated while a
// transport debug view is active, so the production path stays free of the
// instrumentation work.
vec4 rmTransportDebugColor() {
    if (ubo.debugMode == DEBUG_MODE_TRANSPORT_LAYERS) {
        float maxLayers = float(max(clamp(int(pc.opacityLayers), 1, 16), 1));
        float layers = clamp(float(rmTransportLayerCount) / maxLayers, 0.0, 1.0);
        float t = clamp(rmTransportRemainingT, 0.0, 1.0);
        return vec4(layers, t, 1.0 - t, 1.0);
    }
    if (ubo.debugMode == DEBUG_MODE_TRANSPORT_CONTRIBUTION) {
        uint word = rvmEnabled() ? rvmLoadWord(rvmPixelIndex()) : 0u;
        float term = clamp(float(rmTransportTerminations), 0.0, 1.0);
        float opacity = rvmEnabled() ? rvmWordOpacity(word) : rmTransportRemainingT;
        float rej = clamp(float(rmTransportRejections) / 8.0, 0.0, 1.0);
        return vec4(term, opacity, rej, 1.0);
    }
    // DEBUG_MODE_TRANSPORT_TRAVERSAL: R/G/B heat from primary march
    // iterations, layer count and active transport flags.
    float t = clamp(float(rmDebugIterations) / 1024.0, 0.0, 1.0);
    vec3 heat = mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 0.0),
                    clamp(t * 2.0, 0.0, 1.0));
    heat = mix(heat, vec3(1.0, 0.0, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
    float flags = float(pc.transportFlags & RM_TRANSPORT_ALL) /
                  float(RM_TRANSPORT_ALL);
    return vec4(heat.r, heat.g, 0.5 + 0.5 * flags, 1.0);
}

// Shade one accepted primary hit. ro/rd reconstruct the camera ray; hitPos,
// t, node, root, brush and the accepted geometric normal come from the
// traversal (pass 1) either as function arguments (single-pass) or from the
// hit record texture (split pass). nearestT is consumed by the debug views and
// by the water shading body's distance contract (T2, RM_WATER_* above); the
// solid body itself needs no ray distance.
void rmShadeResolvedHit(vec3 ro, vec3 rd, vec3 hitPos, float nearestT,
                        uint nearestNode, uint nearestRoot, int nearestBrush,
                        vec3 nearestNormal) {
    rmCount(RM_COUNTER_HITS);
    rmTransportLayerCount = 0;
    rmTransportTerminations = 0;
    rmTransportRejections = 0;
    rmTransportRemainingT = 1.0;
    if (ubo.debugMode == DEBUG_MODE_SDF_ITERATIONS) {
        const float t = clamp(float(rmDebugIterations) / 1024.0, 0.0, 1.0);
        vec3 heat = mix(vec3(0.0, 0.0, 0.8), vec3(0.1, 0.9, 0.2),
                        clamp(t * 2.0, 0.0, 1.0));
        heat = mix(heat, vec3(0.95, 0.1, 0.05), clamp(t * 2.0 - 1.0, 0.0, 1.0));
        outColor = vec4(heat, 1.0);
        return;
    }
    // Effective primary LOD at the accepted hit. Preserved verbatim so every
    // shadow ray launched while shading this surface evaluates the same octree
    // representation (rmShadowMarchRoot). rmTraversePrimary also sets it for
    // the single-pass path; the split shading pass has no traversal state, so
    // it is recomputed here from the record's node index.
    rmInheritedLodSize = rmNodeSize(nearestNode);
    const bool isWater = rmRoots[nearestRoot].kind == 1u;
    // rmHitAllowed() already rejected solid DISCARD_BRUSH_INDEX cells and
    // non-upward water faces. Keep the solid guard as a defensive backstop;
    // water shading is driven by the +Y surface geometry, not the material
    // index (shore cells may still carry the NormalBrush discard value).
    if (!isWater && nearestBrush == RAYMARCH_DISCARD_BRUSH) discard;
#ifdef OCTREE_SOLID_ONLY_SHADE
    // The solid shading pipeline owns non-water pixels; the water pipeline
    // owns water pixels. Both passes are fullscreen with depth test/write
    // disabled and write disjoint pixels into the same solid colour target.
    if (isWater) { discard; return; }
#endif
#ifdef OCTREE_WATER_ONLY_SHADE
    if (!isWater) { discard; return; }
#endif

    // Water hits use the analytic SDF normal directly: a water node is not a
    // terrain material cell, so the displacement and brush-blend machinery
    // (which follows a terrain height map) must not perturb its interface
    // normal. Keeping the water normal clean is what makes the
    // reflection/refraction directions stable pixel-to-pixel.
    vec3 normal = vec3(0.0);
    RmHitShading solidHit;
#ifndef OCTREE_SOLID_ONLY_SHADE
    if (isWater) {
        // Reuse the normal rmHitAllowed already solved at this exact hit.
        vec3 sdfNormal = (dot(nearestNormal, nearestNormal) > 1e-12)
            ? normalize(nearestNormal)
            : normalize(rmNodeNormal(nearestNode, hitPos));
        if (dot(sdfNormal, rd) > 0.0) sdfNormal = -sdfNormal;

        // The analytic gradient above is the TRILINEAR cell gradient, so it
        // jumps at every cell boundary and flat-shades curved water bodies
        // (the transparent spheres) into large facets. The raster water mesh
        // does not show those facets because it interpolates the per-vertex
        // cell normals across each Surface-Nets triangle. Reconstruct the same
        // local fan and barycentrically blend its corner normals. Flat water
        // (|n.y| ~ 1) keeps the cheap analytic normal: there are no visible
        // facets to remove and the lake covers most of the screen.
        normal = sdfNormal;
        if (abs(sdfNormal.y) < 0.999) {
            uint rootNode = rmRoots[nearestRoot].node;
            bool nonSurfaceStop;
            uint blendCell = rmFindNodeFromStack(rootNode, nearestNode, hitPos,
                                                 nonSurfaceStop);
            if (blendCell == RM_INVALID_NODE || nonSurfaceStop) blendCell = nearestNode;
            // Only the interpolated per-cell normals are consumed here.
            RmSurfaceBlend waterBlend = rmBlendAtHit(rootNode, blendCell, hitPos);
            if (dot(waterBlend.normal, waterBlend.normal) > 1e-12) {
                normal = normalize(waterBlend.normal);
                if (dot(normal, rd) > 0.0) normal = -normal;
            }
        }
    }
#endif // OCTREE_SOLID_ONLY_SHADE
#ifndef OCTREE_WATER_ONLY_SHADE
    if (!isWater) {
        // Material / mapping payload of the hit cell. rmResolveHitShading()
        // reconstructs the same up-to-three-material barycentric blend the
        // raster TCS produces for the triangle under the hit, at the
        // undisplaced base point the raster TES samples.
        int material = brushIsValid(nearestBrush) ? nearestBrush : 0;
        uint rootNode = rmRoots[nearestRoot].node;
        solidHit = rmResolveHitShading(rootNode, nearestNode, material,
                                       hitPos, rd, nearestNormal);
        normal = solidHit.normal;
        rmWriteFragGlobals(hitPos, solidHit);
    }
#endif // OCTREE_WATER_ONLY_SHADE

#ifndef OCTREE_WATER_ONLY_SHADE
    // ── True-displacement diagnostics ─────────────────────────────────────
    // These views are produced by the same march that shaded the hit, so they
    // show the actual traversal values (not a parallel approximation).
    if (!isWater && ubo.debugMode >= DEBUG_MODE_ORIGINAL_SDF_SURFACE &&
        ubo.debugMode <= DEBUG_MODE_SHADOW_LOD_MISSING) {
        float bound = max(solidHit.dispBound, 1.0e-6);
        int mode = ubo.debugMode;
        if (mode == DEBUG_MODE_ORIGINAL_SDF_SURFACE) {
            vec3 baseN = rmNodeNormal(nearestNode, hitPos);
            outColor = vec4(normalize(baseN) * 0.5 + 0.5, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_MAGNITUDE) {
            float s = clamp(rmDebugDisplacement / bound, -1.0, 1.0);
            vec3 c = (s >= 0.0) ? mix(vec3(0.5), vec3(0.0, 1.0, 0.0), s)
                                : mix(vec3(0.5), vec3(1.0, 0.0, 0.0), -s);
            outColor = vec4(c, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_BOUNDS) {
            // Green: the hit sits inside the conservative |disp| band.
            // Red: outside (the base distance property governs the step).
            float inside = step(abs(rmDebugDisplacement), bound + 1.0e-4);
            outColor = vec4(1.0 - inside, inside, 0.0, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACED_NORMALS) {
            outColor = vec4(normalize(normal) * 0.5 + 0.5, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_ITERATIONS) {
            float t = clamp(float(rmDebugIterations) / 128.0, 0.0, 1.0);
            vec3 heat = mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 0.0), clamp(t * 2.0, 0.0, 1.0));
            heat = mix(heat, vec3(1.0, 0.0, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
            outColor = vec4(heat, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_STEP) {
            float px = rmDebugStep / max(rmPixelWorldSize(nearestT), 1.0e-6);
            float t = clamp(px / 16.0, 0.0, 1.0);
            vec3 heat = mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 0.0), clamp(t * 2.0, 0.0, 1.0));
            heat = mix(heat, vec3(1.0, 0.0, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
            outColor = vec4(heat, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_RESIDUAL) {
            float eps = rmHitEpsilon(rmNodeSize(nearestNode), nearestT);
            float t = clamp(rmDebugResidual / max(eps, 1.0e-6), 0.0, 1.0);
            vec3 heat = mix(vec3(0.0, 1.0, 0.0), vec3(1.0, 0.0, 0.0), t);
            outColor = vec4(heat, 1.0);
            return;
        }
        // Both SDF-shadow debug views trace the same ray from the hit (the
        // only difference is which value is displayed). ONE call site keeps
        // the inlined shadow march to a single copy — each extra site is a
        // full clone in the compiled fragment.
        const bool wantsShadowDebug =
            (mode == DEBUG_MODE_DISPLACEMENT_SHADOW) ||
            (mode >= DEBUG_MODE_PRIMARY_LOD && mode <= DEBUG_MODE_SHADOW_LOD_MISSING);
        float debugShadow = 0.0;
        if (wantsShadowDebug) {
            int shadowHint;
            debugShadow = solidShadowTrace(hitPos, normalize(normal),
                                           normalize(-ubo.lightDirection),
                                           RV_CLASS_SHADOW, 1.0, shadowHint);
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_SHADOW) {
            float steps = clamp(float(rmDebugShadowSteps) / 128.0, 0.0, 1.0);
            outColor = vec4(steps, debugShadow, 0.0, 1.0);
            return;
        }
        if (mode >= DEBUG_MODE_PRIMARY_LOD && mode <= DEBUG_MODE_SHADOW_LOD_MISSING) {
            // The shadow trace fills the inherited-LOD / missing-LOD telemetry.
            float shadow = debugShadow;
            float visibility = clamp(1.0 - shadow, 0.0, 1.0);
            float rootSize = max(rmNodeSize(rmRoots[nearestRoot].node), 1.0e-6);
            float primaryLevel = clamp(log2(rootSize /
                                            max(rmShadowDebugPrimaryLod, 1.0e-6)) / 12.0,
                                       0.0, 1.0);
            if (mode == DEBUG_MODE_PRIMARY_LOD) {
                outColor = vec4(rmLodHeat(primaryLevel), 1.0);
                return;
            }
            if (mode == DEBUG_MODE_SHADOW_LOD) {
                // Green = every sampled shadow cell equals the primary hit's
                // effective cell size; red = a different representation was
                // sampled (the explicit missing-LOD fallback).
                float ok = (rmShadowDebugLodMismatch == 0) ? 1.0 : 0.0;
                outColor = vec4(1.0 - ok, ok, 0.0, 1.0);
                return;
            }
            if (mode == DEBUG_MODE_SHADOW_VISIBILITY) {
                outColor = vec4(1.0 - visibility, visibility, 0.0, 1.0);
                return;
            }
            if (mode == DEBUG_MODE_SHADOW_DISTANCE) {
                float maxT = (ubo.shadowMaxDistance > 0.0)
                    ? ubo.shadowMaxDistance : max(ubo.farPlane, 1.0);
                float t = clamp(rmDebugShadowT / max(maxT, 1.0e-4), 0.0, 1.0);
                vec3 heat = mix(vec3(0.0, 1.0, 0.2), vec3(1.0, 0.0, 0.0), t);
                outColor = vec4(heat, 1.0);
                return;
            }
            // DEBUG_MODE_SHADOW_LOD_MISSING: red marks a sample/region where the
            // inherited cell size was not representable and the explicit
            // coarser fallback ran.
            float missing = (rmShadowDebugMissingLod != 0) ? 1.0 : 0.0;
            outColor = vec4(missing, 1.0 - missing, 0.0, 1.0);
            return;
        }
    }

#endif // OCTREE_WATER_ONLY_SHADE

    // Per-layer SDF inspection: tint the raymarched isosurface with the owning
    // layer's hue and overlay the leaf cell that produced the hit. This view
    // deliberately bypasses shading so the octree discretization (cell size,
    // per-leaf identity, pruned-node fallback, missing corners) is what the
    // image shows. Only the solid raymarch path can produce it (the mode
    // forces that path in MyApp).
    if (ubo.debugMode == DEBUG_MODE_OCTREE_SDF_RAYMARCH) {
        vec3 layerColor = rmLayerDebugColor(rmRoots[nearestRoot].layerId);
        float depth = rmCellDepth(rmRoots[nearestRoot].node, nearestNode);
        vec3 color = layerColor * (0.60 + 0.40 * depth);

        // Per-leaf identity so neighbouring cells are distinguishable even on
        // locally flat ground.
        color *= rmNodeIsLeaf(nearestNode) ? (0.70 + 0.30 * rmHash01(nearestNode)) : 0.55;

        // Leaf-cell outline: the edge of the cell's surface patch. The outer
        // lines are the shared cell edges, so the lattice exposes the cell size
        // without turning whole axis-aligned faces white.
        vec3 cell = rmCellLocal(nearestNode, hitPos);
        color = mix(color, vec3(1.0), 0.65 * rmCellEdge(cell));

        // Non-leaf hits only occur when a surface child was pruned by NODE_CAP
        // (or the stack budget ran out): the march falls back to this node's
        // trilinear field. Flag them magenta with a diagonal hatch so coarsened
        // regions cannot be mistaken for real leaf detail.
        if (!rmNodeIsLeaf(nearestNode)) {
            float hatch = step(0.5, fract((cell.x + cell.y + cell.z) * 8.0));
            color = mix(color, vec3(1.0, 0.05, 0.85), 0.55 + 0.20 * hatch);
        }

        // Cells with INFINITY corner sentinels interpolate over their finite
        // corners only; tint them blue by how much data is missing.
        int finiteCorners = 0;
        for (int c = 0; c < 8; ++c)
            finiteCorners += rmIsFinite(rmNodeSdf(nearestNode, c)) ? 1 : 0;
        if (finiteCorners < 8) {
            float missing = float(8 - finiteCorners) / 8.0;
            color = mix(color, vec3(0.10, 0.40, 1.00), 0.55 * missing);
        }

        outColor = vec4(clamp(color, 0.0, 1.0), 1.0);
        return;
    }

    // Raymarch hit LOD: one hue per stored-cell level of the accepted hit.
    // Level 0 is the layer root and each subdivision adds one, so the flat
    // colour bands show exactly which LOD the distance gate (solid) or
    // RM_WATER_LOD_SCALE (water) stopped the descent at. Adjacent bands differ
    // by a factor of two in cell size.
    if (ubo.debugMode == DEBUG_MODE_HIT_LOD) {
        const float rootSize =
            max(rmNodeSize(rmRoots[nearestRoot].node), 1.0e-6);
        const float hitSize = max(rmNodeSize(nearestNode), 1.0e-6);
        const float level = clamp(log2(rootSize / hitSize), 0.0, 24.0);
        // The eight hues repeat every eight levels; darkening with the absolute
        // level keeps a deep (fine) cell from looking like a shallow one.
        vec3 levelColor =
            rmLevelColor(level) * (0.45 + 0.55 * clamp(level / 24.0, 0.0, 1.0));
        // Non-leaf hits are the pruned/stack-exhausted fallback: hatch them so
        // a coarsened region cannot be mistaken for a real leaf level.
        if (!rmNodeIsLeaf(nearestNode)) {
            const vec3 cell = rmCellLocal(nearestNode, hitPos);
            const float hatch =
                step(0.5, fract((cell.x + cell.y + cell.z) * 8.0));
            levelColor = mix(levelColor, vec3(1.0), 0.35 + 0.35 * hatch);
        }
        outColor = vec4(levelColor, 1.0);
        return;
    }

#ifndef OCTREE_SOLID_ONLY_SHADE
    // Water layers: the octree stores the water volume, so the marched hit is
    // its top surface. Shade it with the same wind-driven swell + raymarched
    // reflection/refraction response as the raster water surface. The SDF path
    // traces both lobes through the octree itself (no screen-space/previ-
    // ous-frame dependency).
    if (isWater) {
        WaterParamsNamed wp = waterParamsNamed(waterParams[0]);
        vec3 N = normalize(normal);
        vec3 V = -rd;
        // Wind-driven swell: animated interface normal + a small upward-only
        // surface offset (the flat SDF plane carries the same wave motion the
        // raster TES/FS produce from the shared fBm wind field).
        // Screen-space footprint of this pixel on the water plane: the wave
        // field's analytic AA fades any swell band that would alias (the
        // raster path passes dFdx/dFdy; ray hits have no such derivatives, so
        // use the distance and the projection's pixel angle instead).
        float hitDist = length(hitPos - ubo.viewPosition);
        float pixelAngle = 2.0 / max(abs(ubo.viewProjection[1][1]) *
                                     max(pc.viewport.y, 1.0), 1e-6);
        vec2 waveStep = vec2(hitDist * pixelAngle);
        // Same ripple-detail LOD band as the raster surface (WaterSurface.glsl).
        float waveDetail = 1.0 - smoothstep(200.0, 1000.0, hitDist);
        RmWaterSurface wave = rmWaterSurface(wp, hitPos, N, waveDetail,
                                             vec2(waveStep.x, 0.0),
                                             vec2(0.0, waveStep.y));
        vec3 Nw = wave.normal;
        if (!(dot(Nw, Nw) > 0.25)) Nw = N;
        // Never push the mirror origin below the flat interface: a trough
        // below a shallow bed would start the secondary ray inside terrain and
        // produce holes/speckles.
        vec3 shadePos = hitPos + N * min(max(wave.height, 0.0), 1.0);
        // nearestT is the accepted camera-ray distance from the traversal, so
        // the body bounds both secondary lobes without recomputing it (the
        // local hitDist above stays as-is: it feeds the wave footprint, and
        // reusing nearestT there would perturb the near-water AA by rounding).
        float foamCrest = 0.0;
        float foamContact = 0.0;
        float waterDepth = -1.0;
        vec3 color = shadeRaymarchWaterSDF(wp, hitPos, shadePos, N, Nw, V,
                                           nearestT, 1.0, wave,
                                           foamCrest, foamContact, waterDepth);
        // Sun specular highlight (the raster water adds it separately).
        vec3 toSun = normalize(-ubo.lightDirection);
        vec3 halfDir = normalize(toSun + V);
        float spec = pow(max(dot(Nw, halfDir), 0.0), max(wp.specularPower, 1.0)) *
                     max(wp.specularIntensity, 0.0);
        color += vec3(1.0, 0.97, 0.90) * spec;
        if (any(isnan(color)) || any(isinf(color))) color = wp.waterColor;
        const bool transportDebug = rmTransportDebugActive();
        if (ubo.debugMode == DEBUG_MODE_VISIBILITY_STATE ||
            ubo.debugMode == DEBUG_MODE_VISIBILITY_OPACITY ||
            transportDebug) {
            // A primary water hit is opaque in the composited surface; record
            // that final coverage before showing the debug state/opacity.
            if (rvmEnabled())
                rvmAccumulatePrimaryOpacity(rvmPixelIndex(), 1.0);
            if (transportDebug) {
                rmTransportLayerCount = 1;
                rmTransportRemainingT = 0.0;
                outColor = rmTransportDebugColor();
            } else {
                outColor = rmVisibilityDebugColor();
            }
            return;
        }
        // Unified traversal closes the visibility-map gap where a normal
        // water hit used to leave the pixel UNRESOLVED (previously only the
        // visibility debug branch published the water opacity).
        if (rmTransportUnified() && rvmEnabled())
            rvmAccumulatePrimaryOpacity(rvmPixelIndex(), 1.0);
        if (ubo.debugMode == DEBUG_MODE_WATER_FOAM_MASK) {
            outColor = vec4(clamp(foamCrest, 0.0, 1.0),
                            clamp(foamContact, 0.0, 1.0), 0.0, 1.0);
            return;
        }
        if (ubo.debugMode == DEBUG_MODE_WATER_CONTACT) {
            outColor = vec4(clamp(0.5 + 0.5 * wave.crest, 0.0, 1.0),
                            clamp(foamContact, 0.0, 1.0), 0.0, 1.0);
            return;
        }
        if (ubo.debugMode == DEBUG_MODE_SHORE_DIRECTION) {
            vec2 sd = waterFallbackWaveDir(wp);
            // RG = packed fallback direction (xz), B = measured-depth flag
            // (0 in the SDF raymarch path: no screen-space depth gradient).
            outColor = vec4(sd.x * 0.5 + 0.5, sd.y * 0.5 + 0.5, 0.0, 1.0);
            return;
        }
        outColor = vec4(clamp(color, 0.0, 1.0), 1.0);
        return;
    }

#endif // OCTREE_SOLID_ONLY_SHADE

#ifndef OCTREE_WATER_ONLY_SHADE
    // Solid layers: front-to-back opacity accumulation with continuation
    // behind partially transparent samples. The first hit (resolved above)
    // uses firstShading; opaque textures (alpha = 1) terminate after one layer
    // with the historical output.
    outColor = rmShadeLayeredSolid(ro, rd, nearestT, nearestNode, nearestRoot,
                                   nearestBrush, nearestNormal, solidHit);
    if (ubo.debugMode == DEBUG_MODE_VISIBILITY_STATE ||
        ubo.debugMode == DEBUG_MODE_VISIBILITY_OPACITY ||
        rmTransportDebugActive()) {
        outColor = rmTransportDebugActive()
            ? rmTransportDebugColor() : rmVisibilityDebugColor();
        return;
    }
#endif // OCTREE_WATER_ONLY_SHADE
}

#endif // OCTREE_RAYMARCH_SHADE_BODY_GLSL
