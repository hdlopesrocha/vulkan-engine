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

float procSdfHash3(vec3 cell, float seed) {
    const uvec3 offset = uvec3(1u << 20u);
    const uvec3 c = uvec3(ivec3(cell) + ivec3(1 << 20)) ^ procSdfSeedVector(seed);
    return float(procSdfHashU(c + offset)) * (1.0 / 4294967295.0);
}

const vec3 kProcSdfGradients[12] = vec3[12](
    vec3(1.0, 1.0, 0.0), vec3(-1.0, 1.0, 0.0),
    vec3(1.0, -1.0, 0.0), vec3(-1.0, -1.0, 0.0),
    vec3(1.0, 0.0, 1.0), vec3(-1.0, 0.0, 1.0),
    vec3(1.0, 0.0, -1.0), vec3(-1.0, 0.0, -1.0),
    vec3(0.0, 1.0, 1.0), vec3(0.0, -1.0, 1.0),
    vec3(0.0, 1.0, -1.0), vec3(0.0, -1.0, -1.0));

vec3 procSdfGradient3(vec3 cell, float seed) {
    const uvec3 offset = uvec3(1u << 20u);
    const uvec3 c = uvec3(ivec3(cell) + ivec3(1 << 20)) ^ procSdfSeedVector(seed);
    return kProcSdfGradients[procSdfHashU(c + offset) % 12u];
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

    const float n000 = dot(procSdfGradient3(vec3(i0.x, i0.y, i0.z), seed), f);
    const float n100 = dot(procSdfGradient3(vec3(i1.x, i0.y, i0.z), seed),
                           f - vec3(1.0, 0.0, 0.0));
    const float n010 = dot(procSdfGradient3(vec3(i0.x, i1.y, i0.z), seed),
                           f - vec3(0.0, 1.0, 0.0));
    const float n110 = dot(procSdfGradient3(vec3(i1.x, i1.y, i0.z), seed),
                           f - vec3(1.0, 1.0, 0.0));
    const float n001 = dot(procSdfGradient3(vec3(i0.x, i0.y, i1.z), seed),
                           f - vec3(0.0, 0.0, 1.0));
    const float n101 = dot(procSdfGradient3(vec3(i1.x, i0.y, i1.z), seed),
                           f - vec3(1.0, 0.0, 1.0));
    const float n011 = dot(procSdfGradient3(vec3(i0.x, i1.y, i1.z), seed),
                           f - vec3(0.0, 1.0, 1.0));
    const float n111 = dot(procSdfGradient3(vec3(i1.x, i1.y, i1.z), seed),
                           f - vec3(1.0, 1.0, 1.0));

    const float nx00 = mix(n000, n100, u.x);
    const float nx10 = mix(n010, n110, u.x);
    const float nx01 = mix(n001, n101, u.x);
    const float nx11 = mix(n011, n111, u.x);
    const float nxy0 = mix(nx00, nx10, u.y);
    const float nxy1 = mix(nx01, nx11, u.y);
    // Unit 3D gradients span roughly [-0.87, 0.87]; normalize to [-1, 1].
    return clamp(mix(nxy0, nxy1, u.z) * 1.1547005, -1.0, 1.0);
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
    for (int k = -1; k <= 1; ++k) {
        for (int j = -1; j <= 1; ++j) {
            for (int i = -1; i <= 1; ++i) {
                const vec3 cell = base + vec3(float(i), float(j), float(k));
                const vec3 wrapped = mod(cell, per);
                const vec3 h = vec3(
                    procSdfHash3(wrapped + vec3(11.7, 3.3, 7.1), seed),
                    procSdfHash3(wrapped + vec3(5.1, 19.4, 2.9), seed + 7.0),
                    procSdfHash3(wrapped + vec3(2.3, 8.8, 13.7), seed + 13.0));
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

float procSdEllipsoid(vec3 p, vec3 r) {
    const float k0 = length(p / r);
    const float k1 = length(p / (r * r));
    return k0 * (k0 - 1.0) / max(k1, 1.0e-6);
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

#endif // PROCEDURAL_SDF_GLSL
