#ifndef ATMOSPHERIC_SDF_GLSL
#define ATMOSPHERIC_SDF_GLSL

// ── Atmospheric SDF weather mode ────────────────────────────────────────────
// Raymarches an infinite / distance-faded field of brush SDF primitives placed
// by one of three configurable positioning systems and composites it in the
// final post pass before the scene atmosphere. The primitive shapes come from
// the exact same include the brush preview and octree/brush field use
// (../brush/BrushSdfPrimitives.glsl), driven by the sky.atmSdf* fields in the
// canonical SkyUniform block (src/world/weather/AtmosphericSdfSettings).
//
// Placement comes from integer lattice cells of size `spacing`. Every cell
// owns one repetition center at
//     (vec3(c) + offset(c) * jitter) * spacing
// where offset(c) is in [-1, 1]^3 and comes from:
//   * positionMode 0 (default): 3D Fibonacci/golden-ratio low-discrepancy
//     sequence, no rg... dependency (the original look);
//   * positionMode 1: procedural blue-noise offsets from interleaved gradient
//     noise (IGN) projections of the cell lattice, no texture lookup;
//   * positionMode 2: 3D Perlin FBM offsets sampled at the cell coordinate
//     plus a fixed domain phase (`fbmFrequency` cells^-1, `fbmOctaves`,
//     `seed`), normalized 5x onto the full jitter range, using
//     noise/Perlin.glsl.
// Jitter is clamped to <= 0.25, so every center stays within +/-0.25 cells of
// its lattice point, and the 2x2x2 cells around the floor cell are the
// candidate neighborhood for the ray point. A shape whose bound radius exceeds
// about half the spacing can extend beyond that neighborhood and be clipped;
// keep `spacing` comfortably larger than the shape's conservative bound radius.
//
// Optional motion (both disabled by default, `sky.atmSdfMotion`):
//   * Wind-driven positions (`atmSdfMotion.x`): each cell samples the shared
//     wind velocity field `windSVF(cellCenter, time)` — the same ambient
//     vector-valued 3D Perlin fBm + Rankine tornado field used by vegetation,
//     clouds, dust and wind trails. There is no authored mean flow: the local
//     fBm vector IS the wind direction. The cell offset blends toward
//     `normalize(wind) * jitter` by `windMix = clamp(|wind| / 8, 0, 1)`:
//         offset' = offset * (1 - 0.5 * windMix)
//                 + normalize(wind) * jitter * 0.5 * windMix
//     Per-axis magnitude stays <= jitter <= 0.25, so the 2x2x2 candidate
//     neighborhood stays valid while cell positions visibly drift with the
//     live wind direction (which itself evolves with the wind clock).
//   * Organic rotation (`atmSdfMotion.y`): instead of the uniform world-Y
//     spin, every repetition gets its own smoothly tumbling quaternion from
//     `atmosphericSdfOrganicQuat`: a 3D Perlin-noise axis evaluated at the
//     cell coordinate plus a slow time drift, a deterministic per-cell phase
//     and rate, and the angular speed `organicSpin` (`rotationSpeed` when
//     non-zero, otherwise an intrinsic 0.5 rad/s). Composed on the authored
//     base rotation per cell.
// Infinite repetition keeps every cell; distance-fade mode gives each cell a
// deterministic per-cell density fade between fadeStart and fadeEnd relative
// to the camera, driven by a cheap priority hash, so shapes disappear smoothly
// with distance without temporal popping.
//
// Documented approximations / limitations:
//   * sdfType 10 (SVG extrusion) is CPU-only: exactly like the brush preview,
//     this mode renders the tapered-capsule fallback using the packed
//     primitive parameters.
//   * The conservative world bound radius (atmSdfColor.w / boundRadius) prunes
//     whole cells with a sphere test; a radius smaller than the true shape
//     extent can clip shapes, and shapes larger than ~half of `spacing` can
//     spill outside the 2x2x2 candidate neighborhood and be clipped there too.
//   * Perlin FBM positioning evaluates 3 scalar fBm fields per candidate cell
//     per ray-march step (octaves scale the cost); lower Steps/octaves if the
//     frame budget is tight. Blue-noise and Fibonacci are pure arithmetic.
//   * Wind-driven positions sample windSVF once per candidate cell per
//     ray-march step; organic rotation evaluates 3 single-octave Perlin taps
//     per candidate cell per step. Both are off by default; lowering Steps
//     reduces their cost when enabled.
//   * Blue-noise mode is a procedural blue-noise-like hash (IGN), not a
//     precomputed blue-noise texture.
//   * Optional mask mode (`sky.atmSdfMask`, `sky.atmSdfMaskParams`): when
//     enabled, a Perlin FBM or ridged Perlin coverage value is evaluated per
//     lattice cell. Cells below `maskThreshold` are skipped and surviving
//     cells scale their shape from `maskMinScale` at the blob edge to 1.0 in
//     the core, producing sparse blobs of repetitions. The mask is cell-space
//     (frequency in cell units) and only shrinks shapes, so the conservative
//     `boundRadius` remains valid. Disabled mode costs one compare per cell.
//   * Ray steps use a conservative 0.7 SDF factor; thin shapes can be stepped
//     over at large distances, so the march trades accuracy for the bounded
//     step count.
//
// Requires: the canonical `sky` SkyUniform block (set=0 binding=6 in the scene
// set, binding=21 in the post-process set), noise/Perlin.glsl for FBM mode and
// the shared wind field (WindField.glsl, set=0 binding=27) for wind-driven
// positions.
//
// Surface shading (sky.atmSdfMotion.z = surfaceMode, .w = brushIndex):
//   * Solid: samples the scene material arrays for the selected brush index
//     (triplanar albedo/normal/roughness/AO) and shades with the scene lights
//     from the bound scene UBO. Textures are sampled with explicit LOD 0.
//   * Water: selects waterParams[brushIndex] when that layer exists (falling
//     back to layer 0), applies the wind/ripple normal, Fresnel sky reflection
//     and a tinted refraction of the composed background colour.
// The post-process pass provides its own scene-resource copies at set 0:
//   binding 34 UniformObject (scene UBO, declared here as `sceneUbo`)
//   binding 35 albedoArray
//   binding 36 normalArray
//   binding 37 roughnessArray
//   binding 38 aoArray
//   binding 39 materials SSBO
//   binding 40 brushMap SSBO
//   binding 41 waterParams SSBO
// Dedicated bindings (instead of binding the scene descriptor set) keep the
// post layout valid whether its descriptor set is classic or descriptor-buffer
// based; all sets in one pipeline layout must agree on that flag.

