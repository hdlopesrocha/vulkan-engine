#ifndef OCTREE_RAYMARCH_WATER_REFLECTION_GLSL
#define OCTREE_RAYMARCH_WATER_REFLECTION_GLSL

// ── Octree SDF raymarch: water reflection lobe ─────────────────────────────
// Owns the reflection half of the raymarched water response: camera-distance
// caps, reflection step-budget LOD (now profile-quality aware), mirror-ray
// construction from the wave-displaced interface with deterministic roughness,
// reflection gate and procedural-sky/cloud/lightning background. The layered
// SOLID-root march stays in RaymarchShadeBody.glsl so both lobes share one
// rmMarchSolidRoots/rmShadeSolidHit call site.
#include "../weather/WaterOptics.glsl"
#ifdef OCTREE_WATER_ONLY_SHADE
#include "../weather/AtmosphereCheap.glsl"
#else
#include "../weather/AtmosphereLut.glsl"
#endif

// Reflection distance cap (T2, opt-in through RM_WATER_DISTANCE_CAPS_FLAG).
const float RM_WATER_REFLECTION_MAX_DIST = 900.0;

// Reflection step-budget distance LOD (always active; quality scales the
// overall result). Budget is a ceiling on iterations, never a step-size change.
const float RM_WATER_REFLECTION_LOD_FULL_DIST = 400.0;
const float RM_WATER_REFLECTION_LOD_FAR_DIST = 2000.0;
const int RM_WATER_REFLECTION_LOD_MIN_STEPS = 256;

int rmWaterReflectionBudget(float cameraToHit) {
    if (!(cameraToHit > RM_WATER_REFLECTION_LOD_FULL_DIST))
        return RM_SECONDARY_STEPS;
    if (cameraToHit >= RM_WATER_REFLECTION_LOD_FAR_DIST)
        return RM_WATER_REFLECTION_LOD_MIN_STEPS;
    const float k = (cameraToHit - RM_WATER_REFLECTION_LOD_FULL_DIST) /
                    (RM_WATER_REFLECTION_LOD_FAR_DIST -
                     RM_WATER_REFLECTION_LOD_FULL_DIST);
    return clamp(int(ceil(mix(float(RM_SECONDARY_STEPS),
                              float(RM_WATER_REFLECTION_LOD_MIN_STEPS),
                              clamp(k, 0.0, 1.0)))),
                 RM_WATER_REFLECTION_LOD_MIN_STEPS, RM_SECONDARY_STEPS);
}

// Profile-quality-aware reflection budget. Quality 0 = half budget, 1 = 3/4,
// 2 = full (same distance ramp as the legacy function).
int rmWaterReflectionBudget(WaterParamsNamed wp, float cameraToHit) {
    int base = rmWaterReflectionBudget(cameraToHit);
    int q = clamp(wp.reflectionQuality, 0, 2);
    if (q <= 0) return max(base / 2, 64);
    if (q == 1) return max((base * 3) / 4, 96);
    return base;
}

bool rmWaterReflectionEnabled(WaterParamsNamed wp) {
    return wp.enableReflection && ubo.reflectionsEnabled != 0u;
}

bool rmWaterReflectionTraceAllowed(WaterParamsNamed wp, float reflMix,
                                   bool waterDistanceCaps, float nearestT) {
    if (!rmWaterReflectionEnabled(wp)) return false;
    if (reflMix < max(wp.reflectionSkipWeight, 0.0)) return false;
    // Low reflection quality also bounds the reflection lobe distance even
    // without the opt-in T2 caps (the miss path keeps the sky fallback).
    if (wp.reflectionQuality <= 0 && nearestT > 450.0) return false;
    if (wp.reflectionQuality == 1 && nearestT > 1200.0) return false;
    if (waterDistanceCaps) {
        // Low reflection quality tightens the distance cap conservatively.
        float cap = RM_WATER_REFLECTION_MAX_DIST *
                    (wp.reflectionQuality <= 0 ? 0.6 : 1.0);
        if (nearestT > cap) return false;
    }
    return true;
}

// Legacy mirror ray (ideal mirror from the supplied displaced shade point).
void rmWaterReflectionRay(vec3 rd, vec3 Nw, vec3 shadePos,
                          out vec3 reflOrigin, out vec3 reflDir) {
    reflOrigin = shadePos + Nw * 0.05;
    reflDir = normalize(reflect(rd, Nw));
    reflDir = (length(reflDir.xz) > 1e-6 || reflDir.y > 1e-6)
        ? normalize(vec3(reflDir.x, max(reflDir.y, 0.0), reflDir.z))
        : Nw;
}

// Roughness-stabilised mirror ray: deterministic micro-normal jitter from the
// profile reflection roughness + distance LOD keeps far reflections stable.
void rmWaterReflectionRay(WaterParamsNamed wp, vec3 rd, vec3 Nw,
                          vec3 shadePos, float time, float distance,
                          out vec3 reflOrigin, out vec3 reflDir) {
    float rough = waterReflectionRoughness(wp, distance, 0.0);
    vec3 nr = waterRoughNormal(Nw, shadePos, time, rough);
    if (dot(nr, rd) > 0.0) nr = Nw;
    reflOrigin = shadePos + Nw * 0.05;
    reflDir = normalize(reflect(rd, nr));
    reflDir = (length(reflDir.xz) > 1e-6 || reflDir.y > 1e-6)
        ? normalize(vec3(reflDir.x, max(reflDir.y, 0.0), reflDir.z))
        : Nw;
}

// Background radiance behind the reflection lobe (procedural sky + optional
// clouds + lightning). Used for the miss path and compact water response.
vec3 rmWaterReflectionBackground(vec3 dir, vec3 toSun) {
    // Phase 9: reflection miss/fallback uses the same physical sky LUT (or the
    // legacy gradient when disabled) as the sky shader and solid reflections.
    vec3 bg = atmosphereSkyEnvironment(dir, toSun, ubo.viewPosition.y);
    if (sky.cloudsEnabled != 0u) {
        float day = smoothstep(-0.2, 0.2, -ubo.lightElevation);
        bg += cloudApproxForReflection(dir, toSun, day);
    }
    bg += lightningSkyRadiance(dir);
    return bg;
}

#endif // OCTREE_RAYMARCH_WATER_REFLECTION_GLSL
