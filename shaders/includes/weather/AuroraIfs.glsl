#ifndef AURORA_IFS_GLSL
#define AURORA_IFS_GLSL

// Shared IFS (iterated function system) description for the aurora curtains,
// after Inigo Quilez's "IFS fractals" article
// (https://iquilezles.org/articles/ifsfractals/). Both compute passes
// (shaders/computation/weather/AuroraAccumulate.comp and AuroraResolve.comp)
// and the sky sampler (shaders/includes/weather/Aurora.glsl) include this file
// so the domain mapping, layer count and transform maps stay in sync.
//
// The domain constants below are duplicated in SkyRenderer.cpp when it builds
// the push constants and the 256x256 aurora texture; keep both copies equal:
//   AURORA_EXTENT, AURORA_AZ_SPAN, AURORA_EL_SPAN, AURORA_EL_CENTER,
//   AURORA_LAYERS, AURORA_MAX_ITERATIONS, AURORA_CHAINS.
#include "../noise/Perlin.glsl"

// p-space domain [-AURORA_EXTENT, AURORA_EXTENT]^2 maps onto the visible sky
// patch: azimuth span AURORA_AZ_SPAN radians and elevation span
// AURORA_EL_SPAN radians centred on elevation AURORA_EL_CENTER.
const float AURORA_EXTENT = 1.2;
const float AURORA_AZ_SPAN = 2.4;
const float AURORA_EL_SPAN = 0.45;
const float AURORA_EL_CENTER = 0.5;
const int AURORA_LAYERS = 3;
const int AURORA_MAX_ITERATIONS = 48;
// Coincident chaos-game sample chains per bin: the accumulate pass launches
// AURORA_CHAINS independent orbits per output cell (256 * 256 * 4 = 262144
// threads at the host resolution), all histogramming into the same bins, and
// the resolve pass normalises densities by samples * AURORA_CHAINS.
const int AURORA_CHAINS = 4;

// Four affine contractions (x' = a*x + b*y + e, y' = c*x + d*y + f). The maps
// are the previous seed maps scaled by 0.7, which makes the system strictly
// contractive on average: |det| = 0.1274, 0.134456, 0.129409, 0.1078, sum
// = 0.499065 < 1, so the chaos game converges to a proper fractal attractor
// instead of a repelling cloud. Must be dispatched with k in 0..3.
vec2 auroraIfsMap(uint k, vec2 p) {
    if (k == 0u) {
        return vec2(0.35 * p.x - 0.55,
                    0.364 * p.y - 0.35);
    } else if (k == 1u) {
        return vec2(0.35 * p.x + 0.084 * p.y + 0.55,
                    -0.084 * p.x + 0.364 * p.y - 0.35);
    } else if (k == 2u) {
        return vec2(0.294 * p.x - 0.175 * p.y - 0.10,
                    0.175 * p.x + 0.336 * p.y + 0.55);
    }
    return vec2(0.28 * p.x + 0.154 * p.y + 0.12,
                -0.14 * p.x + 0.308 * p.y - 0.65);
}

// Transform selection proportional to |det A|. The thresholds are the exact
// normalised cumulative determinants divided by 0.499065.
uint auroraIfsPick(float u) {
    if (u < 0.255277) return 0u;
    if (u < 0.524694) return 1u;
    if (u < 0.784001) return 2u;
    return 3u;
}

// Nonlinear twist: rotate p by twist * (1.8 * p.x + 0.65 * sinPhase), where the
// caller passes the animated sine phase so the fold ripples over time.
vec2 auroraIfsTwist(vec2 p, float twist, float sinPhase) {
    const float angle = twist * (1.8 * p.x + 0.65 * sinPhase);
    const float ct = cos(angle);
    const float st = sin(angle);
    return mat2(ct, st, -st, ct) * p;
}

// Base-4 address recurrence: append transform digit k and keep the fraction,
// so orbit points on the same branch share a coherent address in [0, 1).
float auroraIfsAddress(float address, uint k) {
    return fract((address + float(k)) * 0.25);
}

// Deterministic per-thread RNG step: advance and return a value in [0, 1).
float auroraIfsRand(inout uint state) {
    state = pcgHash(state);
    return uintToUnitFloat(state);
}

#endif // AURORA_IFS_GLSL
