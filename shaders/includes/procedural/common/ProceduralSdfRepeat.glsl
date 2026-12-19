#ifndef PROCEDURAL_SDF_PROCEDURALSDFREPEAT_GLSL
#define PROCEDURAL_SDF_PROCEDURALSDFREPEAT_GLSL

// Extended periodic noise, repeat lattices, pebble fields and analytic waves.
#include "ProceduralSdfExtendedPrimitives.glsl"
// ─────────────────────────────────────────────────────────────────────────────
// Extended periodic procedural noise (all tile exactly on integer periods).
// ─────────────────────────────────────────────────────────────────────────────

// Cheap static periodic wave usable from pure helpers without depending on
// ProceduralMaterial3D's proc3Wave definition.
float proc3WaveStatic(vec3 q, vec3 freq, float seed) {
    const float TAU = 6.28318530718;
    const vec3 f = max(floor(freq + 0.5), vec3(1.0));
    const vec3 p = q * f * TAU;
    const float a = sin(mod(p.x + p.y + p.z + mod(seed, TAU), TAU));
    const float b = sin(mod(p.x - p.y + p.z * 2.0 +
                           mod(seed * 1.73 + 1.1, TAU), TAU));
    const float c = sin(mod(p.x * 2.0 + p.y - p.z +
                           mod(seed * 2.27 + 2.4, TAU), TAU));
    return (a + b + c) * (0.8 / 3.0);
}

float procTileRidged3(vec3 p, vec3 period, int octaves, float seed) {
    const int oct = clamp(octaves, 1, 5);
    float total = 0.0;
    float norm = 0.0;
    float amp = 1.0;
    vec3 freq = max(period, vec3(1.0));
    vec3 coord = p;
    for (int i = 0; i < 5; ++i) {
        if (i >= oct) break;
        const vec3 f = max(floor(freq + 0.5), vec3(1.0));
        const float n = procTilePerlin3(coord, f, seed + float(i) * 19.0);
        const float ridge = 1.0 - abs(n);
        total += amp * ridge * ridge;
        norm += amp;
        amp *= 0.5;
        freq *= 2.0;
        coord *= 2.0;
    }
    return clamp(total / max(norm, 1.0e-5), 0.0, 1.0);
}

float procTileRidged3Lod(vec3 p, vec3 period, int octaves, float seed,
                         float octaveBudget) {
    const int oct = clamp(octaves, 1, 5);
    float total = 0.0;
    float norm = 0.0;
    float amp = 1.0;
    vec3 freq = max(period, vec3(1.0));
    vec3 coord = p;
    for (int i = 0; i < 5; ++i) {
        if (i >= oct) break;
        const vec3 f = max(floor(freq + 0.5), vec3(1.0));
        const float w = procOctaveWeight(i, octaveBudget);
        if (w > 0.0) {
            const float n = procTilePerlin3(coord, f, seed + float(i) * 19.0);
            const float ridge = 1.0 - abs(n);
            total += amp * w * ridge * ridge;
            norm += amp * w;
        }
        amp *= 0.5;
        freq *= 2.0;
        coord *= 2.0;
    }
    if (!(norm > 1.0e-5)) return 0.0;
    return clamp(total / norm, 0.0, 1.0);
}

float procTileTurbulence3(vec3 p, vec3 period, int octaves, float seed) {
    const int oct = clamp(octaves, 1, 5);
    float total = 0.0;
    float norm = 0.0;
    float amp = 1.0;
    vec3 freq = max(period, vec3(1.0));
    vec3 coord = p;
    for (int i = 0; i < 5; ++i) {
        if (i >= oct) break;
        const vec3 f = max(floor(freq + 0.5), vec3(1.0));
        total += amp * abs(procTilePerlin3(coord, f, seed + float(i) * 23.0));
        norm += amp;
        amp *= 0.5;
        freq *= 2.0;
        coord *= 2.0;
    }
    return clamp(total / max(norm, 1.0e-5), 0.0, 1.0);
}

