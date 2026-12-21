#ifndef PROC_GRAPH_NOISE_GLSL
#define PROC_GRAPH_NOISE_GLSL

#include "ProcGraphCommon.glsl"


float procGraphTileNoiseScalar(uint op, vec3 q, vec3 period, int oct,
                               float seed) {
    if (op == PROC_GRAPH_OP_NOISE_DIRECTIONAL) {
        return procTileDirectional3(q, period, vec3(0.55, 0.28, 0.17), seed);
    }
    if (op == PROC_GRAPH_OP_NOISE_WAVE) {
        return proc3WaveStatic(q, period, seed);
    }
    // Perlin / fBm / anisotropic / ridged / turbulence (and the unknown-op
    // fallback, which matches Perlin) share one bounded octave loop with a
    // single Perlin call site.
    const bool isFbm = (op == PROC_GRAPH_OP_NOISE_FBM ||
                        op == PROC_GRAPH_OP_NOISE_ANISOTROPIC);
    const bool isRidged = (op == PROC_GRAPH_OP_NOISE_RIDGED);
    const bool isTurbulence = (op == PROC_GRAPH_OP_NOISE_TURBULENCE);
    const bool isPerlin = !(isFbm || isRidged || isTurbulence);
    const int octaveCount = isPerlin ? 1 : oct;
    const float persistence = isFbm ? 0.55 : 0.5;
    const float seedStep = isFbm ? 17.0 : (isRidged ? 19.0 : 23.0);
    const int powerMode = isRidged ? 1 : (isTurbulence ? 2 : 0);
    vec3 coord = q * period;
    vec3 curFreq = period;
    float total = 0.0;
    float norm = 0.0;
    float amp = 1.0;
    for (int oi = 0; oi < 4; ++oi) {
        if (oi >= octaveCount) break;
        const vec3 f = max(floor(curFreq + 0.5), vec3(1.0));
        const float octaveSeed = seed + float(oi) * seedStep;
        const vec3 offset = isFbm
            ? vec3(seed * 3.17 + float(oi) * 11.3,
                   seed * 5.21 - float(oi) * 7.7,
                   seed * 1.93 + float(oi) * 5.1)
            : vec3(0.0);
        const float n = procTilePerlin3(coord + offset, f, octaveSeed);
        float term = n;
        if (powerMode == 1) {
            const float ridge = 1.0 - abs(n);
            term = ridge * ridge;
        } else if (powerMode == 2) {
            term = abs(n);
        }
        total += amp * term;
        norm += amp;
        amp *= persistence;
        curFreq *= 2.0;
        coord *= 2.0;
    }
    float value = clamp(total / max(norm, 1.0e-5), -1.0, 1.0);
    if (powerMode != 0) value = value * 2.0 - 1.0;
    return value;
}

float procGraphWorleyNoiseFromVoronoi(uint op, ProcVoronoi3 v) {
    const float base = (op == PROC_GRAPH_OP_NOISE_WORLEY)
        ? clamp(v.f1, 0.0, 1.0)
        : mix(v.hash, clamp(v.edge * 2.0, 0.0, 1.0), 0.35);
    return clamp(base * 2.0 - 1.0, -1.0, 1.0);
}

float procGraphTileNoiseNonVoronoi(uint op, vec3 q, vec3 freq, float octaves,
                                   float jitter, float seed) {
    const vec3 period = max(floor(freq + 0.5), vec3(1.0));
    const int oct = clamp(int(octaves + 0.5), 1, 4);
    return procGraphTileNoiseScalar(op, q, period, oct, seed);
}

float procGraphTileNoise(uint op, vec3 q, vec3 freq, float octaves,
                         float jitter, float seed) {
    const vec3 period = max(floor(freq + 0.5), vec3(1.0));
    const int oct = clamp(int(octaves + 0.5), 1, 4);
    if (op == PROC_GRAPH_OP_NOISE_WORLEY ||
        op == PROC_GRAPH_OP_NOISE_VORONOI) {
        const ProcVoronoi3 v = procTileVoronoi3(
            q * period, period, clamp(jitter, 0.0, 1.0), seed);
        return procGraphWorleyNoiseFromVoronoi(op, v);
    }
    return procGraphTileNoiseScalar(op, q, period, oct, seed);
}

// Distance-filtered graph noise used by the full shading variant. qPixel is
// the pixel footprint in graph q units; qPixel <= 0 keeps the historical full
// detail. Octave-bearing fBm/ridged/turbulence fade per octave, while single
// octave operators fade their amplitude continuously toward the Nyquist band.
float procGraphTileNoiseLod(uint op, vec3 q, vec3 freq, float octaves,
                            float jitter, float seed, float qPixel) {
#ifdef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    return procGraphTileNoise(op, q, freq, octaves, jitter, seed);
#else
    float fallbackWeight = 1.0;
    if (qPixel > 1.0e-7) {
        const vec3 period = max(floor(freq + 0.5), vec3(1.0));
        const int oct = clamp(int(octaves + 0.5), 1, 4);
        const float baseFreq = max(period.x, max(period.y, period.z));
        const float budget = procNoiseOctaveBudget(baseFreq, qPixel);
        const float singleWeight = clamp(budget, 0.0, 1.0);
        if (op == PROC_GRAPH_OP_NOISE_FBM ||
            op == PROC_GRAPH_OP_NOISE_ANISOTROPIC) {
            return procTileFbm3Lod(q * period, period, oct, 0.55, 2.0, seed,
                                   budget);
        }
        if (op == PROC_GRAPH_OP_NOISE_RIDGED) {
            return procTileRidged3Lod(q * period, period, oct, seed, budget) *
                       2.0 - 1.0;
        }
        if (op == PROC_GRAPH_OP_NOISE_TURBULENCE) {
            return procTileTurbulence3Lod(q * period, period, oct, seed,
                                          budget) * 2.0 - 1.0;
        }
        fallbackWeight = singleWeight;
    }
    return procGraphTileNoise(op, q, freq, octaves, jitter, seed) *
           fallbackWeight;
#endif
}

#endif // PROC_GRAPH_NOISE_GLSL
