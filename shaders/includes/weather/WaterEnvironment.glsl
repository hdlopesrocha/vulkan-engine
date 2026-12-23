#ifndef WATER_ENVIRONMENT_GLSL
#define WATER_ENVIRONMENT_GLSL

// ── Shared water environment sampling ──────────────────────────────────────
// Pulls the shared wind field (set 0 binding 27), live rain intensity and the
// shared clock (sky.windTime) into one deterministic environment sample:
// wave direction/amplitude/wind response, storm/whitecap strength, rain
// ripples/splashes and flow-environment currents (river/rapids/waterfall).
// No independent clock and no extra texture/descriptor is used.
//
// Requires SceneBindings.glsl (sky) and Prelude before inclusion; WindField
// provides the shared windSVF() sample.
#include "../../types/WaterParamsNamed.glsl"
#include "WaterShoreline.glsl"
#include "WaterOptics.glsl"
#include "Gerstner.glsl"
#include "WindField.glsl"

struct WaterEnvironment {
    float windSpeed;       // m/s local shared wind magnitude
    float windNorm;        // saturating wind response 0..1
    vec2 windDir;          // unit world XZ wind direction
    float rain;            // shared precipitation intensity 0..4
    float storm;           // 0..1 storm factor from wind + rain
    float waveAmpScale;    // composed wind/storm amplitude scale
    float roughness;       // additional surface roughness from wind/rain
    float whitecapBoost;   // whitecap probability multiplier
    vec2 waveDir;          // final base propagation direction
    vec2 flowDir;          // unit current direction (world XZ)
    float flowSpeed;       // current speed m/s
    float flowMix;         // 0..1 current influence blend
};

vec2 waterNormalizeXZ(vec2 v, vec2 fallback) {
    float l2 = dot(v, v);
    return l2 > 1.0e-8 ? v * inversesqrt(l2) : fallback;
}

// Sample the shared wind + rain + profile flow context at p.
WaterEnvironment waterEnvironmentSample(WaterParamsNamed wp, vec3 p,
                                         float time) {
    WaterEnvironment env;
    vec3 wind = windSVF(p, time);
    float windMag = length(wind);
    env.windSpeed = windMag;
    env.windDir = waterNormalizeXZ(wind.xz, waterAuthoredShoreDir(wp));
    float refSpeed = max(wp.windWaveReference, 0.5);
    env.windNorm = 1.0 - exp(-max(windMag, 0.0) / refSpeed);
    env.rain = clamp(sky.precipitationFx.x, 0.0, 4.0);
    env.storm = clamp(smoothstep(12.0, 30.0, env.windSpeed) * 0.65 +
                      smoothstep(1.8, 3.8, env.rain) * 0.45, 0.0, 1.0);

    float waveWind = clamp(wp.windWaveResponse, 0.0, 1.0);
    env.waveAmpScale = mix(1.0, env.windNorm, waveWind);
    env.waveAmpScale *= 1.0 + 0.22 * env.storm;

    // Base wave direction: local wind steered by the profile influence.
    vec2 authored = waterAuthoredShoreDir(wp);
    vec2 streamDir = waterNormalizeXZ(wp.flowDirection, authored);
    float flowActive = (wp.flowMode != 0 && wp.flowSpeed > 0.05) ? 1.0 : 0.0;
    float dirInfluence = clamp(wp.waveWindDirectionInfluence, 0.0, 1.0);
    vec2 windSteer = mix(authored, env.windDir, dirInfluence * env.windNorm);
    // Current dominates river/rapids chop; estuary keeps a smooth mix.
    env.flowSpeed = max(wp.flowSpeed, 0.0);
    env.flowMix = flowActive * clamp(0.35 + env.flowSpeed * 0.22, 0.0, 0.95);
    if (wp.flowMode == 2) env.flowMix = flowActive * clamp(0.65 + env.flowSpeed * 0.15, 0.0, 0.99);
    if (wp.flowMode == 3) env.flowMix = flowActive;
    vec2 waveBase = mix(windSteer, streamDir, env.flowMix * 0.65);

    // Terrain/watercourse-derived current: when requested, blend the authored
    // current with a deterministic low-frequency terrain-slope proxy (Perlin
    // gradient of the same clock/world domain; no extra SDF march).
    env.flowDir = streamDir;
    if (wp.deriveFlowFromTerrain && flowActive > 0.5) {
        vec2 q = p.xz * 0.011;
        float e = 0.35;
        float n0 = perlin2(q);
        float nx = perlin2(q + vec2(e, 0.0));
        float nz = perlin2(q + vec2(0.0, e));
        vec2 slope = vec2(nx - n0, nz - n0) / e;
        vec2 terrainDir = waterNormalizeXZ(slope, streamDir);
        env.flowDir = waterNormalizeXZ(mix(streamDir, terrainDir, 0.38), streamDir);
        waveBase = mix(waveBase, env.flowDir, env.flowMix * 0.35);
    }
    // Shore refraction bends the direction in shallow water (depth unknown
    // here; the wave field refines using the measured depth when available).
    env.waveDir = waterNormalizeXZ(waveBase, authored);

    // Wind/rain roughness response (consumed by optics/reflection).
    env.roughness = (wp.surfaceRoughness * max(wp.windRoughnessResponse, 0.0) *
                     (0.4 + 0.6 * env.windNorm) + env.windNorm * 0.04 +
                     env.rain * 0.012 * max(wp.rainResponse, 0.0) +
                     env.storm * 0.05);
    env.roughness = clamp(env.roughness, 0.0, 0.6);
    env.whitecapBoost = clamp(max(wp.windWhitecapResponse, 0.0) *
                              (0.25 + 0.75 * env.windNorm) *
                              (1.0 + 0.6 * env.storm), 0.0, 3.0);
    return env;
}

