#ifndef PROCEDURAL_SDF_PROCEDURALSDFNOISE_GLSL
#define PROCEDURAL_SDF_PROCEDURALSDFNOISE_GLSL

// 3D hash, periodic gradient noise, fBm and Voronoi noise.
// ── 3D hash and periodic gradient noise ─────────────────────────────────

uint procSdfHashU(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    return v.x;
}

uvec3 procSdfSeedVector(float seed) {
    const uint s = uint(max(seed, 0.0));
    return uvec3(s * 2654435761u, s * 2246822519u, s * 3266489917u);
}

float procSdfHash3Seeded(vec3 cell, uvec3 seedVec) {
    const uvec3 offset = uvec3(1u << 20u);
    const uvec3 c = uvec3(ivec3(cell) + ivec3(1 << 20)) ^ seedVec;
    return float(procSdfHashU(c + offset)) * (1.0 / 4294967295.0);
}

float procSdfHash3(vec3 cell, float seed) {
    return procSdfHash3Seeded(cell, procSdfSeedVector(seed));
}

// Decode the 12 axis-plane gradients from a hash without branching. The
// former const array with a dynamic index was copied into Function memory per
// call in the unoptimized GLSL path; an if/else decode diverged across lanes
// in the noise field. Ternary selects stay branchless and keep the same order:
// rows 0..3 are XY diagonals, 4..7 XZ, 8..11 YZ.
vec3 procSdfGradientFromHash(uint h) {
    const uint axis = h >> 2u;
    const float sx = (h & 1u) != 0u ? -1.0 : 1.0;
    const float sy = (h & 2u) != 0u ? -1.0 : 1.0;
    return vec3(axis == 2u ? 0.0 : sx,
                axis == 0u ? sy : (axis == 2u ? sx : 0.0),
                axis == 0u ? 0.0 : sy);
}

vec3 procSdfGradient3(vec3 cell, float seed) {
    const uvec3 offset = uvec3(1u << 20u);
    const uvec3 c = uvec3(ivec3(cell) + ivec3(1 << 20)) ^ procSdfSeedVector(seed);
    return procSdfGradientFromHash(procSdfHashU(c + offset) % 12u);
}

// Corner dot product of periodic gradient noise with a precomputed seed
// vector and prebiased integer cell coordinates. Computing the seed once per
// Perlin sample and returning the scalar dot avoids 8 seed-vector
// recomputations and 8 live gradient vectors at once; every select below is a
// scalar ternary (OpSelect) so the gradient decode has no lane-divergent
// branches.
float procSdfGradientCornerDot(uvec3 cellBits, uvec3 seedVec, vec3 off) {
    const uvec3 offset = uvec3(1u << 20u);
    const uint h = procSdfHashU((cellBits ^ seedVec) + offset) % 12u;
    const uint axis = h >> 2u;
    const float sx = (h & 1u) != 0u ? -1.0 : 1.0;
    const float sy = (h & 2u) != 0u ? -1.0 : 1.0;
    const bool ax0 = axis == 0u;
    const bool ax2 = axis == 2u;
    const float gx = ax2 ? 0.0 : sx;
    const float gy = (ax0 ? sy : 0.0) + (ax2 ? sx : 0.0);
    const float gz = ax0 ? 0.0 : sy;
    return gx * off.x + gy * off.y + gz * off.z;
}

