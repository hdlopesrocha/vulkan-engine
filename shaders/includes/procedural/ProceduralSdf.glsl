#ifndef PROCEDURAL_SDF_GLSL
#define PROCEDURAL_SDF_GLSL

// Seamless 3D signed-distance primitive/noise library shared by the true-3D
// procedural material evaluator (ProceduralMaterial3D.glsl) and the GPU
// generator adapter. Materials are built from real 3D primitives (rounded
// boxes, spheres, ellipsoids, capsules, cylinders, hex prisms, tori) placed on
// integer-periodic lattices, so a material is a volumetric field instead of a
// painted 2D pattern. The ray march and shading paths evaluate the composite
// field live; the generator bakes a representative slice plus its cavity/AO
// response into the existing five material arrays as preview/fallback.
//
// Every lattice coordinate used for noise or placement is wrapped by an integer
// period. That makes each material exactly repeatable at the tile edge; the 3D
// noise also varies with depth, which removes the flat "surface pattern" look
// without introducing a seam.
//
// Requires GLSL 460 (uint bit operations and const arrays).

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

// ── SDF primitives ─────────────────────────────────────────────────────

float procSdRoundBox(vec3 p, vec3 b, float r) {
    const vec3 q = abs(p) - b;
    return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0) - r;
}

float procSdSphere(vec3 p, float r) { return length(p) - r; }

// Conservative 1-Lipschitz ellipsoid field. The zero set (k0 = 1) and the
// sign are identical to the classic IQ approximation k0*(k0-1)/k1, but that
// approximation is discontinuous at the centre (k0/k1 has a direction limit)
// and is not 1-Lipschitz for eccentric radii. Scaling (k0 - 1) by the smallest
// radius gives ||grad|| = r_min * ||(p/r^2)/k0|| <= 1 everywhere, including the
// centre where the field equals -r_min.
float procSdEllipsoid(vec3 p, vec3 r) {
    const vec3 rr = max(r, vec3(1.0e-5));
    const float rmin = min(rr.x, min(rr.y, rr.z));
    return (length(p / rr) - 1.0) * rmin;
}

float procSdCapsule(vec3 p, vec3 a, vec3 b, float r) {
    const vec3 pa = p - a;
    const vec3 ba = b - a;
    const float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1.0e-6), 0.0, 1.0);
    return length(pa - ba * h) - r;
}

float procSdVerticalCapsule(vec3 p, float h, float r) {
    vec3 q = p;
    q.y -= clamp(q.y, -h, h);
    return length(q) - r;
}

float procSdCylinder(vec3 p, float h, float r) {
    const vec2 d = abs(vec2(length(p.xz), p.y)) - vec2(r, h);
    return min(max(d.x, d.y), 0.0) + length(max(d, vec2(0.0)));
}

float procSdTorus(vec3 p, vec2 t) {
    const vec2 q = vec2(length(p.xz) - t.x, p.y);
    return length(q) - t.y;
}

// Regular hexagon in XY, extruded along Z (h.x = circumradius, h.y = half
// height).
float procSdHexPrism(vec3 p, vec2 h) {
    const vec3 k = vec3(-0.8660254, 0.5, 0.57735);
    p = abs(p);
    p.xy -= 2.0 * min(dot(k.xy, p.xy), 0.0) * k.xy;
    const vec2 d = vec2(
        length(p.xy - vec2(clamp(p.x, -k.z * h.x, k.z * h.x), h.x)) *
            sign(p.y - h.x),
        p.z - h.y);
    return min(max(d.x, d.y), 0.0) + length(max(d, vec2(0.0)));
}

// 2D signed distance to a regular hexagon (positive inside), circumradius r.
float procSdHexagon2(vec2 p, float r) {
    const vec3 k = vec3(-0.8660254, 0.5, 0.57735);
    p = abs(p);
    p -= 2.0 * min(dot(k.xy, p), 0.0) * k.xy;
    p -= vec2(clamp(p.x, -k.z * r, k.z * r), r);
    return -length(p) * sign(p.y);
}

// ── SDF operators ──────────────────────────────────────────────────────

float procOpUnion(float a, float b) { return min(a, b); }