#include "../../ssbo/Material.glsl"
#include "../../ssbo/WaterParams.glsl"
#include "../../ubo/UniformObject.glsl"
#include "../../types/WaterParamsNamed.glsl"
#include "../lighting/SceneLighting.glsl"
#include "../brush/BrushSdfPrimitives.glsl"
#include "../noise/Perlin.glsl"
#include "WindField.glsl"
#include "Gerstner.glsl"

layout(std140, set = 0, binding = 34) uniform AtmosphericSdfSceneBlock {
    UniformObject sceneUbo;
};
layout(set = 0, binding = 35) uniform sampler2DArray atmSdfAlbedoArray;
layout(set = 0, binding = 36) uniform sampler2DArray atmSdfNormalArray;
layout(set = 0, binding = 37) uniform sampler2DArray atmSdfRoughnessArray;
layout(set = 0, binding = 38) uniform sampler2DArray atmSdfAoArray;
layout(std430, set = 0, binding = 39) readonly buffer AtmosphericSdfMaterials {
    Material materials[];
};
layout(std430, set = 0, binding = 40) readonly buffer AtmosphericSdfBrushMap {
    uvec2 brushMap[];
};
layout(std430, set = 0, binding = 41) readonly buffer AtmosphericSdfWaterParams {
    WaterParams waterParams[];
};

int atmosphericSdfMaxBrushIndex() {
    uint n = min(materials.length(), brushMap.length());
    return (n > 0u) ? int(n) - 1 : 63;
}

int atmosphericSdfBrushLayer(int brush) {
    int b = clamp(brush, 0, atmosphericSdfMaxBrushIndex());
    uvec2 image = brushMap[b];
    int layer = (image.x == 2u) ? 0 : int(image.y);
    int maxLayer = max(textureSize(atmSdfAlbedoArray, 0).z - 1, 0);
    return clamp(layer, 0, maxLayer);
}

vec2 atmosphericSdfMappingUV(int axis, vec3 pos, vec3 n, vec2 scale) {
    vec2 uv;
    if (axis == 0) {
        uv = (n.x >= 0.0) ? vec2(-pos.z, -pos.y) : vec2(pos.z, -pos.y);
    } else if (axis == 1) {
        uv = (n.y >= 0.0) ? vec2(pos.x, pos.z) : vec2(pos.x, -pos.z);
    } else {
        uv = (n.z >= 0.0) ? vec2(pos.x, -pos.y) : vec2(-pos.x, -pos.y);
    }
    return uv * scale;
}

vec3 atmosphericSdfTriWeights(vec3 n) {
    vec3 w = abs(n);
    vec3 wt = max(vec3(0.0), w - vec3(sceneUbo.triplanarThreshold));
    float e = max(1.0, sceneUbo.triplanarExponent);
    if (e > 1.0) wt = pow(wt, vec3(e));
    float sum = wt.x + wt.y + wt.z;
    if (sum < 1.0e-5) return normalize(w + vec3(1.0e-5));
    return wt / sum;
}

vec3 atmosphericSdfNormalTexel(vec2 uv, int layer, vec4 normalParams) {
    vec3 n = textureLod(atmSdfNormalArray, vec3(uv, float(layer)), 0.0).rgb
             * 2.0 - 1.0;
    n = normalize(n);
    if (normalParams.x > 0.5) n.y = -n.y;
    if (normalParams.y > 0.5) n = vec3(n.z, n.y, n.x);
    return n;
}

vec3 atmosphericSdfTransformNormal(vec3 nSample, vec3 surfaceN) {
    vec3 axis = surfaceN;
    vec3 up = abs(axis.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(up, axis));
    vec3 B = cross(axis, T);
    return normalize(nSample.x * T + nSample.y * B + nSample.z * surfaceN);
}

vec3 atmosphericSdfSkyGradient(vec3 dir, float exponent) {
    float t = pow(clamp(dir.y * 0.5 + 0.5, 0.0, 1.0), max(exponent, 0.01));
    return mix(max(sky.horizonColor, vec3(0.0)),
               max(sky.zenithColor, vec3(0.0)), t);
}