vec3 procSdfFade(vec3 t) {
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

// Periodic 3D gradient noise. `p` and `period` are in lattice units; every
// integer period component is wrapped, so the field repeats exactly.
float procTilePerlin3(vec3 p, vec3 period, float seed) {
    const vec3 per = max(floor(period + 0.5), vec3(1.0));
    const vec3 i = floor(p);
    const vec3 f = fract(p);
    const vec3 u = procSdfFade(f);
    const vec3 i0 = mod(i, per);
    const vec3 i1 = mod(i + vec3(1.0), per);
    const uvec3 sv = procSdfSeedVector(seed);
    // Convert the wrapped lattice coordinates once and pre-bias to the
    // non-negative hash domain. Unrolled scalar corner dots with immediate
    // mixes keep the hot noise path free of loop overhead and divergent
    // gradient-decode branches.
    const uvec3 b0 = uvec3(ivec3(i0) + ivec3(1 << 20));
    const uvec3 b1 = uvec3(ivec3(i1) + ivec3(1 << 20));
    const float fx = f.x, fy = f.y, fz = f.z;
    const float fmx = fx - 1.0, fmy = fy - 1.0, fmz = fz - 1.0;

    const float a000 = procSdfGradientCornerDot(
        uvec3(b0.x, b0.y, b0.z), sv, vec3(fx, fy, fz));
    const float a100 = procSdfGradientCornerDot(
        uvec3(b1.x, b0.y, b0.z), sv, vec3(fmx, fy, fz));
    const float nx00 = mix(a000, a100, u.x);

    const float a010 = procSdfGradientCornerDot(
        uvec3(b0.x, b1.y, b0.z), sv, vec3(fx, fmy, fz));
    const float a110 = procSdfGradientCornerDot(
        uvec3(b1.x, b1.y, b0.z), sv, vec3(fmx, fmy, fz));
    const float nx10 = mix(a010, a110, u.x);
    const float nxy0 = mix(nx00, nx10, u.y);

    const float a001 = procSdfGradientCornerDot(
        uvec3(b0.x, b0.y, b1.z), sv, vec3(fx, fy, fmz));
    const float a101 = procSdfGradientCornerDot(
        uvec3(b1.x, b0.y, b1.z), sv, vec3(fmx, fy, fmz));
    const float nx01 = mix(a001, a101, u.x);

    const float a011 = procSdfGradientCornerDot(
        uvec3(b0.x, b1.y, b1.z), sv, vec3(fx, fmy, fmz));
    const float a111 = procSdfGradientCornerDot(
        uvec3(b1.x, b1.y, b1.z), sv, vec3(fmx, fmy, fmz));
    const float nx11 = mix(a011, a111, u.x);
    const float nxy1 = mix(nx01, nx11, u.y);
    // Unit 3D gradients span roughly [-0.87, 0.87]; normalize to [-1, 1].
    return clamp(mix(nxy0, nxy1, u.z) * 1.1547005, -1.0, 1.0);
}

// Per-sample detail LOD budget. `frequency` is the base noise frequency in
// tile units and `qPixel` is the world-size of one pixel measured in the same
// q coordinates. The Nyquist wavelength for octave 0 is 1/frequency; the
// returned floating budget is the number of octaves still resolved (with a
// half-octave fade band so octave weights change continuously). qPixel <= 0
// (generator/preview/geometry paths) returns "all octaves".
float procNoiseOctaveBudget(float frequency, float qPixel) {
    if (!(qPixel > 1.0e-7)) return 1.0e6;
    float f = max(frequency, 1.0e-5);
    float ratio = 1.0 / max(f * qPixel, 1.0e-7);
    return max(log2(max(ratio, 1.0e-7)) + 0.5, 0.0);
}

float procOctaveWeight(int octave, float octaveBudget) {
    return clamp(octaveBudget - float(octave), 0.0, 1.0);
}

// Seamlessly tileable 3D fBm. Each octave rounds its integer period, so the
// field wraps exactly at the tile boundary even for fractional lacunarity.
float procTileFbm3(vec3 p, vec3 period, int octaves, float persistence,
                   float lacunarity, float seed) {
    const int oct = clamp(octaves, 1, 6);
    const float lac = max(lacunarity, 1.01);
    float total = 0.0;
    float norm = 0.0;
    float amp = 1.0;
    vec3 freq = max(period, vec3(1.0));
    vec3 coord = p;
    for (int i = 0; i < 6; ++i) {
        if (i >= oct) break;
        const vec3 f = max(floor(freq + 0.5), vec3(1.0));
        const vec3 offset = vec3(seed * 3.17 + float(i) * 11.3,
                                 seed * 5.21 - float(i) * 7.7,
                                 seed * 1.93 + float(i) * 5.1);
        total += amp * procTilePerlin3(coord + offset, f,
                                       seed + float(i) * 17.0);
        norm += amp;
        amp *= clamp(persistence, 0.0, 1.0);
        freq *= lac;
        coord *= lac;
    }
    return clamp(total / max(norm, 1.0e-5), -1.0, 1.0);
}

// Distance-filtered fBm: identical to procTileFbm3 at an integer budget >=
// octaves, while each higher octave fades its amplitude linearly across the
// half-octave band before its Nyquist frequency. All octave positions are
// unchanged, so filtering never slides or restarts the pattern.
float procTileFbm3Lod(vec3 p, vec3 period, int octaves, float persistence,
                      float lacunarity, float seed, float octaveBudget) {
    const int oct = clamp(octaves, 1, 6);
    const float lac = max(lacunarity, 1.01);
    float total = 0.0;
    float norm = 0.0;
    float amp = 1.0;
    vec3 freq = max(period, vec3(1.0));
    vec3 coord = p;
    for (int i = 0; i < 6; ++i) {
        if (i >= oct) break;
        const vec3 f = max(floor(freq + 0.5), vec3(1.0));
        const float w = procOctaveWeight(i, octaveBudget);
        const vec3 offset = vec3(seed * 3.17 + float(i) * 11.3,
                                 seed * 5.21 - float(i) * 7.7,
                                 seed * 1.93 + float(i) * 5.1);
        if (w > 0.0) {
            total += amp * w * procTilePerlin3(coord + offset, f,
                                               seed + float(i) * 17.0);
            norm += amp * w;
        }
        amp *= clamp(persistence, 0.0, 1.0);
        freq *= lac;
        coord *= lac;
    }
    if (!(norm > 1.0e-5)) return 0.0;
    return clamp(total / norm, -1.0, 1.0);
}

// Slice of a periodic 3D fBm at a fixed depth. `freq` is the integer pattern
// frequency per tile; the z axis uses the same period so the slice stays a
// coherent volumetric field rather than a 2D pattern.
float procSliceFbm(vec2 uv, float freq, float depth, int octaves, float seed) {
    const float f = max(1.0, floor(freq + 0.5));
    return procTileFbm3(vec3(uv * f, depth * f), vec3(f, f, max(2.0, f)),
                        octaves, 0.5, 2.0, seed);
}

// ── 3D Voronoi ─────────────────────────────────────────────────────────

struct ProcVoronoi3 {
    float f1;    // distance to nearest site
    float f2;    // distance to second nearest site
    float edge;  // F2 - F1 (0 at cell boundaries)
    float hash;  // nearest cell hash
    vec3 cell;   // wrapped nearest cell coordinate
};

ProcVoronoi3 procTileVoronoi3(vec3 p, vec3 period, float jitter, float seed) {
    const vec3 per = max(floor(period + 0.5), vec3(1.0));
    const vec3 base = floor(p);
    float f1 = 8.0;
    float f2 = 8.0;
    float id = 0.0;
    vec3 best = vec3(0.0);
    const float jit = clamp(jitter, 0.0, 1.0);
    const uvec3 seed0 = procSdfSeedVector(seed);
    const uvec3 seed1 = procSdfSeedVector(seed + 7.0);
    const uvec3 seed2 = procSdfSeedVector(seed + 13.0);
    for (int k = -1; k <= 1; ++k) {
        for (int j = -1; j <= 1; ++j) {
            for (int i = -1; i <= 1; ++i) {
                const vec3 cell = base + vec3(float(i), float(j), float(k));
                const vec3 wrapped = mod(cell, per);
                const vec3 h = vec3(
                    procSdfHash3Seeded(wrapped + vec3(11.7, 3.3, 7.1), seed0),
                    procSdfHash3Seeded(wrapped + vec3(5.1, 19.4, 2.9), seed1),
                    procSdfHash3Seeded(wrapped + vec3(2.3, 8.8, 13.7), seed2));
                const vec3 site = cell + 0.5 + (h - 0.5) * jit;
                const float dist = length(p - site);
                if (dist < f1) {
                    f2 = f1;
                    f1 = dist;
                    id = h.x;
                    best = wrapped;
                } else if (dist < f2) {
                    f2 = dist;
                }
            }
        }
    }
    ProcVoronoi3 v;
    v.f1 = f1;
    v.f2 = f2;
    v.edge = max(f2 - f1, 0.0);
    v.hash = id;
    v.cell = best;
    return v;
}


#endif // PROCEDURAL_SDF_PROCEDURALSDFNOISE_GLSL