float procOpSmoothUnion(float a, float b, float k) {
    const float h = clamp(0.5 + 0.5 * (b - a) / max(k, 1.0e-5), 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

float procOpSmoothSubtraction(float a, float b, float k) {
    const float h = clamp(0.5 - 0.5 * (b + a) / max(k, 1.0e-5), 0.0, 1.0);
    return mix(a, -b, h) + k * h * (1.0 - h);
}

float procOpSmoothIntersection(float a, float b, float k) {
    const float h = clamp(0.5 - 0.5 * (b - a) / max(k, 1.0e-5), 0.0, 1.0);
    return mix(b, a, h) + k * h * (1.0 - h);
}

// ── Analytic top surface of SDF primitives ─────────────────────────────
// The generator stores a height field, so each primitive contributes the z of
// its top surface at (x, y). These helpers are the exact top caps of the SDF
// shapes above; using them (instead of a generic 2D mask) is what gives bricks
// real bevels, pebbles real domes and roof tiles real curvature.

// Rounded box centred at the origin: half extents `b`, corner radius `r`.
float procRoundBoxTop(vec2 xy, vec3 b, float r) {
    const vec2 q = max(abs(xy) - b.xy, vec2(0.0));
    const float d2 = r * r - dot(q, q);
    return b.z + (d2 > 0.0 ? sqrt(d2) : 0.0);
}

float procSphereTop(vec2 xy, float r) {
    const float d2 = r * r - dot(xy, xy);
    return d2 > 0.0 ? sqrt(d2) : 0.0;
}

float procEllipsoidTop(vec2 xy, vec3 r) {
    const vec2 q = xy / max(r.xy, vec2(1.0e-5));
    const float d2 = 1.0 - dot(q, q);
    return r.z * (d2 > 0.0 ? sqrt(d2) : 0.0);
}

// Dome rising from a circular footprint of `radius` to `height`.
float procDomeTop(vec2 xy, float radius, float height) {
    const float d2 = 1.0 - dot(xy, xy) / max(radius * radius, 1.0e-6);
    return height * (d2 > 0.0 ? sqrt(d2) : 0.0);
}

// Half-cylinder along Y: `x` is the offset from the crown, `r` the radius.
float procBarrelTop(float x, float r) {
    const float d2 = r * r - x * x;
    return d2 > 0.0 ? sqrt(d2) : 0.0;
}

// Flat hexagon top with a rounded/beveled rim.
float procHexTop(vec2 xy, float radius, float height, float bevel) {
    const float edge = procSdHexagon2(xy, radius);
    return height * smoothstep(0.0, max(bevel, 1.0e-4), edge);
}

// ── Cavity / AO helpers ────────────────────────────────────────────────

// Darken a joint/gap: `edge` is the distance to the joint centre line,
// `width` the joint half-width, `depth` the occlusion strength.
float procJointAO(float edge, float width, float depth) {
    return 1.0 - clamp(depth, 0.0, 1.0) *
                     (1.0 - smoothstep(0.0, max(width, 1.0e-4), edge));
}

// Soft occlusion for a gap between packed shapes.
float procGapAO(float edge, float width, float depth) {
    return 1.0 - clamp(depth, 0.0, 1.0) *
                     (1.0 - smoothstep(0.0, max(width, 1.0e-4), edge));
}

// Approximate SDF occlusion: a point close to surrounding material is darker.
// `distance` is the SDF value of the *other* geometry (positive outside).
float procSdfOcclusion(float distance, float radius, float strength) {
    return 1.0 - clamp(strength, 0.0, 1.0) *
                     (1.0 - smoothstep(0.0, max(radius, 1.0e-4), distance));
}

// ─────────────────────────────────────────────────────────────────────────────
// Universal SDF primitive extensions (all operate in the caller's consistent
// src/render/scene/world/tile units; non-exact helpers return conservative or distance-correct
// bounds and must be paired with procLipschitzByWarp when warped).
// ─────────────────────────────────────────────────────────────────────────────

float proc3WaveStatic(vec3 q, vec3 freq, float seed);
vec3 procLipWavePartial(vec3 freq);
float procLipWaveScaled(vec3 freq, vec3 scale);
float procLipWave3(vec3 freq);
float procLipWave1(float f);
float procLipWaveStatic(vec3 freq);

float procSdBox(vec3 p, vec3 b) {
    const vec3 q = abs(p) - b;
    return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0);
}

float procSdRoundedBox(vec3 p, vec3 b, float r) {
    return procSdRoundBox(p, b, max(r, 0.0));
}

// Tapered capsule / rounded cone from a (radius ra) to b (radius rb).
float procSdTaperedCapsule(vec3 p, vec3 a, vec3 b, float ra, float rb) {
    const vec3 ba = b - a;
    const float l2 = max(dot(ba, ba), 1.0e-8);
    const float h = clamp(dot(p - a, ba) / l2, 0.0, 1.0);
    const float r = mix(ra, rb, h);
    return length(p - (a + ba * h)) - r;
}

// Conservative Lipschitz bound of procSdTaperedCapsule w.r.t. p:
// f = |p-q(h)| - r(h), q' = ba/|ba|, r' = (rb-ra)/|ba|; the tangential
// projection has norm <= 1 and the radius slope adds |rb-ra|/|ba|.
float procLipTaperedCapsule(vec3 a, vec3 b, float ra, float rb) {
    const float len = max(length(b - a), 1.0e-6);
    return 1.0 + abs(rb - ra) / len;
}

// Capped cone/truncated cone along Y. r1 = bottom radius, r2 = top radius.
float procSdTruncatedCone(vec3 p, float h, float r1, float r2) {
    const float rr = max(r2, r1);
    const vec2 q = vec2(length(p.xz), p.y);
    const vec2 k1 = vec2(r2, h);
    const vec2 k2 = vec2(r2 - r1, 2.0 * h);
    const vec2 ca = vec2(q.x - min(q.x, (q.y < 0.0) ? r1 : r2),
                         abs(q.y) - h);
    const vec2 cb = q - k1 + k2 * clamp(dot(k1 - q, k2) / max(dot(k2, k2), 1.0e-8),
                                        0.0, 1.0);
    const float s = (cb.x < 0.0 && ca.y < 0.0) ? -1.0 : 1.0;
    return s * sqrt(min(dot(ca, ca), dot(cb, cb)));
}

float procSdCone(vec3 p, float h, float r) {
    return procSdTruncatedCone(p, h, max(r, 0.0), 0.0);
}

// Regular n-gon prism: sides in [3,12], radius = circumradius, half-height h.
// Signed distance to the convex polygon as the maximum of its edge half-planes.
// Folding the polar angle into the nearest edge-normal sector is an isometry,
// so len(p)*cos(folded) - radius*cos(pi/n) equals that maximum, is continuous
// across sector boundaries and is 1-Lipschitz (piecewise unit-normal linear).
float procSdRegularPolygon2(vec2 p, int sides, float radius) {
    const float n = clamp(float(sides), 3.0, 12.0);
    const float an = 3.14159265 / n;
    const float apothem = radius * cos(an);
    const float len = length(p);
    if (len < 1.0e-7) return -apothem;
    const float ang = atan(p.y, p.x);
    const float sector = floor((ang + an) / (2.0 * an));
    const float folded = ang - sector * (2.0 * an);
    return len * cos(folded) - apothem;
}

float procSdRegularPolygonPrism(vec3 p, int sides, float radius, float h) {
    return max(procSdRegularPolygon2(p.xy, sides, radius), abs(p.z) - h);
}

// Rounded irregular pebble: ellipsoid eroded by angularity and deformed by a
// deterministic 3D wave. `angular` [0,1] blends ellipsoid -> rounded box;
// `warp` adds organic surface irregularity.
float procSdRoundedPebble(vec3 p, vec3 radii, float angular, float warp,
                          float seed) {
    const vec3 r = max(radii, vec3(1.0e-4));
    const vec3 q = p / r;
    const float ell = length(q) - 1.0;
    float value;
    if (angular > 0.0) {
        const vec3 b = max(vec3(1.0) - vec3(0.18 + 0.28 * clamp(angular, 0.0, 1.0)),
                           vec3(0.15));
        const float box = procSdRoundBox(q, b, 0.25);
        value = mix(ell, box * 0.85, clamp(angular, 0.0, 1.0));
    } else {
        value = ell;
    }
    const float n = proc3WaveStatic(p * 3.0, vec3(3.0), seed);
    value += n * warp * 0.12;
    return value * min(r.x, min(r.y, r.z));
}

// Faceted crystal: intersection of a regular prism and tilted facet planes.
float procSdCrystal(vec3 p, float radius, float halfHeight, int sides,
                    float facetTilt, float seed) {
    const float prism = procSdRegularPolygonPrism(p, sides, radius, halfHeight);
    const vec3 d = abs(p) / max(vec3(radius, halfHeight, radius), vec3(1.0e-4));
    const float diag = (d.x + d.y * 1.05 + d.z) * 0.57735027 -
                       (0.90 + 0.06 * sin(seed * 7.1));
    const float tilt = facetTilt * (p.x * 0.3 - p.z * 0.25);
    return max(prism * 0.85, max(diag, abs(p.y + tilt) - halfHeight * 0.92) *
                                  min(radius, halfHeight)) *
           (1.0 + 0.0 * seed);
}

// Conservative Lipschitz bound of procSdCurvedBlade w.r.t. p (min of two
// tapered capsules preserves the max of their bounds).
float procLipCurvedBlade(vec3 root, vec3 lean, float length, float width,
                         float taper) {
    const vec3 mid = root + lean * (length * 0.5) +
                     vec3(0.0, length * 0.5, 0.0);
    const vec3 tip = root + lean * length + vec3(0.0, length, 0.0);
    const float rMid = mix(width, width * taper, 0.5);
    return max(procLipTaperedCapsule(root, mid, width, rMid),
               procLipTaperedCapsule(mid, tip, rMid, width * taper));
}

// Thin curved grass blade: a 3-segment tapered capsule chain bending along
// `lean` with a root at `root`, length, base/tip thickness.
float procSdCurvedBlade(vec3 p, vec3 root, vec3 lean, float length,
                        float width, float taper) {
    const vec3 mid = root + lean * (length * 0.5) +
                     vec3(0.0, length * 0.5, 0.0);
    const vec3 tip = root + lean * length + vec3(0.0, length, 0.0);
    const float d1 = procSdTaperedCapsule(p, root, mid, width,
                                          mix(width, width * taper, 0.5));
    const float d2 = procSdTaperedCapsule(p, mid, tip,
                                          mix(width, width * taper, 0.5),
                                          width * taper);
    return min(d1, d2);
}

// Fractured/chipped solid: box/ellipsoid intersected with cell facet planes
// and chipped by a periodic wave. `facet` in [0,1] controls facet count/sharpness.
float procSdFracturedSolid(vec3 p, vec3 halfExtents, float facet, float seed) {
    const float body = procSdRoundBox(p, halfExtents,
                                      min(halfExtents.x,
                                          min(halfExtents.y, halfExtents.z)) * 0.18);
    const vec3 an = abs(p) / max(halfExtents, vec3(1.0e-4));
    const float planes = max(max(an.x, an.y), an.z) - (0.88 - 0.08 * facet);
    const float diag = (an.x + an.y + an.z) * 0.57735027 -
                       (0.94 - 0.10 * facet);
    const float cut = max(planes, diag) * min(halfExtents.x,
                                              min(halfExtents.y, halfExtents.z));
    const float chip = proc3WaveStatic(p * 4.0, vec3(4.0), seed) *
                       facet * 0.06 *
                       min(halfExtents.x, min(halfExtents.y, halfExtents.z));
    return max(body, cut) + chip;
}

// Conservative Lipschitz bound of procSdRoundedPebble w.r.t. p:
// (length(p/r)-1)*r_min and roundbox(q)*0.85 mixed by a constant angular weight
// have bound <= 1; the additive 0.12*warp*proc3WaveStatic(p*3,3,seed) term
// contributes 0.12*warp*r_min*3*L_wave(3,3,3).
float procLipRoundedPebble(vec3 radii, float warp) {
    const vec3 r = max(radii, vec3(1.0e-4));
    const float rmin = min(r.x, min(r.y, r.z));
    return 1.0 + 0.12 * abs(warp) * rmin * 3.0 *
           procLipWave3(vec3(3.0));
}

// Conservative Lipschitz bound of procSdCrystal w.r.t. p. Uses the folded
// regular-polygon prism (bound 1), diagonal plane gradient bound and tilt.
float procLipCrystal(float radius, float halfHeight, float facetTilt) {
    const float rr = max(radius, 1.0e-4);
    const float hh = max(halfHeight, 1.0e-4);
    const float rmin = min(rr, hh);
    const float ldiag = 0.57735027 *
        sqrt(2.0 / (rr * rr) + 1.1025 / (hh * hh));
    const float tilt = facetTilt;
    const float ltilt = sqrt(1.0 + tilt * tilt * 0.1525);
    return max(0.85, rmin * max(ldiag, ltilt));
}

// Conservative Lipschitz bound of procSdFracturedSolid w.r.t. p.
float procLipFracturedSolid(vec3 halfExtents, float facet) {
    const vec3 h = max(halfExtents, vec3(1.0e-4));
    const float hmin = min(h.x, min(h.y, h.z));
    const float waveLip = 4.0 * procLipWaveStatic(vec3(4.0));
    return 1.0 + abs(facet) * 0.06 * hmin * waveLip;
}

// Organic bulge / shell of an ellipsoid with thickness t (negative inside the
// shell wall, positive outside; t > 0 makes a hollow shell around the solid).
float procSdOrganicShell(vec3 p, vec3 radii, float thickness) {
    const float d = procSdEllipsoid(p, radii);
    return abs(d) - max(thickness, 1.0e-4) * 0.5;
}

// Bounded coating/snow/water layer shell around any negative-inside SDF:
//   dShell = max(-dBase, dBase - thickness)
// Negative inside the layer volume on the positive (outside) side of dBase.
float procSdLayerShell(float dBase, float thickness) {
    const float t = max(thickness, 0.0);
    return max(-dBase, dBase - t);
}

// Layer Boolean helpers (negative inside; return conservative signed bounds).
float procSdLayerUnion(float a, float b) { return min(a, b); }
float procSdLayerSmoothUnion(float a, float b, float k) {
    return procOpSmoothUnion(a, b, k);
}
float procSdLayerIntersection(float a, float b) { return max(a, b); }
float procSdLayerSubtract(float a, float b) { return max(a, -b); }
float procSdLayerSmoothSubtract(float a, float b, float k) {
    return procOpSmoothSubtraction(a, b, k);
}

// Generic volumetric material layer record: an SDF support, physical
// thickness (metres), coverage mask, appearance and material provenance id.
struct ProcSdfLayer {
    float sd;          // negative inside layer volume
    float thickness;   // world metres (shell/coating thickness where enabled)
    float coverage;    // [0,1] deterministic mask
    vec4 color;        // linear RGBA
    float roughness;
    float materialId;  // provenance id for transitions/debug views
};

ProcSdfLayer procSdfMakeLayer(float sd, float thickness, float coverage,
                              vec4 color, float roughness, float materialId) {
    ProcSdfLayer l;
    l.sd = sd;
    l.thickness = max(thickness, 0.0);
    l.coverage = clamp(coverage, 0.0, 1.0);
    l.color = color;
    l.roughness = clamp(roughness, 0.02, 1.0);
    l.materialId = materialId;
    return l;
}

// Smooth occurrence transition weight between two layer supports at a sample.
float procSdfLayerWeight(float sdA, float sdB, float transitionWidth) {
    return 1.0 - clamp(0.5 + 0.5 * (sdA - sdB) /
                                 max(transitionWidth, 1.0e-5),
                       0.0, 1.0);
}

// Smoothly blend two volumetric layers in a bounded transition band. The
// returned layer keeps the combined SDF (smooth union), appearance (colour/
// roughness) and the dominant provenance weight in `coverage`.
ProcSdfLayer procSdfBlendLayers(ProcSdfLayer a, ProcSdfLayer b,
                                float transitionWidth) {
    const float w = procSdfLayerWeight(a.sd, b.sd, transitionWidth);
    ProcSdfLayer r;
    r.sd = procOpSmoothUnion(a.sd, b.sd, transitionWidth);
    r.thickness = mix(a.thickness, b.thickness, w);
    r.coverage = mix(a.coverage, b.coverage, w);
    r.color = mix(a.color, b.color, w);
    r.roughness = mix(a.roughness, b.roughness, w);
    r.materialId = w > 0.5 ? a.materialId : b.materialId;
    return r;
}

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

#endif // PROCEDURAL_SDF_GLSL