// Single material solid shading for one atmospheric SDF hit. Mirrors the
// solid material path (triplanar albedo/normal/roughness/AO + scene lights)
// without the octree shadow/occlusion rays, which this post pass has no
// acceleration structure for. Shadows and displacement are intentionally not
// evaluated; the selected material's texture/lighting response is.
vec3 atmosphericSdfShadeSolid(int brush, vec3 p, vec3 geomN, vec3 V,
                              vec3 skyRadiance, vec3 sunDir, float dayFactor,
                              float roughnessSetting, float emission,
                              vec3 tint, vec3 shapeScale) {
    int mi = clamp(brush, 0, atmosphericSdfMaxBrushIndex());
    int layer = atmosphericSdfBrushLayer(mi);
    Material m = materials[mi];
    vec3 N = normalize(geomN);
    if (dot(N, V) < 0.0) N = -N;
    vec3 triW = atmosphericSdfTriWeights(N);

    float maxScale = max(max(abs(shapeScale.x), abs(shapeScale.y)),
                         abs(shapeScale.z));
    float period = max(maxScale * 2.0, 0.5);
    vec2 uvScale = vec2(1.0 / period);
    vec2 uvX = atmosphericSdfMappingUV(0, p, N, uvScale);
    vec2 uvY = atmosphericSdfMappingUV(1, p, N, uvScale);
    vec2 uvZ = atmosphericSdfMappingUV(2, p, N, uvScale);

    vec3 albedo = vec3(0.0);
    if (triW.x > 0.0)
        albedo += textureLod(atmSdfAlbedoArray, vec3(uvX, float(layer)), 0.0).rgb * triW.x;
    if (triW.y > 0.0)
        albedo += textureLod(atmSdfAlbedoArray, vec3(uvY, float(layer)), 0.0).rgb * triW.y;
    if (triW.z > 0.0)
        albedo += textureLod(atmSdfAlbedoArray, vec3(uvZ, float(layer)), 0.0).rgb * triW.z;
    albedo *= mix(vec3(1.0), max(tint, vec3(0.0)), 0.45);

    const bool sampleNormals =
        m.mappingParams.x > 0.5 || sceneUbo.normalMappingEnabled != 0u;
    vec3 worldNormal = N;
    if (sampleNormals) {
        vec3 n = vec3(0.0);
        if (triW.x > 0.0)
            n += atmosphericSdfNormalTexel(uvX, layer, m.normalParams) * triW.x;
        if (triW.y > 0.0)
            n += atmosphericSdfNormalTexel(uvY, layer, m.normalParams) * triW.y;
        if (triW.z > 0.0)
            n += atmosphericSdfNormalTexel(uvZ, layer, m.normalParams) * triW.z;
        if (dot(n, n) > 1.0e-8)
            worldNormal = atmosphericSdfTransformNormal(normalize(n), N);
    }

    float dx = step(triW.y, triW.x) * step(triW.z, triW.x);
    float dy = (1.0 - dx) * step(triW.z, triW.y);
    vec2 domUV = uvX * dx + uvY * dy + uvZ * (1.0 - dx - dy);
    float roughnessSample =
        textureLod(atmSdfRoughnessArray, vec3(domUV, float(layer)), 0.0).r;
    float aoSample = textureLod(atmSdfAoArray, vec3(domUV, float(layer)), 0.0).r;
    float roughnessValue =
        clamp(mix(roughnessSample, roughnessSetting, 0.5), 0.0, 1.0);
    if (sceneUbo.roughnessEnabled == 0u) roughnessValue = 0.0;

    float roughnessFactor = m.roughnessAOParams.x;
    float aoFactor = m.roughnessAOParams.y;
    float useAO = m.roughnessAOParams.z;
    float ambientFactor = m.materialFlags.z;
    float aoBlend = (useAO > 0.5 && sceneUbo.ambientOcclusionEnabled != 0u)
        ? clamp(aoSample, 0.0, 1.0) : 1.0;
    aoBlend = mix(1.0, aoBlend, aoFactor);

    float day = clamp(dayFactor, 0.0, 1.0);
    vec3 skyAmbient = max(skyRadiance, vec3(0.0));
    vec3 ambient = albedo * ambientFactor * aoBlend *
                   (0.18 + 0.30 * max(worldNormal.y, 0.0)) *
                   mix(0.35, 1.0, day);
    ambient += albedo * skyAmbient * aoBlend * 0.12;

    vec3 viewDir = normalize(V);
    float shininess = max(m.specularParams.y, 1.0);
    float specPower = max(mix(shininess, 1.0,
                              roughnessValue * roughnessFactor), 1.0);
    vec3 directDiffuse = vec3(0.0);
    vec3 directSpecular = vec3(0.0);

    uint dirCount = sceneUbo.lightCounts.x;
    uint pointCount = sceneUbo.lightCounts.y;
    const bool moonLightOn = sceneUbo.moonLight.directionEnabled.w > 0.5;
    uint lightCount = dirCount + pointCount + (moonLightOn ? 1u : 0u);
    for (uint i = 0u; i < lightCount; ++i) {
        vec3 L;
        vec3 radiance;
        if (i < dirCount) {
            DirectionalLightData light = sceneUbo.directionalLights[i];
#ifndef OCTREE_NO_PROCEDURAL_SDF
            const float spotFactor =
                sceneDirectionalSpotFactor(light, p, L) *
                sceneDirectionalSpotLiveGain(light);
            radiance = light.colorShadow.rgb * spotFactor;
#else
            L = -normalize(light.directionEnabled.xyz);
            radiance = light.colorShadow.rgb;
#endif
            if (i == 0u && sky.cloudsEnabled != 0u)
                radiance *= cloudSunTransmittance(p, L);
        } else if (i == dirCount && moonLightOn) {
            DirectionalLightData light = sceneUbo.moonLight;
            L = -normalize(light.directionEnabled.xyz);
            radiance = light.colorShadow.rgb;
            if (sky.cloudsEnabled != 0u)
                radiance *= cloudSunTransmittance(p, L);
        } else {
            uint pointIndex = i - dirCount - (moonLightOn ? 1u : 0u);
            PointLightData light = sceneUbo.pointLights[pointIndex];
            vec3 delta = light.positionRange.xyz - p;
            float distSq = dot(delta, delta);
            if (distSq < 1.0e-8) continue;
            float dist = sqrt(distSq);
            float range = light.positionRange.w;
            if (range > 0.0 && dist > range) continue;
            L = delta / dist;
            radiance = light.colorShadow.rgb *
                       sceneLightAttenuation(light.attenuation.xyz, dist);
        }
        float ndl = max(dot(worldNormal, L), 0.0);
        if (ndl <= 0.0) continue;
        directDiffuse += albedo * radiance * ndl;
        vec3 h = normalize(L + viewDir);
        float spec = pow(max(dot(worldNormal, h), 0.0), specPower) *
                     m.specularParams.x;
        directSpecular += radiance * spec * ndl;
    }
    if (dirCount == 0u && pointCount == 0u && !moonLightOn && day > 0.0) {
        vec3 L = normalize(sunDir);
        float ndl = max(dot(worldNormal, L), 0.0);
        vec3 radiance = vec3(1.0, 0.96, 0.88) * day;
        if (sky.cloudsEnabled != 0u)
            radiance *= cloudSunTransmittance(p, L);
        directDiffuse += albedo * radiance * ndl;
        vec3 h = normalize(L + viewDir);
        directSpecular += radiance * pow(max(dot(worldNormal, h), 0.0),
                                         specPower) * m.specularParams.x * ndl;
    }

    vec3 lit = ambient + directDiffuse + directSpecular;
    float reflStrength = m.tessLevelParams.z;
    if (reflStrength > 1.0e-4 && sceneUbo.reflectionsEnabled != 0u) {
        float ndv = clamp(dot(worldNormal, viewDir), 0.0, 1.0);
        float fresnel = 0.04 + 0.96 * pow(1.0 - ndv, 5.0);
        float mixF = mix(fresnel, 1.0, clamp(reflStrength, 0.0, 1.0)) *
                     (1.0 - clamp(roughnessValue * roughnessFactor, 0.0, 1.0));
        vec3 reflDir = reflect(-viewDir, worldNormal);
        vec3 skyApprox = atmosphericSdfSkyGradient(reflDir, sky.exponent) * aoBlend;
        lit = mix(lit, skyApprox, clamp(mixF, 0.0, 1.0));
    }

    vec3 emitColor = max(tint, vec3(0.0)) * max(emission, 0.0);
    float rim = pow(clamp(1.0 - abs(dot(worldNormal, viewDir)), 0.0, 1.0), 3.0)
                * max(emission, 0.0) * 0.5;
    lit += emitColor + albedo * rim;
    if (any(isnan(lit)) || any(isinf(lit))) lit = emitColor;
    return max(lit, vec3(0.0));
}