float procTileTurbulence3Lod(vec3 p, vec3 period, int octaves, float seed,
                             float octaveBudget) {
    const int oct = clamp(octaves, 1, 5);
    float total = 0.0;
    float norm = 0.0;
    float amp = 1.0;
    vec3 freq = max(period, vec3(1.0));
    vec3 coord = p;
    for (int i = 0; i < 5; ++i) {
        if (i >= oct) break;
        const vec3 f = max(floor(freq + 0.5), vec3(1.0));
        const float w = procOctaveWeight(i, octaveBudget);
        if (w > 0.0) {
            total += amp * w * abs(procTilePerlin3(
                coord, f, seed + float(i) * 23.0));
            norm += amp * w;
        }
        amp *= 0.5;
        freq *= 2.0;
        coord *= 2.0;
    }
    if (!(norm > 1.0e-5)) return 0.0;
    return clamp(total / norm, 0.0, 1.0);
}

float procTileWorley3(vec3 p, vec3 period, float jitter, float seed) {
    const ProcVoronoi3 v = procTileVoronoi3(p, period, jitter, seed);
    return clamp(v.f1, 0.0, 1.0);
}

// Anisotropic directional periodic noise: `dir` is the integer repeat vector,
// `across` the resolution along the perpendicular axes.
float procTileDirectional3(vec3 p, vec3 period, vec3 dir, float seed) {
    const vec3 per = max(floor(period + 0.5), vec3(1.0));
    const vec3 d = dir;
    const float along = dot(p * per, d);
    const vec3 n = vec3(sin(along * 6.2831853 + seed),
                        sin((p.x * per.x * 2.0 + p.y * per.y - p.z * per.z) *
                                6.2831853 + seed * 1.37),
                        sin((p.y * per.y * 2.0 - p.x * per.x + p.z * per.z) *
                                6.2831853 + seed * 2.11));
    return dot(n, vec3(0.55, 0.28, 0.17));
}

float procAnisoFbm3(vec3 p, vec3 period, vec3 stretch, int octaves,
                    float seed) {
    return procTileFbm3(p * stretch, max(floor(period * stretch + 0.5),
                                        vec3(1.0)),
                        octaves, 0.5, 2.0, seed);
}

float procAnalyticRipple(vec3 p, vec3 dir, float freq, float phase) {
    const float d = dot(normalize(dir), p);
    return sin(d * freq * 6.2831853 + phase);
}

// ─────────────────────────────────────────────────────────────────────────────
// Universal spatial repetition framework.
// All repetition functions keep integer lattice coordinates and wrapped hashes,
// so repeated materials remain world-anchored, negative-safe and stable across
// chunks/LODs. `ProcRepeat` holds the local remainder and the wrapped cell id.
// ─────────────────────────────────────────────────────────────────────────────

struct ProcRepeat {
    vec3 local;   // p - round(p / period) * period, in [-period/2, period/2]
    vec3 cell;    // integer cell index (unwrapped; hash wraps by period)
    vec3 wrapped; // cell index wrapped into [0, period)
    float hash;
    float hash2;
};

vec3 procRepeat3Local(vec3 p, vec3 period) {
    const vec3 c = max(period, vec3(1.0e-5));
    return p - floor(p / c + 0.5) * c;
}

vec3 procRepeatIndex3(vec3 p, vec3 period) {
    const vec3 c = max(period, vec3(1.0e-5));
    return floor(p / c + 0.5);
}