// Deterministic rain ripple normal gradient: expanding circular impact rings
// in world-space cells plus fine rain chop. Uses the shared clock.
vec2 waterRainRippleGradient(WaterParamsNamed wp, vec3 p, float time) {
    float response = max(wp.rainResponse, 0.0);
    if (response <= 0.0) return vec2(0.0);
    float rain = clamp(sky.precipitationFx.x, 0.0, 4.0);
    if (rain <= 0.001) return vec2(0.0);
    float scale = 1.15 * max(wp.surfaceRippleScale, 0.1);
    vec2 q = p.xz * scale;
    vec2 cell = floor(q);
    vec2 local = fract(q) - 0.5;
    float h = fract(sin(dot(cell, vec2(127.1, 311.7))) * 43758.5453);
    float h2 = fract(sin(dot(cell + 7.3, vec2(269.5, 183.3))) * 28001.8384);
    vec2 center = (vec2(h, h2) - 0.5) * 0.55;
    vec2 d = local - center;
    float r = length(d) + 1.0e-4;
    float ringPhase = r * 26.0 - time * (7.0 + 3.0 * h2) - h * 6.28;
    float ring = sin(ringPhase) * exp(-r * 4.2);
    vec2 grad = (d / r) * ring * (0.35 + 0.65 * smoothstep(0.0, 1.0, h2));
    // Secondary smaller impact layer + fine chop.
    vec2 q2 = p.xz * scale * 2.3 + vec2(11.3, 5.9);
    vec2 local2 = fract(q2) - 0.5;
    vec2 d2 = local2 - vec2(0.5 * sin(time * 1.3 + h * 6.0),
                            0.5 * cos(time * 1.1 + h2 * 5.0));
    float r2 = length(d2) + 1.0e-4;
    grad += (d2 / r2) * sin(r2 * 32.0 - time * (11.0 + 2.0 * h)) *
            exp(-r2 * 5.0) * 0.45;
    vec2 chop = vec2(sin(p.z * 13.0 + time * 8.0 + h * 4.0),
                     cos(p.x * 11.0 - time * 9.0 + h2 * 3.0));
    grad += chop * 0.12;
    float amp = clamp(rain, 0.0, 4.0) * 0.14 * response *
                (0.75 + 0.25 * wp.surfaceRippleIntensity);
    return grad * amp;
}