vec4 atmosphericSdfShadeWater(int brush, vec3 p, vec3 geomN, vec3 V,
                              float hitT, vec3 background, vec3 skyRadiance,
                              vec3 sunDir, float dayFactor, float time,
                              float opacity, float emission, vec3 tint,
                              vec3 shapeScale) {
    int waterCount = int(waterParams.length());
    int waterIdx = 0;
    if (waterCount > 0 && brush >= 0 && brush < waterCount) waterIdx = brush;
    WaterParamsNamed wp = waterParamsNamed(waterParams[waterIdx]);
    vec3 N = normalize(geomN);
    if (dot(N, V) < 0.0) N = -N;

    vec3 wind = windSVF(p, time);
    vec2 waveDir = (length(wind.xz) > 1.0e-4)
        ? normalize(wind.xz)
        : normalize(wp.waveDirection + vec2(1.0e-5, 0.0));
    float detail = 1.0 - smoothstep(200.0, 1000.0, hitT);
    vec3 Nw = waterRippleNormal(N, N, p, waveDir, time, wp, detail);
    if (!(dot(Nw, Nw) > 0.25)) Nw = N;

    float day = clamp(dayFactor, 0.0, 1.0);
    // The water palette owns the water colour; the atmospheric SDF `color`
    // stays the emission tint so the existing appearance control keeps its
    // meaning in both surface modes.
    vec3 waterTint = max(wp.waterColor, vec3(0.0));
    float thickness = max(max(abs(shapeScale.x), abs(shapeScale.y)),
                          max(abs(shapeScale.z), 0.25));
    vec3 transmittance = exp(-min(
        max(wp.absorption, vec3(0.0)) *
            max(thickness * max(wp.absorptionScale, 0.0), 0.0),
        vec3(2.5)));
    vec3 refr = mix(max(background, vec3(0.0)) * transmittance,
                    waterTint, clamp(mix(wp.waterTint, 0.65, 0.5),
                                     0.0, 1.0));

    vec3 reflDir = reflect(-normalize(V), Nw);
    reflDir.y = max(reflDir.y, 0.0);
    vec3 reflection = atmosphericSdfSkyGradient(reflDir, sky.exponent);
    reflection = mix(reflection, waterTint, 0.18);
    reflection += max(skyRadiance, vec3(0.0)) * 0.08;

    float ndv = clamp(dot(Nw, normalize(V)), 0.0, 1.0);
    float fresnel = clamp(0.02 + 0.98 * pow(1.0 - ndv,
                          clamp(wp.fresnelPower, 1.0, 8.0)), 0.0, 1.0);
    float reflMix = wp.uniformReflection
        ? clamp(wp.reflectionStrength, 0.0, 1.0)
        : mix(fresnel, 1.0, clamp(wp.reflectionStrength, 0.0, 1.0));
    if (!wp.enableReflection) reflMix = 0.0;
    vec3 color = mix(refr, reflection, clamp(reflMix, 0.0, 1.0));

    vec3 toSun = normalize(sunDir);
    vec3 halfDir = normalize(toSun + normalize(V));
    float spec = pow(max(dot(Nw, halfDir), 0.0), max(wp.specularPower, 1.0)) *
                 max(wp.specularIntensity, 0.0) * day;
    color += vec3(1.0, 0.97, 0.90) * spec * 0.6;
    if (sceneUbo.moonLight.directionEnabled.w > 0.5) {
        vec3 toMoon = -normalize(sceneUbo.moonLight.directionEnabled.xyz);
        vec3 moonRad = max(sceneUbo.moonLight.colorShadow.rgb, vec3(0.0));
        vec3 moonH = normalize(toMoon + normalize(V));
        float moonPower = max(mix(max(wp.specularPower, 1.0), 10.0, 0.55), 2.0);
        float moonSpec = pow(max(dot(Nw, moonH), 0.0), moonPower) *
                         max(wp.specularIntensity, 0.0) * 0.6 *
                         max(dot(Nw, toMoon), 0.0);
        color += moonRad * moonSpec;
    }
    color += waterTint * max(emission, 0.0) * 0.5;

    float transparency = clamp(wp.transparency, 0.0, 1.0);
    float alpha = opacity * clamp(mix(0.65, 1.0, fresnel) *
                                  mix(1.0, 0.85, transparency),
                                  0.05, 1.0);
    if (any(isnan(color)) || any(isinf(color))) color = waterTint;
    return vec4(max(color, vec3(0.0)), clamp(alpha, 0.0, 1.0));
}

