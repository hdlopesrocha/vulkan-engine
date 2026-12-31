#ifndef PROC3_MATH_GLSL
#define PROC3_MATH_GLSL

#include "Proc3Types.glsl"
#include "../ProceduralSdf.glsl"

// ── Shared helpers ────────────────────────────────────────────────────────

vec4 proc3NormalizedPct(const ProceduralTextureParamsGpu p) {
    vec4 pct = max(p.componentA, vec4(0.0));
    float sum = pct.x + pct.y + pct.z + pct.w;
    if (!(sum > 1.0e-4)) return vec4(0.65, 0.15, 0.12, 0.08);
    return pct / sum;
}

int proc3Technique(const ProceduralTextureParamsGpu p) {
    return clamp(int(p.componentB.z + 0.5), 0, 2);
}

bool proc3SurfaceShift(const ProceduralTextureParamsGpu p) {
    return proc3Technique(p) == PROC3_TECH_SURFACE_SHIFT;
}

// Dedicated Football Stadium material bases 199..252 map one-to-one to the
// canonical authored profile slots 113..166. Keeping this mapping in the
// always-included Proc3 math header lets geometry-only trace, generator bake
// and shading category dispatch select the same recipe while the scene-wide
// profile table stores header.x = material base (CPU/GPU index agreement).
const int PROC3_STADIUM_MATERIAL_BASE = 199;
const int PROC3_STADIUM_MATERIAL_LAST = 252;
const int PROC3_STADIUM_PROFILE_BASE = 113;
const int PROC3_STADIUM_PROFILE_LAST = 166;

bool proc3StadiumMaterialSlot(const ProceduralTextureParamsGpu p) {
    const int id = int(p.header.x);
    return id >= PROC3_STADIUM_MATERIAL_BASE &&
           id <= PROC3_STADIUM_MATERIAL_LAST;
}

int proc3StadiumProfileId(const ProceduralTextureParamsGpu p) {
    const int id = int(p.header.x);
    if (id < PROC3_STADIUM_MATERIAL_BASE ||
        id > PROC3_STADIUM_MATERIAL_LAST)
        return 0;
    return PROC3_STADIUM_PROFILE_BASE +
           (id - PROC3_STADIUM_MATERIAL_BASE);
}

// Cheap analytic periodic 3D wave field. Every coordinate frequency is an
// integer, so all three nested sine couplings repeat exactly at the tile
// boundary. This is the fast structural-field primitive used by the geometry
// evaluator during ray marching (no hash lookups); the richer 3D fBm below is
// reserved for the final shading detail/colour evaluation.
float proc3Wave(vec3 q, vec3 freq, float seed) {
    const float TAU = 6.28318530718;
    vec3 f = max(floor(freq + 0.5), vec3(1.0));
    vec3 p = q * f * TAU;
    // Reduce the constant seed phases and every sine argument modulo 2*pi
    // before the transcendental calls. The real function is unchanged (sin is
    // 2*pi periodic), but keeping arguments small avoids float32 phase
    // quantization on large seeds/world coordinates, which otherwise looks
    // like high-frequency noise and breaks derivative bounds in practice.
    float sA = mod(seed, TAU);
    float sB = mod(seed * 1.73 + 1.1, TAU);
    float sC = mod(seed * 2.27 + 2.4, TAU);
    float a = sin(mod(p.x + p.y + p.z + sA, TAU));
    float b = sin(mod(p.x - p.y + p.z * 2.0 + sB, TAU));
    float c = sin(mod(p.x * 2.0 + p.y - p.z + sC, TAU));
    return (a + b + c) * (0.8 / 3.0);
}

float proc3Wave1(vec3 q, float freq, float seed) {
    float f = max(1.0, floor(freq + 0.5));
    return proc3Wave(q, vec3(f), seed);
}

// Detailed periodic 3D fBm, used by shading colour/roughness/channel breakup.
// Geometry-only variants (octree trace/march telemetry) compile it out: the
// march field never evaluates shading noise/fBm.
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
float proc3Fbm(vec3 q, float freq, int octaves, float seed) {
    float f = max(1.0, floor(freq + 0.5));
    return procTileFbm3(q * f, vec3(f), octaves, 0.55, 2.0, seed);
}

// Distance-filtered fBm twin used by the shading LOD path. `qPixel` is the
// world-space pixel footprint converted to q units; qPixel <= 0 keeps every
// octave at full amplitude.
float proc3FbmLod(vec3 q, float freq, int octaves, float seed,
                  float qPixel) {
    float f = max(1.0, floor(freq + 0.5));
    float budget = procNoiseOctaveBudget(f, qPixel);
    return procTileFbm3Lod(q * f, vec3(f), octaves, 0.55, 2.0, seed, budget);
}
#endif

// Normalized 0..1 debug/quality payload of the per-sample detail LOD: 1 when
// the full octave payload is resolved, fading toward 0 as the pixel footprint
// grows past the base fBm wavelength. Works in both geometry-only and full
// variants (no noise evaluation required).
float proc3DetailLod01(const ProceduralTextureParamsGpu p, float worldScale,
                       float pixelWorld) {
    const int qOct = clamp(int(p.qualityParams.z + 0.5), 1, 5);
    const float qDetail = clamp(p.qualityParams.x, 0.25, 2.0);
    const float baseFreq = max(2.0, floor(p.shapeB.x * qDetail + 0.5));
    const float qPixel = max(pixelWorld, 0.0) * max(worldScale, 1.0e-6);
    const float budget = procNoiseOctaveBudget(baseFreq, qPixel);
    return clamp(budget / float(qOct), 0.0, 1.0);
}

// Periodic 3D domain warp (cheap analytic waves so geometry marching stays
// fast; still fully 3D and tile-periodic).
vec3 proc3Warp(vec3 q, float amount, float seed) {
    if (amount <= 1.0e-4) return q;
    const float TAU = 6.28318530718;
    const float w = TAU * 2.0;
    float s0 = mod(seed * 1.31, TAU);
    float s1 = mod(seed * 1.73 + 1.7, TAU);
    float s2 = mod(seed * 2.27 + 3.1, TAU);
    vec3 n = vec3(sin(mod((q.y + q.z) * w + s0, TAU)),
                  sin(mod((q.z + q.x) * w + s1, TAU)),
                  sin(mod((q.x + q.y) * w + s2, TAU)));
    return q + n * (amount * 0.5);
}

#include "Proc3Displacement.glsl"
#if !defined(OCTREE_PROCEDURAL_GEOMETRY_ONLY) && !defined(OCTREE_NO_PROCEDURAL_SDF)
#if defined(OCTREE_STADIUM_COMPACT_SHADE)
#include "Proc3StadiumCompact.glsl"
#else
#include "Proc3Stadium.glsl"
#endif
#endif
#include "Proc3Appearance.glsl"

#endif // PROC3_MATH_GLSL