// Flow-environment surface chop gradient (rivers/rapids/estuaries/lagoons).
// Advects longitudinal chop along the current; turbulence is localized by
// noise/obstacle interaction rather than globally uniform. Returns a world XZ
// height gradient to add to the wave gradient.
vec2 waterFlowChopGradient(WaterParamsNamed wp, vec3 p, vec3 N,
                           float time, WaterEnvironment env) {
    if (wp.flowMode == 0 || wp.flowSpeed <= 0.01) return vec2(0.0);
    if (wp.flowMode == 3 && abs(N.y) < 0.75) {
        // Steep waterfall sheet: vertical streaks along the downhill tangent.
        vec3 gravity = vec3(0.0, -1.0, 0.0);
        vec3 down = gravity - N * dot(gravity, N);
        float dl = length(down);
        down = dl > 1.0e-4 ? down / dl : vec3(0.0, 0.0, 1.0);
        vec3 up = abs(N.y) < 0.999 ? normalize(cross(N, vec3(0.0, 1.0, 0.0)) + vec3(1.0e-4, 0.0, 0.0))
                                   : vec3(1.0, 0.0, 0.0);
        vec3 across = normalize(cross(N, up));
        float v = dot(p, down);
        float u = dot(p, across);
        float dropSpeed = max(wp.flowVerticalDrop, wp.flowSpeed);
        float streakPhase = v * 1.1 - time * (dropSpeed * 1.8) + u * 0.35;
        float streaks = sin(streakPhase + sin(u * 2.7 + time * 0.8) * 1.5);
        float breakup = perlin2(vec2(u * 2.1 + time * 0.4, v * 0.7 - time * dropSpeed * 0.9));
        vec2 tangentGrad = vec2(across.x, across.z) * streaks * 0.35 +
                           vec2(down.x, down.z) * breakup * 0.25;
        return tangentGrad * (0.4 + wp.flowTurbulence * 0.35) *
               (0.5 + 0.5 * clamp(wp.flowVerticalDrop * 0.15, 0.0, 1.5));
    }
    float speed = max(env.flowSpeed, 0.01);
    vec2 dir = env.flowDir;
    vec2 perp = vec2(-dir.y, dir.x);
    float along = dot(p.xz, dir);
    float across = dot(p.xz, perp);
    // Long current ripples advected at the current speed.
    float k = 2.0 * 3.14159265 / max(wp.waveBandWavelength[1] > 0.0 ? wp.waveBandWavelength[1] : 4.0, 0.5);
    float ph = along * k - time * k * speed * 0.8 +
               sin(across * 0.35 + time * 0.4) * 0.8;
    float drift = cos(ph);
    // Localized turbulence: low-frequency noise advected downstream, sharpened
    // into patches/boulders rather than covering the whole river.
    vec2 q = vec2(along - time * speed * 0.6, across) * 0.16;
    float n = perlin2(q) + 0.5 * perlin2(q * 2.3 + vec2(7.1, 3.3));
    float gn = perlin2(q + vec2(0.25, 0.0)) + 0.5 * perlin2(q * 2.3 + vec2(7.1 + 0.575, 3.3));
    float gn2 = perlin2(q + vec2(0.0, 0.25)) + 0.5 * perlin2(q * 2.3 + vec2(7.1, 3.3 + 0.575));
    vec2 turbGrad = vec2(gn - n, gn2 - n);
    float turbAmt = clamp(wp.flowTurbulence, 0.0, 3.0);
    float obstacle = clamp(wp.flowObstacleInteraction, 0.0, 3.0);
    float patches = smoothstep(0.05, 0.55, n + 0.35);
    vec2 grad = dir * drift * (0.22 * (0.35 + 0.65 * turbAmt) + 0.12) +
                turbGrad * (0.75 * turbAmt * patches) +
                turbGrad * (0.9 * obstacle * smoothstep(0.25, 0.7, n));
    // Estuary/lagoon smooth energy blend: stronger current reduces wave
    // amplitude but adds longitudinal chop smoothly (no hard switch).
    grad *= clamp(0.35 + env.flowMix * 0.9, 0.0, 1.5);
    return grad;
}

// Whitewater/streak intensity for steep waterfall sheets and rapids impact.
float waterFlowSheetFoam(WaterParamsNamed wp, vec3 p, vec3 N, float time,
                         WaterEnvironment env) {
    if (wp.flowMode == 0) return 0.0;
    if (wp.flowMode == 3 && abs(N.y) < 0.75) {
        vec3 gravity = vec3(0.0, -1.0, 0.0);
        vec3 down = gravity - N * dot(gravity, N);
        float dl = length(down);
        down = dl > 1.0e-4 ? down / dl : vec3(0.0, 0.0, 1.0);
        vec3 acrossAxis = normalize(cross(N, down) + vec3(1.0e-4, 0.0, 0.0));
        float v = dot(p, down);
        float u = dot(p, acrossAxis);
        float dropSpeed = max(wp.flowVerticalDrop, wp.flowSpeed);
        float streak = sin(v * 1.8 - time * dropSpeed * 1.6 + sin(u * 3.1 + time * 1.1) * 1.4);
        float n = perlin2(vec2(u * 1.9 + time * 0.3, v * 0.6 - time * dropSpeed));
        float breakup = smoothstep(-0.15, 0.55, n + 0.25 * streak);
        float turb = clamp(wp.flowTurbulence, 0.0, 2.0);
        float splash = clamp(wp.foamSplashStrength, 0.0, 1.0);
        return clamp((0.35 + 0.45 * breakup) *
                     (0.45 + 0.4 * turb + 0.5 * splash), 0.0, 1.0);
    }
    if (wp.flowMode == 2) {
        float n = perlin2(p.xz * 0.45 + env.flowDir * (-time * env.flowSpeed * 0.35));
        float patches = smoothstep(0.18, 0.72, n);
        return clamp(patches * (0.35 + 0.5 * wp.flowTurbulence) *
                     (0.4 + 0.6 * clamp(wp.flowObstacleInteraction, 0.0, 1.5)),
                     0.0, 1.0);
    }
    return 0.0;
}

#endif // WATER_ENVIRONMENT_GLSL