// Quaternion product in xyzw order (a applied after b: rotate by b, then a).
vec4 atmosphericSdfQuatMul(vec4 a, vec4 b) {
    return vec4(a.w * b.xyz + b.w * a.xyz + cross(a.xyz, b.xyz),
                a.w * b.w - dot(a.xyz, b.xyz));
}

bool atmosphericSdfFinite4(vec4 v) {
    return !(any(isnan(v)) || any(isinf(v)));
}

bool atmosphericSdfFinite3(vec3 v) {
    return !(any(isnan(v)) || any(isinf(v)));
}

bool atmosphericSdfFiniteSettings() {
    return atmosphericSdfFinite4(sky.atmSdfMode) &&
           atmosphericSdfFinite4(sky.atmSdfLayout) &&
           atmosphericSdfFinite4(sky.atmSdfMaterial) &&
           atmosphericSdfFinite4(sky.atmSdfColor) &&
           atmosphericSdfFinite4(sky.atmSdfScale) &&
           atmosphericSdfFinite4(sky.atmSdfRotation) &&
           atmosphericSdfFinite4(sky.atmSdfPrimitive0) &&
           atmosphericSdfFinite4(sky.atmSdfPrimitive1) &&
           atmosphericSdfFinite4(sky.atmSdfExtras) &&
           atmosphericSdfFinite4(sky.atmSdfMotion) &&
           atmosphericSdfFinite4(sky.atmSdfMask) &&
           atmosphericSdfFinite4(sky.atmSdfMaskParams);
}

// Interleaved gradient noise (Jimenez): a cheap procedural blue-noise-like
// dither pattern used for the blue-noise positioning mode.
float atmosphericSdfIgn(vec2 uv) {
    return fract(52.9829189 * fract(dot(uv, vec2(0.06711056, 0.00583715))));
}

// Blue-noise positioning: project the 3D cell lattice onto three rotated 2D
// IGN planes (one per offset axis), offset by seed and channel so each axis has
// a distinct high-frequency pattern. Returns a value in [0,1).
float atmosphericSdfBlueNoise(ivec3 cell, int channel, float seed) {
    vec3 f = vec3(cell) + vec3(seed * 0.137, seed * 0.293, seed * 0.419);
    vec2 uv;
    if (channel == 0) {
        uv = f.xy;
    } else if (channel == 1) {
        uv = f.yz + vec2(17.31, 41.17);
    } else {
        uv = f.zx + vec2(-29.53, 11.71);
    }
    uv += float(channel) * vec2(73.1, 41.7);
    return atmosphericSdfIgn(uv);
}

// Perlin FBM positioning: three decorrelated scalar fBm fields evaluated at the
// cell coordinate (cell-space frequency, octaves), normalized to the full
// [-1,1] orbit and clamped. A fixed non-integer domain phase avoids the
// degenerate case where an integer frequency plus seed 0 samples the Perlin
// lattice exactly (where the noise is identically zero), and the 5x
// normalisation maps the roughly [-0.2,0.2] fBm output onto the full jitter
// range (uniform-offset std) instead of leaving most shapes parked near their
// lattice point.
vec3 atmosphericSdfFbmOffset(ivec3 cell, float seed, float frequency,
                             int octaves) {
    float s = mod(seed, 4096.0);
    vec3 q = vec3(cell) * frequency
           + vec3(0.31, 0.57, 0.73)
           + vec3(s * 0.137, s * 0.293, s * 0.419);
    float nx = fbm(q, octaves, 0.5, 2.0);
    float ny = fbm(q + vec3(17.31, 5.73, 41.17), octaves, 0.5, 2.0);
    float nz = fbm(q + vec3(-29.53, 43.19, 11.71), octaves, 0.5, 2.0);
    return clamp(vec3(nx, ny, nz) * 5.0, vec3(-1.0), vec3(1.0));
}

// Ridged multifractal mask: |Perlin| folded into a crease at zero and squared
// to sharpen ridge crests, normalized to [0,1].
float atmosphericSdfRidgedFbm(vec3 p, int octaves) {
    float total = 0.0;
    float norm = 0.0;
    float frequency = 1.0;
    float amplitude = 1.0;
    for (int i = 0; i < octaves; ++i) {
        float n = perlinNoise3D(p * frequency);
        float ridge = 1.0 - abs(n);
        ridge *= ridge;
        total += amplitude * ridge;
        norm += amplitude;
        amplitude *= 0.5;
        frequency *= 2.0;
    }
    return total / max(norm, 1.0e-6);
}

// Mask coverage in [0,1] for one repetition cell. Evaluated in cell space so
// the same seed/frequency produces coherent, cell-aligned blobs independent of
// world position; the phase and large domain offsets keep the mask decorrelated
// from the positioning field and avoid integer-lattice zero samples.
float atmosphericSdfMaskCoverage(ivec3 cell, float seed, float frequency,
                                 int octaves, int mode) {
    float s = mod(seed, 4096.0);
    vec3 q = vec3(cell) * frequency
           + vec3(37.1, 17.7, 53.3)
           + vec3(0.31, 0.57, 0.73)
           + vec3(s * 0.137, s * 0.293, s * 0.419);
    if (mode == 2) {
        float ridge = atmosphericSdfRidgedFbm(q, octaves);
        return clamp((ridge - 0.45) * 2.0, 0.0, 1.0);
    }
    return clamp(fbm(q, octaves, 0.5, 2.0) * 1.5 + 0.5, 0.0, 1.0);
}

