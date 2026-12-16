#ifndef PROCEDURAL_NOISE_GLSL
#define PROCEDURAL_NOISE_GLSL

// Seamlessly tileable 2D procedural noise for the GPU material generator.
// Reuses the hash, fade and gradient table from Perlin2D.glsl (the existing
// dependency-free 2D Perlin library) and wraps lattice cells by an integer
// period so every pattern repeats exactly at the texture edge.
#include "Perlin2D.glsl"

struct ProcVoronoi {
    float f1;
    float f2;
    float edge;
    float cellHash;
};

float procHash2(vec2 cell, float seed) {
    return perlin2d_hash12(cell + vec2(13.37, 7.91) * (seed + 1.0));
}

vec2 procGradient2(vec2 cell, float seed) {
    const float h = procHash2(cell, seed);
    const int idx = int(h * 8.0) & 7;
    return perlin2d_grad_table[idx];
}

// Periodic 2D gradient noise. `p` is in lattice units; `period` is the integer
// lattice period wrapped on both axes.
float procTilePerlin(vec2 p, float period, float seed) {
    const float per = max(1.0, floor(period + 0.5));
    const vec2 i = floor(p);
    const vec2 f = fract(p);
    const vec2 u = perlin2d_fade(f);
    const vec2 i0 = mod(i, vec2(per));
    const vec2 i1 = mod(i + vec2(1.0), vec2(per));
    const vec2 c00 = vec2(i0.x, i0.y);
    const vec2 c10 = vec2(i1.x, i0.y);
    const vec2 c01 = vec2(i0.x, i1.y);
    const vec2 c11 = vec2(i1.x, i1.y);
    const float n00 = dot(procGradient2(c00, seed), f);
    const float n10 = dot(procGradient2(c10, seed), f - vec2(1.0, 0.0));
    const float n01 = dot(procGradient2(c01, seed), f - vec2(0.0, 1.0));
    const float n11 = dot(procGradient2(c11, seed), f - vec2(1.0, 1.0));
    const float nx0 = mix(n00, n10, u.x);
    const float nx1 = mix(n01, n11, u.x);
    // Perlin 2D gradients of unit length produce roughly [-0.7, 0.7]; scale
    // to an approximate [-1, 1] range for predictable composition scores.
    return clamp(mix(nx0, nx1, u.y) * 1.41421356, -1.0, 1.0);
}

// Seamlessly tileable fBm over uv in [0,1)^2. Each octave uses an integer
// period max(1, round(f0 * lacunarity^k)), so fractional lacunarity values
// still wrap exactly at the tile boundary.
float procTileFbm(vec2 uv, float baseFrequency, int octaves,
                  float persistence, float lacunarity, float seed) {
    const int oct = clamp(octaves, 1, 8);
    const float lac = max(lacunarity, 1.01);
    float total = 0.0;
    float norm = 0.0;
    float amp = 1.0;
    float frequency = max(1.0, baseFrequency);
    for (int i = 0; i < 8; ++i) {
        if (i >= oct) break;
        const float f = max(1.0, floor(frequency + 0.5));
        const vec2 offset = vec2(seed * 3.17 + float(i) * 11.3,
                                 seed * 5.21 - float(i) * 7.7);
        total += amp * procTilePerlin(uv * f + offset, f,
                                      seed + float(i) * 17.0);
        norm += amp;
        amp *= clamp(persistence, 0.0, 1.0);
        frequency *= lac;
    }
    return clamp(total / max(norm, 1.0e-5), -1.0, 1.0);
}

// Seamlessly tileable jittered Voronoi F1/F2 over uv in [0,1)^2 with an
// integer cell count. Wraps the 3x3 neighbourhood cell indices so the pattern
// repeats exactly at the texture boundary.
ProcVoronoi procTileVoronoi(vec2 uv, float cells, float jitter, float seed) {
    const float period = max(1.0, floor(cells + 0.5));
    const vec2 q = uv * period;
    const vec2 base = floor(q);
    float f1 = 8.0;
    float f2 = 8.0;
    float id = 0.0;
    const float jit = clamp(jitter, 0.0, 1.0);
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            const vec2 cell = base + vec2(float(i), float(j));
            const vec2 wrapped = mod(cell, vec2(period));
            const vec2 h = vec2(procHash2(wrapped + vec2(11.7, 3.3), seed),
                                procHash2(wrapped + vec2(5.1, 19.4), seed + 7.0));
            const vec2 site = cell + 0.5 + (h - 0.5) * jit;
            const float d = length(q - site);
            if (d < f1) {
                f2 = f1;
                f1 = d;
                id = h.x;
            } else if (d < f2) {
                f2 = d;
            }
        }
    }
    ProcVoronoi v;
    v.f1 = f1;
    v.f2 = f2;
    v.edge = f2 - f1;
    v.cellHash = id;
    return v;
}

#endif // PROCEDURAL_NOISE_GLSL
