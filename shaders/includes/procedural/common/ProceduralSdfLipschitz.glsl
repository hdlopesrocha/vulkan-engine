#ifndef PROCEDURAL_SDF_PROCEDURALSDFLIPSCHITZ_GLSL
#define PROCEDURAL_SDF_PROCEDURALSDFLIPSCHITZ_GLSL

// Conservative Lipschitz-bound arithmetic shared with CPU SDF bounds.
#include "ProceduralSdfPrimitives.glsl"
// ── Conservative Lipschitz-bound arithmetic ───────────────────────────────
// Every helper below returns a proven upper bound on ||grad F|| for the
// stated input units (no heuristic constants). Composed fields combine these
// bounds with the standard rules:
//   * min/max/subtraction and clamped linear mixes: max(L_a, L_b)
//   * sums: L_a + L_b   * scalar scale: |s| L_a
//   * smooth min/max: max(L_a, L_b) (the blend weights are convex: the
//     derivative w.r.t. a is h, w.r.t. b is 1-h, for the standard polynomial
//     smooth union/intersection/subtraction kernels)
//   * chain rule: L_{g(f)} = sup|g'| L_f; composition with a map J multiplies
//     by the operator norm ||J||_2.

// Weakest slope of smoothstep(e0,e1,x) (its derivative max is 1.5/|e1-e0|).
float procLipSmoothstep(float edge0, float edge1) {
    return 1.5 / max(abs(edge1 - edge0), 1.0e-6);
}

// Partial derivative bounds of proc3Wave(q, freq, seed) w.r.t. q.
// Partial coefficients (after the cos chain rule) are (4,3,4)*f_i because the
// three cross-coupled terms have |x| factors 1,1,2; |y| 1,1,1; |z| 1,2,1.
vec3 procLipWavePartial(vec3 freq) {
    const vec3 f = max(floor(freq + 0.5), vec3(1.0));
    const float c = (0.8 / 3.0) * 6.28318530718;
    return c * f * vec3(4.0, 3.0, 4.0);
}

// Gradient-norm bound of proc3Wave/proc3WaveStatic w.r.t. its q argument,
// optionally with per-axis coordinate scale (e.g. local q*cnt -> q).
float procLipWaveScaled(vec3 freq, vec3 scale) {
    const vec3 p = procLipWavePartial(freq) * abs(scale);
    return length(p);
}

float procLipWave3(vec3 freq) { return procLipWaveScaled(freq, vec3(1.0)); }
float procLipWave1(float f) {
    return procLipWaveScaled(vec3(max(floor(f + 0.5), 1.0)), vec3(1.0));
}

// proc3Warp(q, amp): w(q) = q + 0.5*amp*n(q), n_i = sin(4*pi*(q_j+q_k)+..).
// Dn has zero diagonal and off-diagonal entries bounded by 2*pi*amp
// (0.5*amp*4*pi). Each row has two such entries, so ||Dn||_1 <= 4*pi*amp, and
// ||J||_2 <= sqrt(||J||_1 ||J||_inf) <= 1 + 4*pi*amp.
float procLipWarpJacobian(float amount) {
    const float a = max(amount, 0.0);
    return a <= 1.0e-4 ? 1.0 : 1.0 + 4.0 * 3.14159265359 * a;
}
// Legacy named helper kept for callers that pass an explicit angular frequency.
// The caller must supply the coordinate frequency multiplier; proc3Warp is
// evaluated directly with 2 cycles (4*pi) and uses procLipWarpJacobian.
float procLipschitzByWarp(float baseLipschitz, float warpAmp, float warpFreq) {
    // Generic domain map p' = p + amp*sin(2*pi*freq*p + phase): each component
    // has Jacobian row norm <= sqrt(3)*amp*2*pi*freq; the coupled proc3Warp has
    // rows with two entries (norm 2*pi*amp*2? accounted by 4*pi below).
    const float rowNorm = 2.0 * 3.14159265359 * max(warpAmp, 0.0) *
                          max(warpFreq, 0.0);
    return max(baseLipschitz, 0.0) * (1.0 + rowNorm);
}

// Gradient bound of proc3WaveStatic(q, freq, seed) w.r.t. q (same formula as
// proc3Wave; freq rounded/clamped inside).
float procLipWaveStatic(vec3 freq) { return procLipWave3(freq); }

// Periodic gradient noise bounds (w.r.t. the noise argument p in lattice
// units). procTilePerlin3: normalized output is 1.1547005 * trilinear value;
// corner dot products are bounded by 2 (length-sqrt(2) gradients, two unit
// coordinate differences), face differences by 4, and each axis derivative by
// u'*4 + 1 <= 1.875*4 + 1 = 8.5; gradient norm <= sqrt(3)*8.5, times 1.1547
// = 16.999. Clamp is non-expansive. procTilePerlin3 doesn't depend on period
// for the derivative (period only wraps the corner hash).
const float PROC_LIP_PERLIN_TILE = 17.0;
// noise/Perlin.glsl perlinNoise3D: gradients have components in [-1,1]
// (|g| <= sqrt(3)), corner values |dot(g,f-o)| <= 3, face differences <= 6,
// per-axis derivative <= 1.875*6 + 1 = 12.25, norm <= sqrt(3)*12.25 = 21.218.
const float PROC_LIP_PERLIN_3D = 21.25;