// Per-cell offset in [-jitter, jitter]^3 for the selected positioning system.
vec3 atmosphericSdfCellOffset(ivec3 cell, int positionMode, float jitter,
                              float seed, float fbmFrequency, int fbmOctaves) {
    vec3 offset;
    if (positionMode == 1) {
        offset = vec3(atmosphericSdfBlueNoise(cell, 0, seed),
                      atmosphericSdfBlueNoise(cell, 1, seed),
                      atmosphericSdfBlueNoise(cell, 2, seed)) * 2.0 - 1.0;
    } else if (positionMode == 2) {
        offset = atmosphericSdfFbmOffset(cell, seed, fbmFrequency,
                                         fbmOctaves);
    } else {
        // Fibonacci / golden-ratio low-discrepancy sequence.
        float fi = float(cell.x) + 57.0 * float(cell.y) +
                   113.0 * float(cell.z) + seed;
        offset = fract(fi * vec3(0.61803398875, 0.75487766625,
                                 0.56984029099)) * 2.0 - 1.0;
    }
    return offset * jitter;
}

// Wind-driven position adjustment: blend the selected positioning offset
// toward the normalized local shared wind velocity at the nominal lattice
// center. `windSVF` = windAmbient(p,t) (3D vector Perlin fBm scaled by the
// wind amplitude, vertical component weighted) + up to 4 Rankine tornadoes.
// The 0.5 factor keeps |offset'| <= jitter <= 0.25 per axis, preserving the
// 2x2x2 candidate cell coverage.
vec3 atmosphericSdfWindOffset(ivec3 cell, vec3 offset, float spacing,
                              float jitter, float time) {
    vec3 wind = windSVF(vec3(cell) * spacing, time);
    if (!atmosphericSdfFinite3(wind)) return offset;
    float speed = length(wind);
    if (!(speed > 1.0e-5) || isinf(speed)) return offset;
    float windMix = clamp(speed / 8.0, 0.0, 1.0);
    vec3 windDir = wind / speed;
    return offset * (1.0 - 0.5 * windMix) +
           windDir * (jitter * 0.5 * windMix);
}

// Per-cell organic rotation quaternion: a smoothly drifting 3D Perlin-noise
// axis plus a deterministic per-cell phase and rate. `spin` is the angular
// rate in rad/s (rotationSpeed when non-zero; 0.5 rad/s at rotationSpeed 0).
vec4 atmosphericSdfOrganicQuat(ivec3 cell, float seed, float time, float spin) {
    vec3 q = vec3(cell) * 0.23 +
             vec3(seed * 0.137, seed * 0.293, seed * 0.419);
    float t = time * 0.15;
    vec3 axis = vec3(
        perlinNoise3D(q + vec3(0.0, 0.0, t)),
        perlinNoise3D(q + vec3(17.31, 5.73, t)),
        perlinNoise3D(q + vec3(-29.53, 43.19, t)));
    float axisLen = length(axis);
    vec3 n = (axisLen > 1.0e-4 && !isinf(axisLen))
        ? axis / axisLen
        : vec3(0.0, 1.0, 0.0);
    vec3 h = hash33(vec3(cell) +
                    vec3(seed * 0.137, seed * 0.293, seed * 0.419));
    float phase = (h.x * 0.5 + 0.5) * 6.28318530717958647692;
    float rate = 0.65 + 0.7 * (h.y * 0.5 + 0.5);
    float halfAngle = 0.5 * (phase + time * spin * rate);
    return vec4(n * sin(halfAngle), cos(halfAngle));
}

