#ifndef OCTREE_RAYMARCH_WATER_REFLECTION_GLSL
#define OCTREE_RAYMARCH_WATER_REFLECTION_GLSL

// ── Octree SDF raymarch: water reflection lobe ─────────────────────────────
//
// Owns the reflection half of the raymarched water response: the camera-to-hit
// distance cap, the always-active reflection step-budget LOD, the mirror ray
// construction, the reflection gate and the procedural-sky/cloud background
// used by the miss path and compact water response. The layered SOLID-root
// march itself stays in RaymarchShadeBody.glsl::shadeRaymarchWaterSDF so the
// water pipeline keeps one shared rmMarchSolidRoots/rmShadeSolidHit call site
// (separate lobe call sites duplicate the secondary march + shading graph in
// SPIR-V and dominated RADV cold compile memory).

// Reflection distance cap (T2, opt-in through RM_WATER_DISTANCE_CAPS_FLAG).
// Past this camera-to-water-hit distance the mirror lobe takes its
// procedural-sky fallback instead of marching empty sky (see RaymarchShadeBody
// for the T2 measurement context).
const float RM_WATER_REFLECTION_MAX_DIST = 900.0;  // metres, camera to water hit

// ── Reflection march step LOD (T2, default path) ───────────────────────────
// The distance cap above is all-or-nothing; this LOD is the quality-preserving
// alternative and is always active: it never removes the reflection lobe, it
// only bounds how many iterations the mirror march may spend once the water
// pixel is far from the camera.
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

// Reflection gate: global + per-layer enable, R4 skip weight and the optional
// T2 camera-distance cap. The caller still checks contribution rejection.
bool rmWaterReflectionEnabled(WaterParamsNamed wp) {
    return wp.enableReflection && ubo.reflectionsEnabled != 0u;
}

bool rmWaterReflectionTraceAllowed(WaterParamsNamed wp, float reflMix,
                                   bool waterDistanceCaps, float nearestT) {
    return rmWaterReflectionEnabled(wp) &&
           reflMix >= max(wp.reflectionSkipWeight, 0.0) &&
           (!waterDistanceCaps || nearestT <= RM_WATER_REFLECTION_MAX_DIST);
}

// Mirror ray from the wave-displaced interface origin. Water is a height
// field: a microfacet never mirrors below the horizon, and a downward
// secondary ray would re-hit the lake bed.
void rmWaterReflectionRay(vec3 rd, vec3 Nw, vec3 shadePos,
                          out vec3 reflOrigin, out vec3 reflDir) {
    reflOrigin = shadePos + Nw * 0.05;
    reflDir = normalize(reflect(rd, Nw));
    reflDir = (length(reflDir.xz) > 1e-6 || reflDir.y > 1e-6)
        ? normalize(vec3(reflDir.x, max(reflDir.y, 0.0), reflDir.z))
        : Nw;
}

// Background radiance behind the reflection lobe (procedural sky + optional
// clouds). Used for the miss path, transparent-layer tail and compact
// primary-continuation water response.
vec3 rmWaterReflectionBackground(vec3 dir, vec3 toSun) {
    vec3 bg = proceduralSkyGradient(dir, sky.horizonColor,
                                    sky.zenithColor, sky.exponent);
    if (sky.cloudsEnabled != 0u) {
        float day = smoothstep(-0.2, 0.2, -ubo.lightElevation);
        bg += cloudApproxForReflection(dir, toSun, day);
    }
    bg += lightningSkyRadiance(dir);
    return bg;
}

#endif // OCTREE_RAYMARCH_WATER_REFLECTION_GLSL