// fBm gradient bound w.r.t. its p argument: octave i scales coordinates by
// lac^i and amplitude by persistence^i, so the frequency-weighted sum is
// native to the tile FBM. Note procTileFbm3 passes `period` only as the wrap
// hash; coordinate scaling is entirely from the accumulated lacunarity.
float procLipTileFbm3(int octaves, float persistence, float lacunarity) {
    const int oct = clamp(octaves, 1, 6);
    const float lac = max(lacunarity, 1.01);
    float amp = 1.0;
    float norm = 0.0;
    float weighted = 0.0;
    float scale = 1.0;
    for (int i = 0; i < 6; ++i) {
        if (i >= oct) break;
        norm += amp;
        weighted += amp * scale;
        amp *= clamp(persistence, 0.0, 1.0);
        scale *= lac;
    }
    return PROC_LIP_PERLIN_TILE * weighted / max(norm, 1.0e-5);
}

// proc3Fbm(q, freq, octaves, seed) = procTileFbm3(q*freq, ...), persistence
// 0.55 inside proc3Fbm (see ProceduralMaterial3D.glsl).
float procLipFbm3(float freq, int octaves) {
    const float f = max(floor(freq + 0.5), 1.0);
    return f * procLipTileFbm3(octaves, 0.55, 2.0);
}

// Tile ridged/turbulence fBm (persistence 0.5, lacunarity 2, 5 octaves):
// ridge = (1-|n|)^2 has |d/dn| = 2|1-|n|| <= 2; turbulence |d|n|| = 1. The
// final clamp is non-expansive. Weighted coordinate scale is sum amp*2^i.
float procLipTileRidged3(int octaves, float persistence) {
    const int oct = clamp(octaves, 1, 5);
    float amp = 1.0;
    float norm = 0.0;
    float weighted = 0.0;
    float scale = 1.0;
    for (int i = 0; i < 5; ++i) {
        if (i >= oct) break;
        norm += amp;
        weighted += amp * scale;
        amp *= clamp(persistence, 0.0, 1.0);
        scale *= 2.0;
    }
    return 2.0 * PROC_LIP_PERLIN_TILE * weighted / max(norm, 1.0e-5);
}
float procLipTileTurbulence3(int octaves, float persistence) {
    const int oct = clamp(octaves, 1, 5);
    float amp = 1.0;
    float norm = 0.0;
    float weighted = 0.0;
    float scale = 1.0;
    for (int i = 0; i < 5; ++i) {
        if (i >= oct) break;
        norm += amp;
        weighted += amp * scale;
        amp *= clamp(persistence, 0.0, 1.0);
        scale *= 2.0;
    }
    return PROC_LIP_PERLIN_TILE * weighted / max(norm, 1.0e-5);
}

// Voronoi f1 (procTileWorley3 = clamp(f1,0,1)): |grad f1| = 1 (nearest-site
// distance), edge = f2 - f1 has |grad edge| <= 2, clamp non-expansive.
const float PROC_LIP_WORLEY3 = 1.0;
const float PROC_LIP_VORONOI_EDGE = 2.0;

// Periodic directional noise: each term is sin(V_i . p * 2*pi + phase), so
// its gradient is 2*pi*V_i*cos and the scaled-sum bound is exact triangle.
float procLipDirectional3(vec3 period, vec3 dir) {
    const vec3 per = max(floor(period + 0.5), vec3(1.0));
    const float twopi = 6.28318530718;
    const vec3 v0 = per * dir;
    const vec3 v1 = per * vec3(2.0, 1.0, -1.0);
    const vec3 v2 = per * vec3(-1.0, 2.0, 1.0);
    return twopi * (0.55 * length(v0) + 0.28 * length(v1) +
                    0.17 * length(v2));
}

// procAnisoFbm3(p, period, stretch, octaves, seed): procTileFbm3(p*stretch).
float procLipAnisoFbm3(vec3 stretch, int octaves) {
    const vec3 s = abs(stretch);
    return procLipTileFbm3(octaves, 0.5, 2.0) * max(s.x, max(s.y, s.z));
}

// sin(dot(normalize(dir), p) * freq * 2*pi + phase): |grad| = |freq|*2*pi.
float procLipAnalyticRipple(float freq) {
    return abs(freq) * 6.28318530718;
}

// Safe conservative sphere-trace step for a field with Lipschitz bound L.
float procConservativeStep(float fieldValue, float lipschitzBound) {
    return abs(fieldValue) / max(lipschitzBound, 1.0e-5);
}


#endif // PROCEDURAL_SDF_PROCEDURALSDFLIPSCHITZ_GLSL