// Minimum over the 8 candidate cells around `p` (the floor cell and its +X/+Y/
// +Z neighbors). `ro` is the camera origin for the per-cell distance fade.
// Returns a large value when every cell is faded out so the marcher advances
// past the field instead of registering a false hit. Wind-driven positions
// and organic rotation are opt-in per-cell modifiers.
float atmosphericSdfField(vec3 p, vec3 ro, float spacing, float jitter,
                          int positionMode, float fbmFrequency, int fbmOctaves,
                          bool windDrivenPositions, bool organicRotation,
                          float organicSpin, bool infinite, float fadeStart,
                          float fadeEnd, float boundRadius, vec3 scale,
                          vec4 rot, uint type, vec4 params0, vec4 params1,
                          float seed, float time, vec4 maskSettings,
                          float maskMinScale) {
    ivec3 base = ivec3(floor(p / spacing));
    float best = 1.0e20;
    int maskMode = int(clamp(maskSettings.x + 0.5, 0.0, 2.0));
    float maskFrequency = clamp(maskSettings.y, 0.001, 4.0);
    int maskOctaves = int(clamp(maskSettings.z + 0.5, 1.0, 8.0));
    float maskThreshold = clamp(maskSettings.w, 0.0, 1.0);
    float maskScaleFloor = clamp(maskMinScale, 0.05, 1.0);

    for (int dx = 0; dx <= 1; ++dx) {
        for (int dy = 0; dy <= 1; ++dy) {
            for (int dz = 0; dz <= 1; ++dz) {
                ivec3 cell = base + ivec3(dx, dy, dz);
                float cellMaskScale = 1.0;
                if (maskMode != 0) {
                    float coverage = atmosphericSdfMaskCoverage(
                        cell, seed, maskFrequency, maskOctaves, maskMode);
                    if (coverage < maskThreshold) continue;
                    float edge = 1.0 - maskThreshold;
                    float t = (edge > 1.0e-4)
                        ? clamp((coverage - maskThreshold) / edge, 0.0, 1.0)
                        : 1.0;
                    float smoothT = t * t * (3.0 - 2.0 * t);
                    cellMaskScale = mix(maskScaleFloor, 1.0, smoothT);
                }
                // Scalar cell index used by the per-cell density priority
                // hash; the positioning modes own the center offsets.
                float fi = float(cell.x) + 57.0 * float(cell.y) +
                           113.0 * float(cell.z) + seed;
                vec3 offset = atmosphericSdfCellOffset(
                    cell, positionMode, jitter, seed, fbmFrequency, fbmOctaves);
                if (windDrivenPositions) {
                    offset = atmosphericSdfWindOffset(cell, offset, spacing,
                                                      jitter, time);
                }
                vec3 center = (vec3(cell) + offset) * spacing;

                if (!infinite) {
                    float dCam = length(center - ro);
                    float density = clamp(1.0 - (dCam - fadeStart) /
                                          (fadeEnd - fadeStart), 0.0, 1.0);
                    float priority = fract(fi * 0.41421356237 + 0.5);
                    if (priority > density) continue;
                }

                float dCenter = length(p - center);
                float lowerBound = dCenter - boundRadius;
                if (lowerBound >= best) continue;

                vec4 cellRot = rot;
                if (organicRotation) {
                    vec4 qOrganic = atmosphericSdfOrganicQuat(
                        cell, seed, time, organicSpin);
                    cellRot = atmosphericSdfQuatMul(qOrganic, rot);
                    float rotLen = length(cellRot);
                    if (rotLen > 1.0e-6 && !isinf(rotLen)) cellRot /= rotLen;
                    else cellRot = rot;
                }

                vec3 cellScale = scale * cellMaskScale;
                float d = brushPrimitiveAt(p, center, cellScale, cellRot,
                                           type, params0, params1, 0.0);
                best = min(best, d);
            }
        }
    }
    return best;
}

// Four-tap tetrahedral gradient of the shared field. Returns vec3(0) when the
// gradient is degenerate so the caller can fall back to -rd.
vec3 atmosphericSdfGradient(vec3 p, vec3 ro, float h,
                            float spacing, float jitter, int positionMode,
                            float fbmFrequency, int fbmOctaves,
                            bool windDrivenPositions, bool organicRotation,
                            float organicSpin, bool infinite, float fadeStart,
                            float fadeEnd, float boundRadius, vec3 scale,
                            vec4 rot, uint type, vec4 params0, vec4 params1,
                            float seed, float time, vec4 maskSettings,
                            float maskMinScale) {
    const vec3 k0 = vec3( 1.0, -1.0, -1.0);
    const vec3 k1 = vec3(-1.0, -1.0,  1.0);
    const vec3 k2 = vec3(-1.0,  1.0, -1.0);
    const vec3 k3 = vec3( 1.0,  1.0,  1.0);
    vec3 g = k0 * atmosphericSdfField(p + k0 * h, ro, spacing, jitter,
                                      positionMode, fbmFrequency, fbmOctaves,
                                      windDrivenPositions, organicRotation,
                                      organicSpin, infinite, fadeStart,
                                      fadeEnd, boundRadius, scale, rot, type,
                                      params0, params1, seed, time,
                                      maskSettings, maskMinScale)
           + k1 * atmosphericSdfField(p + k1 * h, ro, spacing, jitter,
                                      positionMode, fbmFrequency, fbmOctaves,
                                      windDrivenPositions, organicRotation,
                                      organicSpin, infinite, fadeStart,
                                      fadeEnd, boundRadius, scale, rot, type,
                                      params0, params1, seed, time,
                                      maskSettings, maskMinScale)
           + k2 * atmosphericSdfField(p + k2 * h, ro, spacing, jitter,
                                      positionMode, fbmFrequency, fbmOctaves,
                                      windDrivenPositions, organicRotation,
                                      organicSpin, infinite, fadeStart,
                                      fadeEnd, boundRadius, scale, rot, type,
                                      params0, params1, seed, time,
                                      maskSettings, maskMinScale)
           + k3 * atmosphericSdfField(p + k3 * h, ro, spacing, jitter,
                                      positionMode, fbmFrequency, fbmOctaves,
                                      windDrivenPositions, organicRotation,
                                      organicSpin, infinite, fadeStart,
                                      fadeEnd, boundRadius, scale, rot, type,
                                      params0, params1, seed, time,
                                      maskSettings, maskMinScale);
    float gLen = length(g);
    if (!(gLen > 1.0e-8) || isinf(gLen)) return vec3(0.0);
    return g / gLen;
}