ProcRepeat procRepeat3(vec3 p, vec3 period, int bond, float seed) {
    vec3 c = max(floor(period + 0.5), vec3(1.0));
    vec3 q = p;
    if (bond == 1) {
        // Running bond: alternate rows along Y shift both X and Z by half.
        const float row = floor(q.y + 0.5);
        const float stagger = mod(row, 2.0) * 0.5;
        q.x += stagger * c.x;
        q.z += stagger * c.z;
    } else if (bond == 2) {
        // Third-row running bond along X.
        const float row = floor(q.y + 0.5);
        q.x += mod(row, 3.0) / 3.0 * c.x;
    } else if (bond == 3) {
        // Hexagonal honeycomb: alternate rows shift X by half and stagger Z.
        const float row = floor(q.y + 0.5);
        q.x += mod(row, 2.0) * 0.5 * c.x;
    }
    const vec3 idx = floor(q + 0.5);
    const vec3 cell = idx;
    const vec3 wrapped = mod(cell, c);
    ProcRepeat r;
    r.cell = cell;
    r.wrapped = wrapped;
    r.local = q - idx;
    const vec3 hs = wrapped + vec3(3.1, 7.7, 11.3);
    r.hash = procSdfHash3(hs, seed);
    r.hash2 = procSdfHash3(wrapped + vec3(17.3, 5.1, 23.9), seed + 19.0);
    return r;
}

ProcRepeat procRepeatAniso(vec3 p, vec3 period, vec3 stagger, float seed) {
    vec3 c = max(floor(period + 0.5), vec3(1.0));
    vec3 q = p + stagger * c;
    const vec3 idx = floor(q + 0.5);
    ProcRepeat r;
    r.cell = idx;
    r.wrapped = mod(idx, c);
    r.local = q - idx;
    r.hash = procSdfHash3(r.wrapped + vec3(3.1, 7.7, 11.3), seed);
    r.hash2 = procSdfHash3(r.wrapped + vec3(17.3, 5.1, 23.9), seed + 19.0);
    return r;
}

// 2D hexagonal repetition in XZ: returns nearest hex cell local coordinate and
// wrapped cell id. `size` is the hex circumradius; rows alternate by half.
struct ProcHexRepeat {
    vec2 local;
    vec2 cell;
    float hash;
};

ProcHexRepeat procRepeatHex2(vec2 p, float size, float seed) {
    const float s = max(size, 1.0e-5);
    const vec2 r = vec2(1.0, 1.7320508);
    vec2 q = p / s;
    vec2 cell = floor(q / r);
    const vec2 f = q / r - cell;
    const vec2 o = vec2(0.5, 0.5) + vec2(0.0, 0.5) * step(0.5, f.y);
    if (dot(f - o, f - o) > 0.25) {
        cell += vec2(0.0, 0.0);
    }
    ProcHexRepeat h;
    h.cell = cell;
    h.local = (f - o) * r;
    h.hash = procSdfHash3(vec3(cell, 0.0), seed);
    return h;
}

// Radial repetition: folds a 2D point around `count` sectors.
struct ProcRadial {
    vec2 local;
    float sector;
    float hash;
};

ProcRadial procRepeatRadial2(vec2 p, int count, float seed) {
    const float n = max(float(count), 1.0);
    const float a = atan(p.y, p.x);
    const float seg = floor((a / 6.2831853 + 0.5) * n);
    const float sa = (seg / n) * 6.2831853;
    const float cs = cos(sa);
    const float sn = sin(sa);
    ProcRadial r;
    r.local = vec2(p.x * cs + p.y * sn, -p.x * sn + p.y * cs);
    r.sector = mod(seg, n);
    r.hash = procSdfHash3(vec3(r.sector, 3.1, 7.7), seed);
    return r;
}

// Deterministic per-cell hash helper for repeated materials.
float procRepeatHash(vec3 cell, float seed) {
    return procSdfHash3(cell, seed);
}

// ─────────────────────────────────────────────────────────────────────────────
// Repeated pebble / gravel field with bounded neighbour search.
// A single SDF describes an arbitrary number of pebbles on a periodic 3D
// lattice. Each cell owns one jittered site; because jitter/radius can cross a
// cell face, the field checks the 3x3x3 bounded neighbourhood (27 candidates,
// deterministic). The returned `sd` is in lattice-local units before world
// scaling by the caller; `cell`/`hash` identify the nearest candidate for
// per-pebble material variation.
// ─────────────────────────────────────────────────────────────────────────────