// Entry point: raymarches the atmospheric SDF field along the view ray and
// returns rgb + alpha (alpha == 0 when disabled or no hit). `skyRadiance` is
// the sampled sky colour for the ambient term, `sunDir` points toward the sun,
// `dayFactor` is 0 at night / 1 in full day, and `time` drives the world-Y
// rotation spin (atmSdfScale.w rad/s).
vec4 raymarchAtmosphericSdf(vec3 ro, vec3 rd, float maxT, vec3 skyRadiance,
                            vec3 background, vec3 sunDir, float dayFactor,
                            float time) {
    if (sky.atmSdfMode.x < 0.5) return vec4(0.0);
    float opacity = sky.atmSdfMaterial.y;
    if (!(opacity > 0.0)) return vec4(0.0);
    if (!(maxT > 0.0) || isinf(maxT)) return vec4(0.0);
    if (!atmosphericSdfFiniteSettings()) return vec4(0.0);

    float rdLen = length(rd);
    if (!(rdLen > 1.0e-8) || isinf(rdLen)) return vec4(0.0);
    vec3 dir = rd / rdLen;

    float spacing = max(sky.atmSdfLayout.x, 0.01);
    float jitter = clamp(sky.atmSdfLayout.y, 0.0, 0.25);
    float maxDist = min(maxT, max(sky.atmSdfLayout.z, 0.0));
    if (!(maxDist > 0.0)) return vec4(0.0);
    float fadeStart = max(sky.atmSdfLayout.w, 0.0);
    float fadeEnd = max(sky.atmSdfMaterial.x, fadeStart + 0.01);
    int steps = clamp(int(sky.atmSdfMode.w), 16, 128);
    uint type = uint(clamp(sky.atmSdfMode.z, 0.0, 12.0));
    bool infinite = sky.atmSdfMode.y > 0.5;
    float boundRadius = max(sky.atmSdfColor.w, 0.01);
    vec3 scale = sky.atmSdfScale.xyz;
    vec4 params0 = sky.atmSdfPrimitive0;
    vec4 params1 = sky.atmSdfPrimitive1;
    float seed = sky.atmSdfExtras.x;
    int positionMode = int(clamp(sky.atmSdfExtras.y + 0.5, 0.0, 2.0));
    float fbmFrequency = clamp(sky.atmSdfExtras.z, 0.01, 8.0);
    int fbmOctaves = int(clamp(sky.atmSdfExtras.w + 0.5, 1.0, 8.0));
    bool windDrivenPositions = sky.atmSdfMotion.x > 0.5;
    bool organicRotation = sky.atmSdfMotion.y > 0.5;
    int surfaceMode = int(clamp(sky.atmSdfMotion.z + 0.5, 0.0, 1.0));
    int brushIndex = int(clamp(sky.atmSdfMotion.w, 0.0, 255.0));
    vec4 maskSettings = sky.atmSdfMask;
    float maskMinScale = clamp(sky.atmSdfMaskParams.x, 0.05, 1.0);
    vec3 color = max(sky.atmSdfColor.rgb, vec3(0.0));
    float emission = sky.atmSdfMaterial.z;
    float roughness = clamp(sky.atmSdfMaterial.w, 0.0, 1.0);

    // Authored xyzw quaternion, normalized defensively, optionally spun around
    // world Y by the shared clock (qSpin * base applies the spin in world space).
    // Organic rotation replaces that uniform spin with a per-cell quaternion.
    vec4 baseRot = sky.atmSdfRotation;
    float baseLen = length(baseRot);
    if (!(baseLen > 1.0e-6) || isinf(baseLen)) {
        baseRot = vec4(0.0, 0.0, 0.0, 1.0);
    } else {
        baseRot /= baseLen;
    }
    vec4 rot = baseRot;
    float rotationSpeed = sky.atmSdfScale.w;
    float tClock = (isnan(time) || isinf(time)) ? 0.0 : time;
    if (!organicRotation && rotationSpeed != 0.0) {
        float halfAngle = 0.5 * tClock * rotationSpeed;
        vec4 qSpin = vec4(0.0, sin(halfAngle), 0.0, cos(halfAngle));
        rot = atmosphericSdfQuatMul(qSpin, baseRot);
        float rotLen = length(rot);
        rot = (rotLen > 1.0e-6 && !isinf(rotLen)) ? rot / rotLen : baseRot;
    }
    float organicSpin = abs(rotationSpeed) > 1.0e-4 ? rotationSpeed : 0.5;

    float eps = max(0.02, spacing * 0.001);
    float t = 0.0;
    bool hit = false;
    float hitT = 0.0;
    // Compile-time bound 128; the live step count is clamped to 16..128 above.
    for (int i = 0; i < 128; ++i) {
        if (i >= steps) break;
        if (t > maxDist) break;
        vec3 p = ro + dir * t;
        float d = atmosphericSdfField(p, ro, spacing, jitter, positionMode,
                                      fbmFrequency, fbmOctaves,
                                      windDrivenPositions, organicRotation,
                                      organicSpin, infinite, fadeStart, fadeEnd,
                                      boundRadius, scale, rot, type, params0,
                                      params1, seed, tClock, maskSettings,
                                      maskMinScale);
        if (isnan(d)) break;
        if (d < eps) {
            hit = true;
            hitT = t;
            break;
        }
        t += max(d * 0.7, eps);
        if (t > maxDist) break;
    }
    if (!hit) return vec4(0.0);

    vec3 hitP = ro + dir * hitT;
    float eps2 = max(eps, spacing * 0.002);
    vec3 n = atmosphericSdfGradient(hitP, ro, eps2, spacing, jitter,
                                    positionMode, fbmFrequency, fbmOctaves,
                                    windDrivenPositions, organicRotation,
                                    organicSpin, infinite, fadeStart, fadeEnd,
                                    boundRadius, scale, rot, type, params0,
                                    params1, seed, tClock, maskSettings,
                                    maskMinScale);
    if (dot(n, n) < 1.0e-8) n = -dir;

    vec3 sun = sunDir;
    float sunLen = length(sun);
    if (!(sunLen > 1.0e-6) || isinf(sunLen)) {
        sun = vec3(0.0, 1.0, 0.0);
    } else {
        sun /= sunLen;
    }
    float day = clamp(dayFactor, 0.0, 1.0);
    if (isnan(day) || isinf(day)) day = 0.0;

    if (surfaceMode == 1) {
        return atmosphericSdfShadeWater(brushIndex, hitP, n, -dir, hitT,
                                        background, skyRadiance, sun, day,
                                        tClock, clamp(opacity, 0.0, 1.0),
                                        emission, color, scale);
    }

    vec3 lit = atmosphericSdfShadeSolid(brushIndex, hitP, n, -dir,
                                        skyRadiance, sun, day, roughness,
                                        emission, color, scale);
    return vec4(lit, clamp(opacity, 0.0, 1.0));
}

#endif  // ATMOSPHERIC_SDF_GLSL