struct ProcPebbleField {
    float sd;      // signed distance to nearest pebble surface
    float hash;    // nearest pebble hash [0,1]
    float hash2;   // secondary nearest pebble hash [0,1]
    vec3 cell;     // wrapped nearest cell
    vec3 local;    // nearest pebble local coordinate
};

// `neighborRadius` 0 requests the fast single-cell path, but the evaluator
// promotes it to radius 1 whenever jitter + radius could carry a primitive
// across a cell face (conservative bounded search; never misses valid pebbles).
ProcPebbleField procRepeatedPebble3(vec3 p, vec3 counts, float radiusInCell,
                                    float sizeJitter, float radiusJitter,
                                    vec3 flatten, float angular, float jitter,
                                    float seed, int neighborRadius) {
    ProcPebbleField outField;
    outField.sd = 1.0e4;
    outField.hash = 0.5;
    outField.hash2 = 0.5;
    outField.cell = vec3(0.0);
    outField.local = vec3(0.0);
    const vec3 c = max(floor(counts + 0.5), vec3(1.0));
    // `p` is in tile units; cell spacing is 1 / c. Work in integer cell
    // coordinates for the bounded neighbour search, then convert the nearest
    // site back to tile units for distance evaluation.
    const vec3 pf = p * c;
    const vec3 base = floor(pf + 0.5);
    const vec3 wrappedBase = mod(base, c);
    const float jit = clamp(jitter, 0.0, 0.48);
    const float reach = jit + radiusInCell *
                        (1.0 + 0.5 * max(sizeJitter, 0.0) +
                         0.5 * max(radiusJitter, 0.0)) * 1.1;
    const int nr = max(clamp(neighborRadius, 0, 1), reach > 0.48 ? 1 : 0);
    for (int k = -nr; k <= nr; ++k) {
        for (int j = -nr; j <= nr; ++j) {
            for (int i = -nr; i <= nr; ++i) {
                const vec3 cellIndex = wrappedBase +
                                       vec3(float(i), float(j), float(k));
                const vec3 wcell = mod(cellIndex, c);
                const float h1 = procSdfHash3(wcell + vec3(3.1, 7.7, 11.3), seed);
                const float h2 = procSdfHash3(wcell + vec3(17.3, 5.1, 23.9), seed + 19.0);
                const float h3 = procSdfHash3(wcell + vec3(5.3, 13.1, 2.7), seed + 31.0);
                const vec3 center = (vec3(h1, h2, h3) - 0.5) * (2.0 * jit);
                const vec3 site = (cellIndex + center) / c;
                const vec3 local = p - site;
                const float r = max(radiusInCell *
                                    (1.0 + (h1 - 0.5) * sizeJitter), 1.0e-4);
                const vec3 cellScale = 1.0 / c;
                const vec3 radii = r * cellScale *
                                   (vec3(1.0 + (h2 - 0.5) * radiusJitter,
                                         1.0 + (h3 - 0.5) * radiusJitter,
                                         1.0 + (h1 - 0.5) * radiusJitter)) *
                                   max(flatten, vec3(0.05));
                const float sd = procSdRoundedPebble(local, radii, angular,
                                                     0.35, seed + h1 * 10.0);
                if (sd < outField.sd) {
                    outField.sd = sd;
                    outField.hash = h1;
                    outField.hash2 = h2;
                    outField.cell = wcell;
                    outField.local = local;
                }
            }
        }
    }
    return outField;
}

// Simplified single-cell pebble (fast path when jitter + radius stay inside
// the cell; callers guarantee no cross-cell primitive). Provided for family
// recipes that need a compact per-cell pebble without 27 candidates.
float procPebbleCellSdf(vec3 local, float radius, float angular,
                        vec3 flatten, float seed) {
    return procSdRoundedPebble(local, vec3(radius) * flatten, angular, 0.30,
                               seed);
}


#endif // PROCEDURAL_SDF_PROCEDURALSDFREPEAT_GLSL
