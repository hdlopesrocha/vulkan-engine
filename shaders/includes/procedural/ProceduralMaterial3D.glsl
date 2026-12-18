#ifndef PROCEDURAL_MATERIAL_3D_GLSL
#define PROCEDURAL_MATERIAL_3D_GLSL

// ─────────────────────────────────────────────────────────────────────────────
// True 3D SDF composite procedural material evaluator.
//
// Every procedural material is a volumetric signed-distance composition of
// four components (primary solid, secondary solid, joint/crevice void and
// accent growth) placed on integer-periodic 3D lattices. Materials choose a
// composition technique through componentB.z:
//   0 Union         — distinct SDF solids are unioned (particles, bricks,
//                     blades, plates) with per-component colours/materials;
//   1 Intersection  — a structural slab/body is intersected with a cutter or
//                     motif field (cut tiles, barrel roof tiles, crystals);
//   2 SurfaceShift  — a single continuous surface is shifted by a signed
//                     height field (plasters, sand ripples, brushed metal).
// Wet profiles additionally build a water film/puddle field (surfaceA.w):
// shallow depressions and joints fill with water, adding a real water SDF to
// the CSG volume and a reflective, smooth, darkened water response in shading.
//
// The same pure evaluator is used:
//   * by the octree raymarcher to displace the surface field F = base - h(p)
//     and compute the displaced hit normal;
//   * by the solid/water shading path for world-space albedo, roughness, AO,
//     reflection (water) and component weights (procEvaluateMaterial3D);
//   * by the procedural generator compute shader, which bakes a representative
//     z=0.5 slice into the legacy five texture arrays as preview/fallback.
//
// `q` is the world-space tile coordinate: q = worldPos * worldUVScale, so one
// unit of q is one texture-array tile and all families wrap exactly at integer
// tile boundaries. Component percentages live in p.componentA and select the
// local component weights; p.componentB.y is the physical relief depth.
//
// Pure GLSL 460: no descriptor bindings, no UBO, no image samplers. The caller
// supplies the ProceduralTextureParamsGpu record (by value).
// ─────────────────────────────────────────────────────────────────────────────

#include "../../types/ProceduralTextureParamsGpu.glsl"
#include "ProceduralSdf.glsl"

const int PROC3_TECH_UNION = 0;
const int PROC3_TECH_INTERSECTION = 1;
const int PROC3_TECH_SURFACE_SHIFT = 2;

struct Proc3Cell {
    vec3 local;    // cell-local position in [-0.5, 0.5]^3
    vec3 cell;     // wrapped cell index
    float hash;    // per-cell hash [0,1]
    float hash2;   // secondary hash [0,1]
    float edge;    // distance to nearest cell face [0, 0.5]
};

#ifdef OCTREE_PROCEDURAL_GEOMETRY_ONLY
// Trace/march variants only consume the structural solid/accent SDF and a few
// geometry helpers; keeping the record small shrinks the procedural trace
// SPIR-V module without changing the rendered geometry.
struct Proc3Fields {
    float sdSolid;     // combined structural SDF: negative inside solids
    float sdAccent;    // accent blob SDF: negative inside the accent component
    float macro;       // low-frequency 3D noise [-1,1]
    float accentBias;  // family bias favouring accent growth in crevices
};
#else
struct Proc3Fields {
    float sdSolid;     // combined structural SDF: negative inside solids
    float sdAccent;    // accent blob SDF: negative inside the accent component
    float sdWater;     // water film/puddle SDF: negative inside water
    float accentMask;  // accent coverage [0,1] (shading only)
    float gapEstimate; // structural joint/crevice mask [0,1] (shading only)
    float bump;        // additional SDF feature relief [0,1]
    float cellHash;    // representative per-cell hash [0,1]
    float macro;       // low-frequency 3D noise [-1,1]
    float accentBias;  // family bias favouring accent growth in crevices
    float secondaryMix;// geometric secondary-component mask [0,1] (shading only)
    float jointMask;   // resolved joint/soil/crack mask [0,1] (shading only)
    float strata;      // band/layer selector [0,1] (shading only)
    float motif;       // geometric colour pattern mask [0,1] (shading only)
    float waterMask;   // standing water/puddle coverage [0,1] (shading only)
    float wetMask;     // thin wet film coverage [0,1] (shading only)
};
#endif

struct Proc3Sample {
    float height;          // canonical 0..1 height (slice bake / debug)
    float relief;          // signed field in [-1,1], positive = outward
    vec3 albedo;           // linear RGB
    float roughness;       // [0.02, 1]
    float metallic;        // [0,1] metallic response
    float ao;              // [0,1], 1 = open
    float primaryWeight;   // resolved component weights
    float secondaryWeight;
    float jointWeight;
    float accentWeight;
    float water;           // resolved water film/puddle response [0,1]
    float wet;             // thin wetness sheen [0,1]
};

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

// Integer-periodic 3D cell lattice. `bond`: 0 regular, 1 alternating X/Z row
// offset (3D interleaved running bond: every odd Y layer shifts both X and Z
// by half a brick, so every junction is covered by a full brick on the next
// layer and all four vertical faces read as running bond), 2 1/3 row offset
// in X. Cell indices wrap exactly at the tile boundary, so both geometry and
// hashes tile seamlessly.
Proc3Cell proc3Cell(vec3 q, vec3 counts, int bond, float seed) {
    vec3 cnt = max(floor(counts + 0.5), vec3(1.0));
    vec3 scaled = q * cnt;
    if (bond == 1) {
        float row = mod(floor(scaled.y), cnt.y);
        float stagger = mod(row, 2.0) * 0.5;
        scaled.x += stagger;
        scaled.z += stagger;
    } else if (bond == 2) {
        float row = mod(floor(scaled.y), cnt.y);
        scaled.x += mod(row, 3.0) / 3.0;
    }
    vec3 cellFloor = floor(scaled);
    vec3 local = fract(scaled) - 0.5;
    vec3 wrapped = mod(cellFloor, cnt);
    Proc3Cell c;
    c.local = local;
    c.cell = wrapped;
    c.hash = procSdfHash3(wrapped + vec3(3.1, 7.7, 11.3), seed);
    c.hash2 = procSdfHash3(wrapped + vec3(17.3, 5.1, 23.9), seed + 19.0);
    vec3 edge = 0.5 - abs(local);
    c.edge = min(min(edge.x, edge.y), edge.z);
    return c;
}

float proc3Count(float x) { return max(floor(x + 0.5), 1.0); }

// The integer cell lattice used by the geometry (SDF) evaluation of a profile.
// Mirrors every proc3Cell() call that feeds f.sdSolid/f.sdAccent: counts,
// bond shift (0 regular, 1 alternating X/Z row offset, 2 1/3 X offset,
// 3 half-row X), constant pre-scale offset, and whether the cell coordinate
// uses the warped coordinate wq or unwarped q (concrete pores). Returns false
// for recipes whose geometry is purely continuous (no cell hash/local jump).
bool proc3CellLattice(const ProceduralTextureParamsGpu p, out vec3 counts,
                      out int bond, out vec3 offset, out bool useWarp) {
    const int flags = int(p.cellParams.w + 0.5);
    counts = max(floor(p.cellParams.xyz + 0.5), vec3(1.0));
    bond = flags & 3;
    useWarp = (flags & 4) != 0;
    offset = p.cellOffset.xyz;
    return (flags & 8) != 0;
}

// Conservative world-ray step bound to the next discontinuity plane of the
// material cell lattice ("0" on a face). The material field is smooth inside
// each actual proc3Cell cell with the declared Lipschitz bound and jumps only
// at cell faces (local/hash changes). We evaluate the actual warped cell
// coordinate c = (wq(q) + offset) * counts (+ bond stagger) and bound its
// speed along the world ray per axis by
// |dc_i/dt| <= counts_i*(|dq_i| + 2*pi*amount*(|dq_j|+|dq_k|)),
// where dq is the tile-space rate and proc3Warp contributes sin(4*pi*(q_j+q_k))
// with amplitude 0.5*amount. When the axial term dominates the off-diagonal
// warp derivative, the coordinate's direction is guaranteed and only the next
// face in the direction of travel can be crossed; otherwise the nearest face
// in either direction bounds the crossing time. Taking the minimum over axes is
// conservative; on a face the distance is zero and the march nudges across and
// compares signs on the far side.
// Scalar-field form used directly by table-backed callers (the Lab table
// records live in the studio SSBO; passing a 288-byte profile by value would
// copy it on every march step).
float proc3CellBoundaryDistanceFields(vec3 cnt, int flags, vec3 offset,
                                      float warpShape, uint headerSeed,
                                      const vec3 q, const vec3 dq) {
    if ((flags & 8) == 0) return 1.0e30;
    const int bond = flags & 3;
    const bool useWarp = (flags & 4) != 0;
    cnt = max(floor(cnt + 0.5), vec3(1.0));
    const float amount = useWarp ? clamp(warpShape, 0.0, 2.0) * 0.02 : 0.0;
    vec3 base = q;
    if (useWarp && amount > 1.0e-4)
        base = proc3Warp(q, amount, float(headerSeed % 100000u) + 13.0);
    vec3 c = (base + offset) * cnt;
    if (bond == 1) {
        const float row = mod(floor(c.y), cnt.y);
        const float st = mod(row, 2.0) * 0.5;
        c.x += st; c.z += st;
    } else if (bond == 2) {
        const float row = mod(floor(c.y), cnt.y);
        c.x += mod(row, 3.0) / 3.0;
    } else if (bond == 3) {
        const float row = mod(floor(c.y), cnt.y);
        c.x += mod(row, 2.0) * 0.5;
    }
    const vec3 dqAbs = abs(dq);
    if (!(max(dqAbs.x, max(dqAbs.y, dqAbs.z)) > 1.0e-12)) return 1.0e30;
    const vec3 fr = fract(c);
    const vec3 faceEither = min(fr, 1.0 - fr);
    if (faceEither.x < 1.0e-6 || faceEither.y < 1.0e-6 ||
        faceEither.z < 1.0e-6) return 0.0;
    // The off-diagonal warp derivatives are bounded per axis by
    // 2*pi*amount*(|dq_j| + |dq_k|) (proc3Warp uses sin(4*pi*(q_j+q_k)) with
    // amplitude 0.5*amount). Per-axis velocity bounds keep a ray that is
    // nearly parallel to a cell plane from being clamped to that plane's tiny
    // distance forever. When the axial term dominates, the coordinate's
    // direction is guaranteed, so only the next face in the direction of
    // travel can be crossed; otherwise fall back to the nearer of both faces.
    const float warpRate = 6.28318530718 * amount;
    const vec3 warpOther = vec3(dqAbs.y + dqAbs.z, dqAbs.z + dqAbs.x,
                                dqAbs.x + dqAbs.y);
    const vec3 vel = cnt * (dqAbs + warpRate * warpOther);
    const vec3 known = step(warpRate * warpOther + 1.0e-12, dqAbs);
    const vec3 faceForward = vec3(
        dq.x > 0.0 ? 1.0 - fr.x : fr.x,
        dq.y > 0.0 ? 1.0 - fr.y : fr.y,
        dq.z > 0.0 ? 1.0 - fr.z : fr.z);
    const vec3 faceDist = mix(faceEither, faceForward, known);
    const vec3 t = faceDist / max(vel, vec3(1.0e-9));
    return max(min(t.x, min(t.y, t.z)), 0.0);
}

float proc3CellBoundaryDistance(const ProceduralTextureParamsGpu p,
                                const vec3 q, const vec3 dq) {
    return proc3CellBoundaryDistanceFields(
        p.cellParams.xyz, int(p.cellParams.w + 0.5f), p.cellOffset.xyz,
        p.shapeB.y, p.header.w, q, dq);
}

// Accent component: 3D wave threshold calibrated by the accent percentage and
// biased toward crevices. Returns both a binary-ish mask and a normalized
// signed field so the accent blobs participate in the geometric relief.
struct Proc3Accent {
    float mask;
    float sd;
};

Proc3Accent proc3BuildAccent(const ProceduralTextureParamsGpu p, vec3 q,
                             float sdSolid, float seed, float bias) {
    vec4 pct = proc3NormalizedPct(p);
    float target = clamp(pct.w * (0.45 + 0.9 * clamp(p.colorD.a, 0.0, 1.5)),
                         0.0, 1.0);
    float freq = max(2.0, floor(clamp(p.extraA.x * 2.0 + 2.0, 2.0, 8.0) + 0.5));
    float n = proc3Wave1(q, freq, seed + 91.0);
    // Wide crevice mask: the geometric accent SDF must remain Lipschitz; the
    // narrow shading joint mask below still controls colour bleed. The slope
    // of smoothstep(-0.12,0.23, .) is bounded by 1.5/0.35 = 4.286.
    float creviceMask = smoothstep(-0.12, 0.23, sdSolid);
    float creviceBias = (0.12 + 0.55 * clamp(p.shapeC.w, 0.0, 1.0) + bias) *
                        creviceMask;
    float threshold = 0.58 - 1.25 * sqrt(target);
    float val = n + creviceBias - threshold;
    Proc3Accent a;
    a.mask = 0.0;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    // The coverage mask is a shading-only output; the geometry-only field
    // still needs the signed height `sd` (and its zero set) from `val`.
    a.mask = clamp(smoothstep(-0.015, 0.075, val) *
                       smoothstep(0.0, 0.012, pct.w),
                   0.0, 1.0);
#endif
    a.sd = -val * 0.30;
    return a;
}

// Water component: wet profiles fill recessed joints/cracks and shallow
// depressions with a reflective water film. Geometry-only variants need the
// water SDF (negative in water) for real puddle CSG; the mask/film outputs are
// shading-only.
struct Proc3Water {
    float sd;
    float mask;
    float film;
};

Proc3Water proc3BuildWater(const ProceduralTextureParamsGpu p, vec3 q,
                           float sdSolid, float gapMask, float seed) {
    Proc3Water w;
    w.sd = 1.0;
    w.mask = 0.0;
    w.film = 0.0;
    float wet = clamp(p.surfaceA.w, 0.0, 1.0);
    if (wet <= 0.04) return w;
    int fam = int(p.header.y + 0.5);
    // Natural porous/ground materials hold standing puddles; glazed/metal/
    // crystal/organic surfaces only keep a thin wet film/sheen (no puddles).
    float porous = (fam <= 5 || fam == 8 || fam == 9) ? 1.0 : 0.0;
    float basin = proc3Wave1(q, max(2.0, floor(p.extraA.x + 0.5)), seed + 71.0) *
                      0.55 +
                  proc3Wave(q, vec3(3.0, 2.0, 2.0), seed + 73.0) * 0.45;
    float recess = clamp(0.55 + 0.55 * gapMask +
                             0.25 * smoothstep(-0.06, 0.10, sdSolid),
                         0.0, 1.0);
    float threshold = 0.66 - 0.60 * wet;
    float pool = smoothstep(threshold, threshold + 0.16,
                            basin * 0.72 + recess * 0.46 - 0.10);
    w.mask = clamp(pool * smoothstep(0.34, 0.80, wet) * porous, 0.0, 1.0);
    w.film = clamp(smoothstep(0.04, 0.55, wet) * (0.52 + 0.48 * recess),
                   0.0, 1.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    w.mask *= smoothstep(0.0, 0.08, 0.5 + 0.5 * basin);
#endif
    // Shallow filled gaps: sdSolid is negative inside solids and positive in
    // joints/gaps, so sdSolid - depth < 0 fills joints up to `depth`; the max
    // gate keeps water local to puddle basins (positive = no water).
    float depth = 0.045 + 0.11 * wet;
    w.sd = max(sdSolid - depth, 0.26 - w.mask * 0.64);
    return w;
}

Proc3Cell proc3CellFor(const ProceduralTextureParamsGpu p, vec3 q, int family,
                       float rows, float aspect, float jw, float seed) {
    // Kept as a small helper for the dominant lattice families; individual
    // family recipes call proc3Cell directly when they need custom counts.
    float cellY = max(2.0, rows);
    float cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
    float cellZ = max(2.0, floor(cellY * 0.55 + 0.5));
    int bond = 0;
    if (family == 6 || family == 7 || family == 10) {
        bond = 1;
        if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
    }
    return proc3Cell(q, vec3(cellX, cellY, cellZ), bond, seed);
}

// ── Family recipes ───────────────────────────────────────────────────────
// Each family turns the profile into a 3D SDF composition. Shared final
// assembly below handles component percentages, colours, roughness and AO.

// Per-cell imperfect block/SDF helper for masonry bricks and tile slabs.
// Shrinks the half extents, shifts the unit inside the existing mortar
// allowance and carves one or two deterministic corner chips with conservative
// sphere cuts. The rounded-box and sphere fields are both 2-Lipschitz in the
// cell-local frame (2x scaled primitives); max() preserves the maximum bound,
// so the existing 2*C recipe bound in ProceduralSdfBounds remains valid. The
// shifted local coordinates are returned for motif/pattern alignment.
float proc3ImperfectBlock(vec3 local, vec3 halfExtent, float bevelR,
                          float hash1, float hash2, float jointWidth,
                          float erosion, out vec3 outLocal) {
    vec3 hs = vec3(hash1, hash2, fract(hash1 * 5.17 + hash2 * 3.31));
    vec3 hb = max(halfExtent * (vec3(0.93) + 0.07 * hs), vec3(0.02));
    vec3 margin = max(vec3(0.47) - (hb + vec3(bevelR)), vec3(0.0));
    vec3 shiftLimit = max(margin - vec3(min(jointWidth * 0.25, 0.015)),
                          vec3(0.0));
    vec3 shift = (vec3(fract(hash1 * 3.7 + 0.13), hash2, hs.z) * 2.0 - 1.0)
                 * shiftLimit;
    vec3 l = local - shift;
    outLocal = l;
    float shape = procSdRoundBox(l, hb, bevelR) * 2.0;

    // Broken / chipped corners as true SDF cuts (not shading noise).
    vec3 cs = vec3(hash1 > 0.5 ? 1.0 : -1.0,
                   hash2 > 0.5 ? 1.0 : -1.0,
                   hs.z > 0.5 ? 1.0 : -1.0);
    vec3 corner = cs * (hb + vec3(bevelR) - vec3(0.012));
    float minHalf = min(hb.x, min(hb.y, hb.z));
    float chipR = (0.020 + 0.055 * hash2 + 0.045 * erosion) *
                  clamp(minHalf * 8.0, 0.25, 1.5);
    float chip = procSdSphere(l - corner, chipR) * 2.0;
    shape = max(shape, -chip);
    if (hash1 > 0.35) {
        vec3 corner2 = vec3(-cs.x, cs.y, -cs.z) *
                       (hb + vec3(bevelR) - vec3(0.012));
        float chip2 = procSdSphere(l - corner2, chipR * 0.68) * 2.0;
        shape = max(shape, -chip2);
    }
    return shape;
}

Proc3Fields proc3FamilyFields(const ProceduralTextureParamsGpu p, const vec3 q) {
    Proc3Fields f;
    float seed = float(p.header.w % 100000u);
    int fam = int(p.header.y + 0.5);
    int sub = int(p.header.z + 0.5);
    float rows = max(1.0, floor(p.shapeA.x + 0.5));
    float aspect = clamp(p.shapeA.y, 0.2, 4.0);
    float jw = clamp(p.shapeA.z, 0.005, 0.35);
    float bevel = clamp(p.shapeD.y, 0.0, 1.0) * 0.12 + 0.008;
    float erosion = clamp(p.shapeB.z, 0.0, 1.0);
    float warpAmp = clamp(p.shapeB.y, 0.0, 2.0) * 0.02;
    vec3 wq = proc3Warp(q, warpAmp, seed + 13.0);
    f.macro = proc3Wave1(wq, max(1.0, floor(p.extraA.x * 1.5 + 0.5)),
                         seed + 3.0);
    #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.cellHash = 0.5;
#endif
    #endif
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.bump = 0.0;
#endif
    f.accentBias = 0.0;
    f.sdSolid = 0.2;
    f.sdAccent = 1.0;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.sdWater = 1.0;
    f.accentMask = 0.0;
    f.gapEstimate = 0.0;
    f.secondaryMix = 0.0;
    f.strata = 0.0;
    f.motif = 0.0;
    f.waterMask = 0.0;
    f.wetMask = 0.0;
    f.jointMask = -1.0;
#endif
    float erg = erosion * 0.06;

    if (fam == 0) { // ── Ground / soil / leaf litter ──────────────────────
        float cells = max(2.0, rows * 0.75);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 5.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float body = proc3Wave1(wq, max(2.0, rows * 0.7), seed + 21.0);
        float soil = -(body * 0.50 + 0.08) + f.macro * erg;
        float fissure = 1.0 - smoothstep(0.0, jw * 0.45 + 0.012, c.edge);
        if (sub != 5) {
            soil += fissure * (0.06 + 0.16 * clamp(p.shapeC.z, 0.0, 1.0)) *
                    clamp(p.shapeA.w, 0.25, 1.5);
        }
        if (sub == 5) { // snow: wind crust surface shift (no embedded solids)
            float drift = proc3Wave1(wq, max(2.0, rows * 1.4), seed + 23.0);
            f.sdSolid = -(body * 0.30 + drift * 0.14 + 0.08) + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.5 + 0.5 * drift + 0.25 * c.hash, 0.0, 1.0);
            f.bump = max(0.0, drift) * 0.15;
            f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
#endif
        } else {
            vec3 off = vec3((c.hash - 0.5) * 0.22, (c.hash2 - 0.5) * 0.18,
                            (fract(c.hash * 7.3) - 0.5) * 0.22);
            float stone = 1.0;
            if (sub == 3) { // dead leaves: flattened rotated 3D leaf cards
                float ang = c.hash * 6.2831853;
                vec2 lr = vec2(cos(ang) * c.local.x - sin(ang) * c.local.y,
                               sin(ang) * c.local.x + cos(ang) * c.local.y);
                vec3 lp = vec3(lr, c.local.z) - off * vec3(0.8, 1.0, 1.0);
                stone = procSdEllipsoid(lp,
                           vec3(0.30 + 0.10 * c.hash, 0.055 + 0.03 * c.hash2,
                                0.18 + 0.08 * c.hash)) * 2.2;
                if (c.hash2 > 0.30) {
                    f.sdSolid = min(soil, stone - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = smoothstep(0.05, -0.04, stone);
                    f.bump = max(f.bump, clamp(-stone * 0.4, 0.0, 1.0) * 0.35);
#endif
                } else {
                    f.sdSolid = soil;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = clamp(0.35 + 0.35 * f.macro, 0.0, 1.0);
#endif
                }
            } else {
                vec3 pr = vec3(0.22 + 0.20 * c.hash,
                               0.75 * (0.22 + 0.20 * c.hash),
                               0.74 + 0.20 * c.hash2);
                float trigger = (sub == 4) ? 0.64 : (sub == 1 ? 0.48 : 0.38);
                if (sub == 6) trigger = 0.46;
                if (sub == 7) trigger = 0.55;
                stone = procSdEllipsoid(c.local - off, pr) * 2.2;
                if (c.hash2 > trigger) {
                    f.sdSolid = min(soil, stone - 0.03);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = smoothstep(0.05, -0.035, stone);
                    f.bump = max(f.bump, clamp(-stone * 0.4, 0.0, 1.0) * 0.30);
#endif
                } else {
                    f.sdSolid = soil;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = clamp(0.30 + 0.42 * c.hash +
                                           0.18 * f.macro, 0.0, 1.0);
#endif
                }
            }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
            f.jointMask = clamp(max(fissure * 0.75,
                                    smoothstep(-0.02, 0.05, f.sdSolid) * 0.5),
                                0.0, 1.0);
#endif
            if (sub == 3) f.accentBias = 0.10;
            if (sub == 4) f.accentBias = 0.08;
        }
    } else if (fam == 1) { // ── Grass (soil body + 3D blade capsules) ──────
        float cells = max(2.0, rows);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 7.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float soil = -(proc3Wave1(wq, max(2.0, rows * 0.5), seed + 23.0) *
                           0.42 + 0.10);
        float bh = (sub == 2) ? 0.34 : (sub == 3 ? 0.68 : (sub == 1 ? 0.44 : 0.54));
        float br = (sub == 2) ? 0.036 : (sub == 1 ? 0.040 : 0.030);
        vec3 root1 = vec3((c.hash - 0.5) * 0.34, -0.48,
                          (c.hash2 - 0.5) * 0.34);
        vec3 lean1 = vec3((c.hash - 0.5) * 0.42, 0.0, (c.hash2 - 0.5) * 0.42);
        float blade1 = procSdCurvedBlade(c.local, root1, lean1,
                                         bh + 0.18 * c.hash,
                                         br + 0.015 * c.hash2, 0.22) * 2.2;
        vec3 root2 = vec3((c.hash2 - 0.5) * 0.46, -0.48,
                          (c.hash - 0.5) * 0.42);
        vec3 lean2 = vec3(0.35 * (c.hash2 - 0.5) + 0.15, 0.0,
                          0.35 * (c.hash - 0.5) - 0.10);
        float blade2 = procSdCurvedBlade(c.local, root2, lean2,
                                         bh * 0.86 + 0.14 * c.hash2,
                                         br * 0.85, 0.20) * 2.2;
        float blade = procOpSmoothUnion(blade1, blade2, 0.03) - 0.014 * erosion;
        f.sdSolid = procOpSmoothUnion(soil, blade, 0.04);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(smoothstep(0.03, -0.03, blade1 - blade2) *
                                   (0.45 + 0.55 * c.hash2) +
                               0.22 * (0.5 + 0.5 * c.local.y),
                               0.0, 1.0);
        f.jointMask = clamp(smoothstep(-0.02, 0.12, blade), 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
        f.bump = max(0.0, c.local.y) * 0.18;
#endif
        if (sub == 1) f.accentBias = 0.12;
        if (sub == 4) f.accentBias = 0.16;
    } else if (fam == 2) { // ── Rock (strata body + chunks + fractures) ────
        float layers = sin((wq.y * max(2.0, floor(p.shapeD.x + 0.5)) +
                            f.macro * 0.35) * 6.2831853);
        float body = proc3Wave1(wq, max(2.0, rows * 0.7), seed + 27.0);
        float base = -(body * 0.55 + layers * 0.12 + 0.10) + f.macro * erg;
        float cells = max(1.5, rows * 0.55);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 9.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float crackW = jw * 0.45 + 0.02;
        float gap = 1.0 - smoothstep(0.0, crackW, c.edge);
        base += gap * (0.16 + 0.26 * clamp(p.shapeA.w, 0.0, 1.5));
        if (c.hash2 > 0.42) { // embedded mineral chunk / chipped boulder
            float r = 0.24 + 0.18 * c.hash;
            vec3 off = vec3(0.08 * (c.hash - 0.5), 0.10 * (c.hash2 - 0.5),
                            0.08 * (fract(c.hash * 5.3) - 0.5));
            float chunk = (c.hash > 0.76
                ? procSdRoundBox(c.local - off, vec3(r * 0.62),
                                 max(0.03, r * 0.22))
                : procSdEllipsoid(c.local - off,
                                  vec3(r, r * 0.78, r * 0.90))) * 2.0;
            f.sdSolid = min(base, chunk - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(0.05, -0.03, chunk);
            f.bump = max(f.bump, clamp(-chunk * 0.4, 0.0, 1.0) * 0.24);
#endif
        } else {
            f.sdSolid = base;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.45 + 0.35 * (0.5 + 0.5 * layers) +
                                   0.15 * c.hash, 0.0, 1.0);
#endif
        }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.strata = clamp(0.5 + 0.5 * layers, 0.0, 1.0);
        f.jointMask = clamp(max(smoothstep(-0.02, 0.05, f.sdSolid) * 0.6,
                                gap * (0.55 + 0.35 * p.shapeA.w)), 0.0, 1.0);
#endif
        if (sub == 7) f.accentBias = 0.36;
        if (sub == 8) f.accentBias = 0.06;
    } else if (fam == 3) { // ── Sand (ripples + coarse grains) ─────────────
        float cells = max(2.0, rows);
        float body = proc3Wave1(wq, max(2.0, rows * 0.5), seed + 29.0);
        float phase = (wq.x * rows + wq.y * rows * 0.22 +
                       wq.z * rows * 0.41 + body * 0.55) * 6.2831853;
        float ripple = sin(phase);
        float bodySd = -(ripple * 0.26 + body * 0.22 + 0.08) +
                       f.macro * erg;
        if (sub == 0 || sub == 1 || sub == 3) {
            f.sdSolid = bodySd;
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = clamp(0.5 + 0.5 * ripple, 0.0, 1.0);
            #endif
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.5 + 0.42 * ripple + 0.20 * f.macro,
                                   0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * ripple, 0.0, 1.0);
            f.bump = max(0.0, -bodySd) * 0.12;
#endif
        } else {
            Proc3Cell c = proc3Cell(wq, vec3(cells * 1.7), 0, seed + 11.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            if (sub == 2 || sub == 4 || c.hash2 > 0.78) {
                float r = 0.15 + 0.13 * c.hash;
                vec3 off = vec3(0.05 * (c.hash - 0.5), 0.04,
                                0.05 * (c.hash2 - 0.5));
                float peb = procSdEllipsoid(c.local - off,
                              vec3(r, r * 0.58, r * 0.85)) * 2.4;
                f.sdSolid = min(bodySd, peb - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = smoothstep(0.05, -0.03, peb);
                f.bump = max(f.bump, clamp(-peb * 0.4, 0.0, 1.0) * 0.30);
#endif
            } else {
                f.sdSolid = bodySd;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.5 + 0.35 * ripple +
                                       0.20 * f.macro, 0.0, 1.0);
#endif
            }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.strata = clamp(0.5 + 0.5 * ripple, 0.0, 1.0);
#endif
        }
    } else if (fam == 4) { // ── Mud (plates/stones + water-filled cracks) ─
        float cells = max(2.0, rows);
        if (sub == 0 || sub == 3 || sub == 4) {
            float body = proc3Wave1(wq, max(2.0, rows * 0.6), seed + 31.0);
            float det = proc3Wave1(wq, max(2.0, rows * 1.6), seed + 33.0);
            float h = -(body * 0.42 + det * 0.14 + 0.10) + f.macro * erg;
            if (sub == 0 || sub == 3) {
                Proc3Cell cc = proc3Cell(wq, vec3(max(2.0, cells * 0.8)),
                                         0, seed + 35.0);
                #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.cellHash = cc.hash;
                #endif
                float crack = 1.0 - smoothstep(0.0, jw * 0.35 + 0.012,
                                               cc.edge);
                h += crack * (0.07 + 0.16 * clamp(p.shapeC.z, 0.0, 1.0));
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.jointMask = clamp(crack * 0.85, 0.0, 1.0);
                f.bump = max(0.0, det) * 0.12;
#endif
            } else {
                #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.cellHash = clamp(0.5 + 0.5 * det, 0.0, 1.0);
                #endif
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.bump = max(0.0, body) * 0.10;
#endif
            }
            f.sdSolid = h;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.5 + 0.5 * proc3Wave1(
                wq, max(2.0, rows * 1.1), seed + 37.0), 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * det, 0.0, 1.0);
#endif
        } else {
            Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 13.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float body = proc3Wave1(wq, max(2.0, cells * 0.6), seed + 31.0);
            float br = clamp(bevel + jw * 0.35, 0.01, 0.16);
            float hb = 0.5 - jw * 0.65 - br;
            float plate = procSdRoundBox(c.local, vec3(hb), br) * 2.0 +
                          body * 0.12 + f.macro * erg;
            if (sub == 2) { // rocky mud: embedded stones with own colour
                float r = 0.18 + 0.14 * c.hash;
                vec3 off = vec3(0.06 * (c.hash - 0.5), 0.05,
                                0.05 * (c.hash2 - 0.5));
                float stone = procSdEllipsoid(c.local - off,
                                  vec3(r, r * 0.70, r)) * 2.2;
                if (c.hash2 > 0.45) {
                    f.sdSolid = min(plate, stone - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = smoothstep(0.05, -0.03, stone);
                    f.bump = max(f.bump, clamp(-stone * 0.4, 0.0, 1.0) * 0.28);
#endif
                } else {
                    f.sdSolid = plate;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = clamp(0.35 + 0.45 * c.hash, 0.0, 1.0);
#endif
                }
            } else {
                f.sdSolid = plate;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.35 + 0.45 * c.hash +
                                       0.15 * f.macro, 0.0, 1.0);
#endif
            }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.jointMask = clamp(smoothstep(hb * 2.0 - 0.10, hb * 2.0, c.edge),
                                0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
#endif
        }
        if (sub == 0 || sub == 4) f.accentBias = 0.10;
    } else if (fam == 5) { // ── Gravel: repeated pebble field + filler union
        float cells = max(2.0, rows);
        vec3 cnt = vec3(cells * max(1.0, aspect * 0.7), cells, cells);
        float angular = clamp(p.shapeD.y, 0.0, 1.0);
        float pebRadius = (sub == 2 || sub == 4) ? 0.29 : 0.38;
        vec3 flatten = (sub == 1)
            ? vec3(0.78, 0.55, 0.82)
            : vec3(0.86, 0.68, 0.82);
        // Universal bounded-neighbour repeated pebble SDF (3x3x3 candidate
        // search, deterministic wrapped hashes, world-anchored periodic).
        ProcPebbleField pf = procRepeatedPebble3(
            wq, cnt, pebRadius, 0.28, 0.24, flatten, angular, 0.22,
            seed + 15.0, int(p.qualityParams.w + 0.5));
        float pebA = pf.sd * 2.2;
        Proc3Cell c2 = proc3Cell(wq + vec3(0.37, 0.61, 0.19),
                                 cnt * 1.35, 0, seed + 17.0);
        // Secondary pebbles on a denser complementary lattice: a real union of
        // two different pebble SDFs with their own colours/materials.
        vec3 cb = (vec3(c2.hash, c2.hash2, fract(c2.hash * 5.1 + c2.hash2)) -
                   0.5) * 0.22;
        float rB = 0.18 + 0.09 * c2.hash2;
        float pebB = procSdEllipsoid(c2.local - cb,
                        vec3(rB, rB * 0.70, rB * 0.86)) * 2.2;
        f.sdSolid = procOpSmoothUnion(pebA, pebB, 0.025) + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = smoothstep(0.05, -0.03, pebB - pebA);
        if (pebB > pebA) f.secondaryMix *= 0.55;
        f.cellHash = (pebB < pebA) ? c2.hash : pf.hash;
        f.bump = max(clamp(-f.sdSolid * 0.35, 0.0, 1.0) * 0.30, 0.0);
        f.strata = clamp(0.5 + 0.5 * c2.hash, 0.0, 1.0);
#endif
    } else if (fam == 6) { // ── Masonry (blocks + mortar + pattern) ────────
        float cellY = max(2.0, rows);
        float cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
        // Bricks are square in plan: world X and Z cell counts match.
        float cellZ = cellX;
        int bond = 1;
        if (sub == 4 || sub == 5 || sub == 6) {
            cellX = max(2.0, rows); cellY = max(2.0, rows);
            cellZ = max(2.0, rows); bond = 0;
        } else if (sub == 1 || sub == 2) {
            // Herringbone / basket-weave: square cells with paired bricks
            // alternating orientation per 2x2 block (interlocking lattice).
            cellX = max(2.0, rows); cellY = max(2.0, rows);
            cellZ = max(2.0, rows); bond = 0;
            if (mod(cellX, 2.0) > 0.5) cellX += 1.0;
            if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
            if (mod(cellZ, 2.0) > 0.5) cellZ += 1.0;
        } else if (sub == 3) {
            bond = 0;
        } else if (sub == 8) {
            // Portuguese wave paving: small mosaic tesserae with a wave motif.
            float cc = max(4.0, floor(rows + 0.5));
            if (mod(cc, 2.0) > 0.5) cc += 1.0;
            Proc3Cell m = proc3Cell(wq, vec3(cc), 0, seed + 17.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = m.hash;
            #endif
            float br = clamp(bevel * 0.5, 0.01, 0.06);
            f.sdSolid = procSdRoundBox(m.local, vec3(0.5 - jw * 0.5 - br),
                                       br) * 2.0 + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            float wave = sin((q.x * 1.5 + q.z * 0.5 + 0.25) * 6.2831853);
            float band = smoothstep(-0.18, 0.18, wave);
            float parity = mod(m.cell.x + m.cell.z, 2.0);
            f.motif = clamp(band * 0.62 + parity * 0.38, 0.0, 1.0);
            f.secondaryMix = clamp(0.25 + 0.55 * f.motif, 0.0, 1.0);
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.9,
                                                 m.edge), 0.0, 1.0);
            f.strata = band;
#endif
            cellY = 0.0; // consumed by the mosaic branch
        } else if (sub == 10) {
            cellY = max(2.0, rows);
        }
        if (cellY > 0.5) {
            if (bond == 1 && mod(cellY, 2.0) > 0.5) cellY += 1.0;
            if (bond == 2 && mod(cellY, 3.0) > 0.5)
                cellY += 3.0 - mod(cellY, 3.0);
            Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), bond,
                                    seed + 17.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            vec3 local = c.local;
            if (sub == 4 || sub == 5 || sub == 6) { // rubble/cobble/flagstone
                float rr = 0.5 - jw * 0.55;
                float gap = 1.0 - smoothstep(jw * 0.5, jw * 0.5 + 0.08, c.edge);
                float stone = length(local * vec3(1.0, 1.15, 1.0)) - rr;
                if (sub == 6)
                    stone = procSdEllipsoid(local, vec3(rr * 1.05, rr * 0.85,
                                                        rr * 1.05));
                f.sdSolid = stone * 2.2 + gap * 0.22 + f.macro * erg;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.30 + 0.50 * c.hash + 0.15 * f.macro,
                                       0.0, 1.0);
                f.jointMask = clamp(gap * 0.9, 0.0, 1.0);
                f.bump = max(clamp(-stone * 0.35, 0.0, 1.0) * 0.22, 0.0);
#endif
            } else if (sub == 10) { // hex pavers
                float rr = 0.46 - jw * 0.5;
                float hex = procSdHexPrism(vec3(local.x, local.z, local.y),
                                           vec2(rr, 0.5 - jw * 0.55)) * 2.0;
                f.sdSolid = hex + f.macro * erg;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.25 + 0.55 * c.hash, 0.0, 1.0);
                f.jointMask = clamp(1.0 - smoothstep(rr - 0.08, rr, c.edge),
                                    0.0, 1.0);
#endif
            } else {
                float br = clamp(bevel * (0.78 + 0.34 * c.hash),
                                 0.008, 0.11);
                // Square X/Z brick footprint: equal half extents on both
                // in-plane axes (Y keeps the stacked brick height).
                vec3 hb = vec3(0.5 - jw * 0.55 - br,
                               0.5 - jw * 0.55 - br,
                               0.5 - jw * 0.55 - br);
                vec3 l = local;
                if (sub == 1 || sub == 2) {
                    float block = mod(floor(c.cell.x * 0.5) +
                                      floor(c.cell.z * 0.5), 2.0);
                    if (block > 0.5) l.xz = l.zx;
                    hb = vec3(0.47 - jw * 0.55 - br,
                              0.5 - jw * 0.55 - br,
                              0.47 - jw * 0.55 - br);
                }
                vec3 shifted;
                float brick = proc3ImperfectBlock(l, hb, br, c.hash, c.hash2,
                                                  jw, erosion, shifted);
                brick += max(proc3Wave1(q, max(2.0, rows * 0.6), seed + 37.0),
                             0.0) * erosion * 0.10;
                f.sdSolid = brick;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.30 + 0.55 * c.hash +
                                       0.12 * f.macro, 0.0, 1.0);
                f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                     c.edge), 0.0, 1.0);
                f.bump = max(0.0, c.hash2 - 0.72) * 0.8;
#endif
            }
        }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        if (f.jointMask < 0.0)
            f.jointMask = clamp(smoothstep(-0.02, 0.06, f.sdSolid), 0.0, 1.0);
#endif
    } else if (fam == 7) { // ── Tile / roof / ceramic ──────────────────────
        float cellY = max(1.0, rows);
        float cellX = max(1.0, floor(cellY * max(aspect, 0.5) + 0.5));
        float cellZ = max(1.0, floor(cellY * 0.5 + 0.5));
        int bond = 1;
        if (sub == 6 || sub == 7 || sub == 8 || sub == 9) {
            cellX = cellY; cellZ = cellY; bond = 0;
        }
        if (sub == 2 || sub == 4) {
            cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
            if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
        }
        if (sub == 0 || sub == 1 || sub == 10 || sub == 12) bond = 0;
        if (bond == 1 && mod(cellY, 2.0) > 0.5) cellY += 1.0;
        Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), bond,
                                seed + 19.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        vec3 local = c.local;
        float br = clamp(bevel + 0.01, 0.01, 0.14);
        float shape;
        if (sub == 8) { // hex tile prism
            shape = procSdHexPrism(vec3(local.x, local.z, local.y),
                                   vec2(0.44 - jw * 0.4,
                                        0.5 - jw * 0.5)) * 2.0;
        } else if (sub == 2 || sub == 4) { // curved roof barrel (slab ∩ cylinder)
            float radius = 0.46 - jw * 0.3;
            float radial = sqrt(local.x * local.x +
                                local.z * local.z * 0.65);
            shape = max(radial - radius,
                        abs(local.y) - (0.5 - jw * 0.4)) * 2.0;
        } else if (sub == 9) { // octagon tile: square slab intersected with diamond
            float slab = procSdRoundBox(local, vec3(0.5 - jw * 0.5 - br), br) * 2.0;
            float diamond = (abs(local.x) + abs(local.z) -
                             (0.96 - jw * 0.9 + br)) * 0.70710678 * 2.0;
            shape = max(slab, diamond);
        } else {
            float brCell = clamp(br * (0.78 + 0.34 * c.hash), 0.008, 0.12);
            vec3 hb = vec3(0.5 - jw * 0.55 - brCell,
                           0.5 - jw * 0.45 - brCell,
                           0.5 - jw * 0.55 - brCell);
            vec3 shifted;
            shape = proc3ImperfectBlock(local, hb, brCell, c.hash, c.hash2,
                                        jw, erosion, shifted);
            local = shifted;
        }
        shape += f.macro * erg * 0.7;

        // Painted/embossed motif on azulejo, patterned and patchwork tiles:
        // the motif is a real relief modulation of the tile SDF (not just a
        // colour mask) and drives the corresponding secondary colour field.
        float motif = 0.0;
        if (sub == 6 || sub == 7) {
            vec2 t = local.xz;
            float r = length(t);
            // Four petal lobes: union of four circular distance fields. This
            // avoids atan()'s 1/r angular derivative at the tile centre (a
            // non-Lipschitz singularity in the old cos(4*atan) form).
            vec2 pA = vec2(0.12, 0.0);
            vec2 pB = vec2(0.0, 0.12);
            float petalDist = min(
                min(length(t - pA), length(t + pA)),
                min(length(t - pB), length(t + pB))) - 0.075;
            float petals = smoothstep(0.025, -0.02, petalDist);
            float ring = smoothstep(0.028, -0.02, abs(r - 0.30) - 0.022);
            float diamond = smoothstep(0.025, -0.02,
                abs(t.x) + abs(t.y) - 0.16);
            float corners = smoothstep(0.03, -0.02,
                length(abs(t) - vec2(0.30)) - 0.11);
            motif = clamp(max(max(petals, ring), max(diamond, corners)), 0.0, 1.0);
        } else if (sub == 12) { // patchwork insets / sparse coloured tiles
            vec2 t = local.xz;
            float sq = smoothstep(0.025, -0.02,
                max(abs(t.x), abs(t.y)) - 0.29);
            float pick = step(0.46, c.hash2);
            motif = clamp(sq * pick, 0.0, 1.0);
        }
        f.sdSolid = shape - motif * (sub == 12 ? 0.022 : 0.030) *
                    clamp(p.shapeD.w, 0.0, 1.5);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.motif = motif;
        f.secondaryMix = clamp(0.25 + 0.45 * c.hash + 0.25 * motif, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95, c.edge),
                            0.0, 1.0);
        if (sub == 6 || sub == 7 || sub == 12) {
            f.bump = max(f.bump, clamp(-shape * 0.35, 0.0, 1.0) * 0.12);
        }
        f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
#endif
    } else if (fam == 8) { // ── Wood (planks, grain, knots) ────────────────
        float cellY = max(1.0, rows);
        float cellX = max(1.0, floor(cellY * max(aspect, 0.02) + 0.5));
        float cellZ = max(1.0, floor(cellY * 0.5 + 0.5));
        if (sub == 7) { // raw continuous 3D grain (vertical rings along x)
            vec3 ff = vec3(max(2.0, cellX), max(2.0, cellY * 0.5),
                           max(2.0, cellZ));
            float fiber = proc3Wave(q, ff, seed + 23.0);
            float ring = sin((q.x * p.extraA.y + f.macro * 0.8 +
                              fiber * 0.5) * 6.2831853);
            f.sdSolid = -(ring * 0.22 + fiber * 0.28 + 0.08);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            Proc3Cell c = proc3Cell(wq, vec3(max(2.0, rows * 0.5)), 0,
                                    seed + 21.0);
            f.cellHash = c.hash;
            f.strata = clamp(0.5 + 0.5 * ring, 0.0, 1.0);
            f.secondaryMix = clamp(0.35 + 0.45 * (0.5 + 0.5 * ring) +
                                   0.20 * fiber, 0.0, 1.0);
            f.bump = 0.0;
            if (c.hash2 > 0.78) {
                float knot = procSdTorus(vec3(c.local.x, c.local.z,
                                              c.local.y),
                                         vec2(0.22, 0.06)) * 2.2;
                f.bump = max(f.bump, clamp(-knot, 0.0, 1.0) * 0.25);
            }
#endif
        } else if (sub == 8) { // hex wood tiles (staggered honeycomb rows)
            float hexRows = max(1.0, rows);
            if (mod(hexRows, 2.0) > 0.5) hexRows += 1.0;
            Proc3Cell c = proc3Cell(wq, vec3(hexRows), 1, seed + 19.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float hex = procSdHexPrism(vec3(c.local.x, c.local.z, c.local.y),
                                       vec2(0.44 - jw * 0.4,
                                            0.5 - jw * 0.5)) * 2.0;
            f.sdSolid = hex + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.25 + 0.55 * c.hash +
                                   0.20 * sin((c.local.x + c.local.z) * 18.0),
                                   0.0, 1.0);
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.9, c.edge),
                                0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * sin(c.local.z * 20.0), 0.0, 1.0);
#endif
        } else {
            if (sub == 1) { float t = cellX; cellX = cellY; cellY = t; }
            Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), 0,
                                    seed + 19.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            vec3 local = c.local;
            float br = clamp(bevel, 0.01, 0.10);
            vec3 hb = vec3(0.5 - jw * 0.7 - br,
                           0.5 - jw * 0.55 - br,
                           0.5 - jw * 0.75 - br);
            float plank = procSdRoundBox(local, hb, br) * 2.0;
            vec3 ff = vec3(max(2.0, floor(p.extraA.y * 0.5 + 0.5)),
                           max(2.0, floor(cellY * 0.5)),
                           max(2.0, floor(cellZ)));
            float fiber = proc3Wave(vec3(local.x * 2.0, c.cell.y, c.cell.z),
                                    vec3(2.0, ff.y, ff.z), seed + 29.0);
            plank += fiber * 0.035;
            float knot = 1.0;
            if (c.hash2 > 0.80) { // real knot boss unioned into the board
                float r = 0.10 + 0.07 * c.hash;
                vec3 off = vec3(0.14 * (c.hash - 0.5), 0.0, 0.10);
                knot = procSdEllipsoid(local - off, vec3(r * 1.5, r, r)) * 2.2;
                plank = min(plank, knot - 0.02);
            }
            f.sdSolid = plank + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.24 + 0.46 * c.hash +
                                   0.18 * fiber + 0.12 * f.macro, 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * fiber, 0.0, 1.0);
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                 c.edge), 0.0, 1.0);
            if (c.hash2 > 0.80)
                f.bump = max(f.bump, clamp(-knot, 0.0, 1.0) * 0.22);
#endif
        }
    } else if (fam == 9) { // ── Bark (ridges, plates, furrows) ─────────────
        float cols = max(2.0, rows);
        float rowsY = max(1.0, floor((sub == 4 ? rows * 0.5 : rows * 0.35) +
                                     0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cols, rowsY, cols), 0, seed + 23.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        if (sub == 2) { // smooth bark: shallow surface-shift ridges
            float ridge = proc3Wave(wq, vec3(cols, 2.0, cols), seed + 25.0);
            f.sdSolid = -(ridge * 0.20 + 0.14) + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.5 + 0.35 * ridge + 0.2 * c.hash, 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * sin(wq.x * 6.2831853 * cols * 2.0),
                             0.0, 1.0);
            f.motif = clamp(smoothstep(0.02, -0.02, abs(c.local.y) - 0.06) *
                            step(0.72, c.hash), 0.0, 1.0);
#endif
        } else if (sub == 4) { // pine plate bark: interlocked rounded plates
            float br = clamp(bevel, 0.02, 0.14);
            float hb = 0.5 - jw * 0.5 - br;
            float plate = procSdRoundBox(c.local, vec3(hb), br) * 2.0;
            f.sdSolid = plate + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.25 + 0.55 * c.hash +
                                   0.15 * f.macro, 0.0, 1.0);
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                 c.edge), 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
#endif
        } else { // vertical ridges + secondary peeling layer + furrows
            float r = 0.20 + 0.14 * c.hash;
            if (sub == 2) r *= 0.78;
            vec3 center = c.local - vec3((c.hash - 0.5) * 0.12, 0.0,
                                         (c.hash2 - 0.5) * 0.12);
            float ridge = procSdVerticalCapsule(center, 0.58, r) * 2.0;
            float inner = 1.0;
            if (sub == 3 || c.hash2 > 0.55) {
                vec3 center2 = center + vec3(0.10 * (c.hash - 0.5),
                                             0.02, 0.10 * (c.hash2 - 0.5));
                inner = procSdVerticalCapsule(center2, 0.52, r * 0.62) * 2.0;
                ridge = min(ridge, inner - 0.02);
            }
            if (sub == 2) ridge += clamp(f.macro, -1.0, 1.0) * 0.15;
            if (sub == 1) ridge -= 0.05;
            float crack = 1.0 - smoothstep(0.0, jw * 0.6 + 0.02, c.edge);
            ridge += crack * (0.10 + 0.18 * clamp(p.shapeA.w, 0.0, 1.5));
            f.sdSolid = ridge + f.macro * erg * 0.6;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(max(smoothstep(0.05, -0.03, inner - ridge),
                                       0.28 + 0.40 * c.hash +
                                       0.15 * (0.5 + 0.5 * f.macro)),
                                   0.0, 1.0);
            f.jointMask = clamp(max(crack * 0.85,
                                   smoothstep(-0.02, 0.06, f.sdSolid) * 0.5),
                                0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * sin(wq.y * 6.2831853 * rowsY * 3.0),
                             0.0, 1.0);
            f.motif = clamp(smoothstep(0.015, -0.015,
                abs(c.local.y) - 0.045) * step(0.78, c.hash), 0.0, 1.0);
#endif
        }
        if (sub == 3) f.accentBias = 0.18;
        if (sub == 5) f.accentBias = 0.05;
    } else if (fam == 10) { // ── Metal / tech ──────────────────────────────
        float cells = max(1.0, rows);
        if (sub == 0) { // brushed streaks
            float fz = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
            float streak = proc3Wave(q, vec3(3.0, 2.0, fz), seed + 11.0);
            f.sdSolid = -(streak * 0.16 + 0.10) + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.45 + 0.45 * streak, 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * streak, 0.0, 1.0);
            f.bump = max(streak, 0.0) * 0.12;
#endif
        } else if (sub == 8) { // diamond tread plate
            float cn = max(2.0, cells * 1.5);
            Proc3Cell c = proc3Cell(wq, vec3(cn), 0, seed + 25.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            vec2 r = vec2(c.local.x * 0.65 + c.local.z * 0.75,
                          -c.local.x * 0.75 + c.local.z * 0.65);
            float br = 0.06;
            float loz = procSdRoundBox(vec3(r.x, r.y, c.local.y),
                                       vec3(0.20 - br, 0.085 - br, 0.38),
                                       br) * 2.0;
            float plate = -0.32;
            f.sdSolid = min(plate, loz);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(0.05, -0.04, loz);
            f.jointMask = smoothstep(0.02, -0.05, loz) * 0.35;
            f.bump = clamp(-loz, 0.0, 1.0) * 0.45;
#endif
        } else if (sub == 9) { // rusted steel with corrosion pits
            float plate = -0.30 + f.macro * 0.04 +
                          proc3Wave1(wq, max(2.0, cells), seed + 27.0) * 0.05;
            float rc = max(2.0, cells * 1.5);
            Proc3Cell c = proc3Cell(wq, vec3(rc), 0, seed + 29.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float r = 0.20 + 0.12 * c.hash2;
            float pit = procSdSphere(c.local, r) * 2.4;
            f.sdSolid = max(plate, -pit);
            if (c.hash > 0.45)
                f.sdSolid = max(f.sdSolid,
                                -procSdEllipsoid(c.local,
                                                 vec3(r, r * 0.7, r)) * 2.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.35 + 0.45 * c.hash, 0.0, 1.0);
            f.jointMask = clamp(smoothstep(0.02, -0.06, pit), 0.0, 1.0);
#endif
            f.accentBias = 0.18;
        } else if (sub == 10) { // plastic mesh with real through-holes
            float plate = -0.26;
            float cn = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cn), 0, seed + 31.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            // Three rotated through-slots per cell (Y/triskelion grip mesh);
            // alternate rows mirror the motif for the staggered lattice.
            vec2 l2 = c.local.xz;
            const float a120 = 2.0943951;
            vec2 r1 = vec2(l2.x * cos(0.0) - l2.y * sin(0.0),
                           l2.x * sin(0.0) + l2.y * cos(0.0));
            vec2 r2 = vec2(l2.x * cos(a120) - l2.y * sin(a120),
                           l2.x * sin(a120) + l2.y * cos(a120));
            vec2 r3 = vec2(l2.x * cos(2.0 * a120) - l2.y * sin(2.0 * a120),
                           l2.x * sin(2.0 * a120) + l2.y * cos(2.0 * a120));
            vec3 s1 = vec3(r1.x, c.local.y, r1.y);
            vec3 s2 = vec3(r2.x, c.local.y, r2.y);
            vec3 s3 = vec3(r3.x, c.local.y, r3.y);
            float hole = min(procSdRoundBox(s1, vec3(0.085, 0.5, 0.26), 0.05),
                             min(procSdRoundBox(s2, vec3(0.085, 0.5, 0.26), 0.05),
                                 procSdRoundBox(s3, vec3(0.085, 0.5, 0.26), 0.05))) * 2.0;
            f.sdSolid = max(plate, -hole);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(1.0 - smoothstep(0.02, 0.10, -hole) +
                                   0.15 * c.hash, 0.0, 1.0);
            f.jointMask = clamp(smoothstep(0.0, 0.10, -hole), 0.0, 1.0);
#endif
        } else if (sub == 1) { // patterned metal: raised hexagon insets
            float cn = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cn), 0, seed + 37.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float br = clamp(bevel, 0.01, 0.10);
            float plate = procSdRoundBox(c.local,
                                         vec3(0.5 - jw * 0.6 - br),
                                         br) * 2.0;
            float hex = procSdHexPrism(vec3(c.local.x, c.local.z, c.local.y),
                                       vec2(0.30, 0.6)) * 2.0;
            f.sdSolid = min(plate, hex - 0.02) + f.macro * erg * 0.3;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(0.04, -0.03, hex);
            f.motif = f.secondaryMix;
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                 c.edge), 0.0, 1.0);
#endif
        } else { // riveted plates / panels / greeble / armor
            float cellY = max(1.0, cells);
            float cellX = max(1.0, floor(cellY * max(aspect, 0.5) + 0.5));
            float cellZ = max(1.0, floor(cellY * 0.7 + 0.5));
            Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), 1,
                                    seed + 33.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float br = clamp(bevel, 0.01, 0.10);
            vec3 hb = vec3(0.5 - jw * 0.7 - br,
                           0.5 - jw * 0.7 - br,
                           0.5 - jw * 0.7 - br);
            float plate = procSdRoundBox(c.local, hb, br) * 2.0 +
                          f.macro * erg * 0.4;
            float extra = 1.0;
            if (sub == 2) { // corner rivets as true 3D spheres
                vec3 rp = vec3(abs(c.local.x) - 0.30,
                               abs(c.local.y) - 0.30,
                               abs(c.local.z) - 0.30);
                extra = procSdSphere(rp, 0.075) * 2.2;
                f.sdSolid = min(plate, extra - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = smoothstep(0.04, -0.03, extra);
                f.bump = clamp(-extra, 0.0, 1.0) * 0.35;
#endif
            } else if (sub == 4 || sub == 5 || sub == 6 || sub == 7) {
                float bar = procSdRoundBox(c.local - vec3(0.0, 0.05, 0.0),
                                           vec3(0.28, 0.08, 0.34),
                                           0.04) * 2.2;
                f.sdSolid = min(plate, bar - 0.03);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = smoothstep(0.05, -0.03, bar);
                f.bump = clamp(-bar, 0.0, 1.0) * 0.28;
#endif
            } else {
                f.sdSolid = plate;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.24 + 0.52 * c.hash +
                                       0.14 * f.macro, 0.0, 1.0);
                f.bump = max(0.0, c.hash2 - 0.82) * 0.4;
#endif
            }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                 c.edge), 0.0, 1.0);
            float panelRect = smoothstep(0.42, 0.36,
                max(abs(c.local.x), abs(c.local.y)));
            f.motif = clamp(panelRect * 0.35 + (sub == 1 ? 0.0 : 0.0), 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
#endif
        }
    } else if (fam == 11) { // ── Coating / plaster / floor ──────────────────
        float cells = max(1.0, rows);
        if (sub == 3) { // asphalt aggregate: plate + real stone union
            float plate = -(0.18 + f.macro * 0.07);
            float ac = max(2.0, floor(p.shapeC.x * 0.7 + 0.5));
            Proc3Cell c = proc3Cell(wq, vec3(ac), 0, seed + 35.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float r = 0.22 + 0.12 * c.hash;
            float stone = procSdEllipsoid(c.local - vec3(0.05 * (c.hash - 0.5),
                                          0.04, 0.05 * (c.hash2 - 0.5)),
                                          vec3(r, r * 0.65, r * 0.85)) * 2.0;
            f.sdSolid = min(plate, stone - 0.04);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(0.05, -0.03, stone - plate);
            f.jointMask = smoothstep(0.02, -0.04, stone - plate) * 0.35;
            f.bump = clamp(-stone * 0.35, 0.0, 1.0) * 0.25;
#endif
        } else if (sub == 4) { // linoleum: checkerboard colour tiles
            float cc = max(2.0, floor(rows + 0.5));
            if (mod(cc, 2.0) > 0.5) cc += 1.0;
            float body = proc3Wave1(wq, max(2.0, cc * 0.5), seed + 43.0);
            f.sdSolid = -(body * 0.10 + 0.06) + f.macro * erg * 0.35;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 41.0);
            f.cellHash = c.hash;
            float parity = mod(c.cell.x + c.cell.z, 2.0);
            f.motif = clamp(parity, 0.0, 1.0);
            f.secondaryMix = clamp(parity, 0.0, 1.0);
            f.jointMask = clamp(1.0 - smoothstep(0.01, 0.045, c.edge), 0.0, 1.0);
            f.bump = max(0.0, body) * 0.08;
#endif
        } else if (sub == 5) { // terrazzo: slab + coloured chip union
            float plate = -0.18 + f.macro * 0.04;
            float ac = max(2.0, cells * 1.5);
            Proc3Cell c = proc3Cell(wq, vec3(ac), 0, seed + 37.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float r = 0.16 + 0.12 * c.hash2;
            float chip = procSdEllipsoid(c.local - vec3(0.07 * (c.hash - 0.5),
                                         0.04, 0.07 * (c.hash2 - 0.5)),
                                         vec3(r, r * 0.65, r)) * 2.2;
            f.sdSolid = min(plate, chip - 0.01);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(0.04, -0.03, chip - plate);
            f.motif = smoothstep(0.04, -0.03, chip - plate) *
                      step(0.68, c.hash);
            f.jointMask = clamp(smoothstep(0.01, -0.03, chip - plate) * 0.2,
                                0.0, 1.0);
#endif
        } else if (sub == 7) { // pavement stones
            float cellY = max(2.0, rows);
            if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
            float cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
            Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellY), 1,
                                    seed + 39.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float br = clamp(bevel + 0.02, 0.01, 0.12);
            float slab = procSdRoundBox(c.local,
                                        vec3(0.5 - jw * 0.65 - br), br) * 2.0;
            f.sdSolid = slab + f.macro * erg;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.25 + 0.55 * c.hash + 0.12 * f.macro,
                                   0.0, 1.0);
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                 c.edge), 0.0, 1.0);
#endif
        } else {
            float body = proc3Wave1(wq, max(2.0, cells * 0.7), seed + 41.0);
            float det = proc3Wave1(wq, max(2.0, cells * 1.7), seed + 43.0);
            float h = -(body * 0.42 + det * 0.16 + 0.10);
            float joints = 0.0;
            if (sub == 2 || sub == 6) { // cracked plaster / peeling paint
                float cc = max(2.0, cells);
                Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 45.0);
                #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.cellHash = c.hash;
                #endif
                float crack = 1.0 - smoothstep(0.0, jw * 0.9 + 0.025,
                                               c.edge);
                float crackScale = clamp(p.shapeC.z * 2.0, 0.0, 1.5);
                h += crack * (0.16 + 0.22 * clamp(p.shapeA.w, 0.0, 1.5)) *
                     crackScale;
                joints = crack * 0.85 * clamp(crackScale, 0.0, 1.0);
                if (sub == 6) { // peeling paint patches: secondary layer
                    float peel = smoothstep(0.15, 0.42, f.macro +
                                            0.35 * det);
                    h -= peel * 0.035;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.motif = clamp(peel, 0.0, 1.0);
                    f.secondaryMix = clamp(peel, 0.0, 1.0);
#endif
                }
            } else {
                #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.cellHash = clamp(0.5 + 0.5 * det, 0.0, 1.0);
                if (sub == 0) { // smooth painted plaster: peel/undercoat patches
                    float peel = smoothstep(0.18, 0.46, f.macro + 0.35 * det);
                    f.secondaryMix = clamp(peel, 0.0, 1.0);
                    f.motif = clamp(peel, 0.0, 1.0);
                }
                #endif
            }
            if (sub == 8) { // concrete pores
                float pc = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
                Proc3Cell c = proc3Cell(q, vec3(pc), 0, seed + 47.0);
                #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.cellHash = c.hash;
                #endif
                float pore = procSdSphere(c.local,
                                          0.16 + 0.10 * c.hash) * 2.4;
                h = max(h, -pore);
                joints = max(joints, smoothstep(0.02, -0.04, pore) * 0.5);
            }
            f.sdSolid = h + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            if (sub != 6) {
                f.secondaryMix = clamp(0.35 + 0.40 * det + 0.20 * f.macro,
                                       0.0, 1.0);
            }
            f.jointMask = clamp(joints, 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * det, 0.0, 1.0);
            f.bump = max(0.0, det) * 0.12;
#endif
        }
    } else { // ── Organic / crystal / abstract ──────────────────────────
        float cells = max(1.0, rows);
        if (sub == 0) { // periodic maze/ribbon field (gyroid-like union)
            float k = max(2.0, cells);
            vec3 g = wq * k * 6.2831853;
            float m = sin(g.x) * cos(g.y) + sin(g.y) * cos(g.z) +
                      sin(g.z) * cos(g.x);
            float band = m + 0.45 * f.macro;
            f.sdSolid = (abs(band) - 0.42) * 0.22 -
                        0.015 * clamp(p.shapeD.w, 0.0, 1.5);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.strata = clamp(0.5 + 0.5 * band, 0.0, 1.0);
            f.secondaryMix = clamp(0.45 + 0.45 * sin(g.x * 2.0 + g.z) +
                                   0.15 * f.macro, 0.0, 1.0);
            f.motif = clamp(smoothstep(0.22, 0.05, abs(band)) * 0.6, 0.0, 1.0);
            f.bump = clamp(-f.sdSolid * 2.0, 0.0, 1.0) * 0.20;
#endif
        } else if (sub == 1) { // cellular blobs (union of rounded cells)
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 49.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float r = 0.43 + 0.10 * c.hash;
            float blob = procSdEllipsoid(c.local, vec3(r, r * 0.86, r)) * 2.0;
            // Carved central pit: cell wall/blob minus inner core solid. The
            // wall is the secondary material, the pit floor the primary.
            float core = procSdEllipsoid(c.local, vec3(r * 0.52, r * 0.45,
                                                       r * 0.52)) * 2.2;
            f.sdSolid = max(blob, -core) + f.macro * 0.10;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(-0.04, 0.02, core);
            f.motif = smoothstep(0.49, 0.51, c.hash);
            f.jointMask = clamp(max(smoothstep(-0.02, 0.06, blob) * 0.7,
                                    smoothstep(0.02, -0.04, core) * 0.5),
                                0.0, 1.0);
            f.bump = clamp(-blob * 0.3, 0.0, 1.0) * 0.2;
#endif
        } else if (sub == 2) { // wavy labyrinth / Turing maze surface shift
            float k = max(2.0, cells);
            vec3 g = wq * k * 6.2831853;
            float maze = sin(g.x) * cos(g.y) + sin(g.y) * cos(g.z) +
                         sin(g.z) * cos(g.x);
            float wave = maze + 0.55 * f.macro;
            f.sdSolid = (0.5 - smoothstep(-0.25, 0.55, wave)) * 0.30 - 0.12;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.strata = clamp(0.5 + 0.5 * wave, 0.0, 1.0);
            f.secondaryMix = clamp(0.45 + 0.42 * wave + 0.16 * f.macro,
                                   0.0, 1.0);
            f.motif = clamp(smoothstep(0.15, 0.45, wave) *
                            smoothstep(-0.2, 0.2, sin(g.y * 2.0 + g.x * 3.0)),
                            0.0, 1.0);
            f.jointMask = clamp(smoothstep(0.0, 0.20, -wave) * 0.65, 0.0, 1.0);
            f.bump = clamp(0.5 + 0.5 * wave, 0.0, 1.0) * 0.10;
#endif
        } else if (sub == 3) { // flesh: smooth wet blobs + inner cells
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 49.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float r = 0.44 + 0.10 * c.hash;
            float blob = procSdEllipsoid(c.local, vec3(r, r * 0.85, r)) * 2.0;
            f.sdSolid = blob + f.macro * 0.10;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            float veins = proc3Wave1(wq, max(2.0, cells * 2.0), seed + 51.0);
            f.secondaryMix = clamp(0.35 + 0.45 * veins + 0.2 * c.hash,
                                   0.0, 1.0);
            f.motif = clamp(smoothstep(0.24, 0.10, abs(veins)) * 0.55, 0.0, 1.0);
            f.jointMask = clamp(smoothstep(-0.02, 0.06, blob) * 0.6, 0.0, 1.0);
            f.bump = max(veins, 0.0) * 0.15;
#endif
        } else if (sub == 4) { // lava crust plates + glowing fissures
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 51.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float br = clamp(bevel + 0.02, 0.01, 0.12);
            float plate = procSdRoundBox(c.local,
                                         vec3(0.5 - jw * 0.55 - br), br) * 2.0;
            plate += f.macro * 0.10 +
                     proc3Wave1(wq, cc * 1.5, seed + 53.0) * 0.05;
            f.sdSolid = plate;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.3 + 0.45 * c.hash + 0.15 * f.macro,
                                   0.0, 1.0);
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                 c.edge), 0.0, 1.0);
            f.motif = clamp(smoothstep(0.02, 0.10, -plate) * 0.0 +
                            smoothstep(0.10, 0.02, abs(plate)) * 0.35,
                            0.0, 1.0);
            f.bump = clamp(-plate * 0.3, 0.0, 1.0) * 0.25;
#endif
            f.accentBias = 0.38;
        } else if (sub == 5 || sub == 6) { // crystal shards (facet plane intersection)
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 55.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            vec3 local = c.local;
            // Universal crystal primitive: regular prism intersected with
            // tilted facet planes and a diagonal cleavage plane.
            float shard = procSdCrystal(local, 0.43 + 0.06 * c.hash,
                                        0.43 + 0.05 * c.hash2,
                                        5 + int(floor(c.hash * 3.0)),
                                        0.18, c.hash * 7.0) * 2.2;
            vec3 d = abs(local) * vec3(1.0, 1.15, 0.85);
            float diag = (d.x + d.y + d.z) * 0.57735027 -
                         (0.36 + 0.08 * c.hash2);
            f.sdSolid = shard + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.3 + 0.45 * (0.5 + 0.5 * diag * 4.0) +
                                   0.2 * c.hash, 0.0, 1.0);
            f.motif = clamp(smoothstep(0.03, -0.01, abs(diag)) * 0.6 +
                            smoothstep(0.04, -0.01, abs(shard)) * 0.4,
                            0.0, 1.0);
            f.jointMask = clamp(smoothstep(0.0, 0.08, shard) * 0.5, 0.0, 1.0);
            f.bump = clamp(-shard * 0.3, 0.0, 1.0) * 0.2;
#endif
        } else if (sub == 7) { // marble vein slab
            float vein = sin((wq.x * cells * 1.5 + wq.y * aspect * 2.0 +
                              wq.z * 0.7 + f.macro * 1.2) * 6.2831853);
            f.sdSolid = -(vein * 0.12 + f.macro * 0.08) + 0.04;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.motif = clamp(smoothstep(0.30, 0.06, abs(vein)), 0.0, 1.0);
            f.secondaryMix = clamp(0.5 + 0.35 * vein, 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * vein, 0.0, 1.0);
#endif
        } else if (sub == 8) { // plaid/diamond woven bars (rotated 45°)
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 57.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            vec3 local = c.local;
            const float k = 0.70710678;
            vec2 rot = vec2(local.x * k - local.z * k,
                            local.x * k + local.z * k);
            local.xz = rot;
            float barX = procSdRoundBox(local,
                                        vec3(0.5 - jw * 0.4, 0.16, 0.16),
                                        0.05);
            float barY = procSdRoundBox(local,
                                        vec3(0.16, 0.5 - jw * 0.4, 0.16),
                                        0.05);
            float barZ = procSdRoundBox(local,
                                        vec3(0.16, 0.16, 0.5 - jw * 0.4),
                                        0.05);
            float woven = min(barX, min(barY, barZ));
            // Nested concentric diamond terrace steps from strataScale.
            float rf = max(2.0, floor(p.shapeD.x + 0.5));
            float diamond = abs(local.x) + abs(local.z);
            float steps = abs(fract(diamond * rf) - 0.5);
            woven += (steps - 0.25) * 0.10 * clamp(p.shapeD.w, 0.0, 1.5);
            f.sdSolid = woven * 2.2;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            float pick = step(0.5, fract((c.local.x + c.local.y) * cc));
            f.motif = clamp(pick * 0.65 + smoothstep(0.18, 0.02, steps) * 0.35,
                            0.0, 1.0);
            f.secondaryMix = clamp(0.35 + 0.45 * pick + 0.18 * c.hash,
                                   0.0, 1.0);
            f.jointMask = clamp(max(smoothstep(0.02, 0.12, woven) * 0.7,
                                    smoothstep(0.35, 0.5, steps) * 0.4),
                                0.0, 1.0);
#endif
        } else if (sub == 9) { // concentric rings (torus cross-sections)
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 59.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float rad = length(c.local * vec3(1.0, 0.85, 1.0));
            float ringFreq = max(2.0, floor(p.shapeD.x + 0.5));
            // Multiscale nested terrace rings around each jittered center.
            float stepPhase = fract(rad * ringFreq + c.hash * 0.5);
            float ringSd = (abs(stepPhase - 0.5) - (0.18 + jw * 0.5)) *
                           (0.55 / ringFreq);
            float coreMask = 1.0 - smoothstep(0.02, 0.10, rad);
            f.sdSolid = max(ringSd + 0.06, -coreMask * 0.22) * 2.2;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(0.012, -0.004,
                                        stepPhase - 0.5);
            f.motif = smoothstep(0.03, 0.0, abs(stepPhase - 0.5));
            f.jointMask = clamp(smoothstep(0.015, 0.0, stepPhase) * 0.5 +
                                coreMask * 0.3, 0.0, 1.0);
            f.strata = stepPhase;
#endif
        } else { // cellular/wavy fallback
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 61.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float r = 0.36 + 0.12 * c.hash;
            float blob = procSdEllipsoid(c.local, vec3(r, r * 0.85, r)) * 2.2;
            f.sdSolid = blob + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.35 + 0.45 * c.hash, 0.0, 1.0);
#endif
        }
    }

    // Accent and water components depend on the structural gap layout, so
    // they are built after the family geometry.
    float gapMask = smoothstep(-0.02, 0.05, f.sdSolid);
    Proc3Accent acc = proc3BuildAccent(p, q, f.sdSolid, seed, f.accentBias);
    f.sdAccent = acc.sd;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    Proc3Water wat = proc3BuildWater(p, q, f.sdSolid, gapMask, seed);
    f.sdWater = wat.sd;
    f.gapEstimate = gapMask;
    if (f.jointMask < 0.0) f.jointMask = gapMask;
    f.jointMask = clamp(max(f.jointMask, gapMask * 0.35), 0.0, 1.0);
    f.accentMask = acc.mask;
    f.waterMask = wat.mask;
    f.wetMask = wat.film;
    if (fam == 12 && sub == 4) { // lava fissures glow along joints
        vec4 pct = proc3NormalizedPct(p);
        f.accentMask = max(f.accentMask,
                           smoothstep(0.0, 0.08, gapMask) *
                               clamp(pct.w * 4.0, 0.0, 1.0));
    }
    if (fam == 2 && sub == 7) { // moss prefers upward cracks/recesses
        vec4 pct = proc3NormalizedPct(p);
        f.accentMask = max(f.accentMask, clamp(gapMask * pct.w * 2.0, 0.0, 1.0));
    }
    f.gapEstimate = clamp(f.gapEstimate, 0.0, 1.0);
    f.accentMask = clamp(f.accentMask, 0.0, 1.0);
    if (f.bump < 0.0) f.bump = 0.0;
#endif
    return f;
}

// ── Shared composition / output ──────────────────────────────────────────

// Structural normalized relief built from the family fields. Kept available in
// geometry-only variants (where bump is compiled out) so scalar surface-shift
// materials and the raymarch CSG path agree on the same signed field.
float proc3ReliefOfFields(const ProceduralTextureParamsGpu p,
                          const Proc3Fields f) {
    float sdCombined = min(f.sdSolid, f.sdAccent * 0.72 + 0.015);
    float r = clamp(-sdCombined * 1.65, -1.0, 1.0);
    float bumpAmt = clamp(p.shapeD.w, 0.0, 2.0) *
                    clamp(p.shapeB.w, 0.0, 2.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    r = clamp(r + f.bump * (0.35 + 0.65 * f.bump) *
                    clamp(bumpAmt, 0.0, 1.5),
              -1.0, 1.0);
#else
    r = clamp(r + 0.0 * bumpAmt, -1.0, 1.0);
#endif
    return r;
}

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
float proc3ReliefField(const ProceduralTextureParamsGpu p,
                       const Proc3Fields f) {
    return proc3ReliefOfFields(p, f);
}

vec4 proc3ComponentWeights(const ProceduralTextureParamsGpu p,
                           const Proc3Fields f) {
    vec4 pct = proc3NormalizedPct(p);
    float organic = clamp(p.componentB.x, 0.0, 1.0);
    // Secondary share is selected inside the solid area by a geometric
    // component mask (f.secondaryMix, e.g. pebbles/leaves/strata/chips) mixed
    // with a 3D cell/noise selector. The explicit percentage sets the
    // threshold; organicBlend widens the transition so biomes/grounds mix.
    float ratio = pct.y / max(pct.x + pct.y, 1.0e-4);
    float fieldSel = clamp(f.cellHash * 0.40 +
                               (0.5 + 0.5 * f.macro) * 0.18 +
                               (0.5 + 0.5 * f.gapEstimate) * 0.10 +
                               f.secondaryMix * 0.55,
                           0.0, 1.0);
    fieldSel = clamp(mix(fieldSel, f.secondaryMix, 0.72), 0.0, 1.0);
    float spread = mix(0.015, 0.28, organic);
    float sec = smoothstep(1.0 - ratio - spread,
                           1.0 - ratio + spread, fieldSel);
    float joint = smoothstep(0.0, 0.10, f.jointMask) *
                  smoothstep(0.0, 0.025, pct.z);
    float accent = clamp(f.accentMask, 0.0, 1.0);
    float rest = 1.0 - accent;
    float solid = (1.0 - joint) * rest;
    vec4 w = vec4(solid * (1.0 - sec), solid * sec, joint * rest, accent);
    float sum = w.x + w.y + w.z + w.w;
    if (!(sum > 1.0e-4)) return pct;
    return w / sum;
}
#endif // OCTREE_PROCEDURAL_GEOMETRY_ONLY (shading-only weight/relief helpers)

// Conservative Lipschitz bound (tile units) computed analytically by
// src/geometry/procedural/ProceduralSdfBounds and packed into the profile record. Keeping the
// derivation on the CPU avoids duplicating the branchy bound arithmetic in
// every ray-march shader while preserving the exact same contract.
float proc3LipschitzBound(const ProceduralTextureParamsGpu p) {
    return max(p.lipParams.x, 1.0e-4);
}

// True 3D material solid SDF in world metres, normalized to a conservative
// 1-Lipschitz field: F_world(p) = sd(q) * tileWorld / L_q, q = p * (1/tileWorld).
// |grad_world F| <= (L_q / tileWorld) * (1 / L_q) = 1, so |F_world| is a valid
// safe sphere-trace distance to the material zero set.
float proc3FamilySd(const ProceduralTextureParamsGpu p, vec3 q) {
    Proc3Fields f = proc3FamilyFields(p, q);
    return min(f.sdSolid, f.sdAccent);
}

float procMaterial3DSolidWorld(const ProceduralTextureParamsGpu p, vec3 q,
                               float tileWorld) {
    float sd = proc3FamilySd(p, q);
    float invL = p.lipParams.y > 0.0 ? p.lipParams.y
                                     : 1.0 / proc3LipschitzBound(p);
    return sd * max(tileWorld, 1.0e-6) * invL;
}

// Lipschitz bound (world metres, w.r.t. world position) of the normalized
// material solid field above. It is <= 1 by construction; exposed for
// validation/debug views.
float procMaterial3DSolidLipschitzWorld(const ProceduralTextureParamsGpu p,
                                        float tileWorld) {
    return 1.0;
}

// Scalar surface-shift displacement in world metres for SurfaceShift
// materials (componentB.z == 2): h(p) = clamp(-sd(q)*1.65,-1,1) * reliefM.
// The clamp is 1-Lipschitz, so |grad_world h| <= 1.65 * reliefM * L_q /
// tileWorld. Uses the same combined family field as the CSG path and is
// available in geometry-only trace variants.
float procMaterial3DShiftWorld(const ProceduralTextureParamsGpu p, vec3 q,
                               float tileWorld, float reliefM) {
    float sd = proc3FamilySd(p, q);
    float r = clamp(-sd * 1.65, -1.0, 1.0);
    return r * reliefM;
}

// World-space Lipschitz bound of procMaterial3DShiftWorld.
float procMaterial3DShiftLipschitzWorld(const ProceduralTextureParamsGpu p,
                                        float tileWorld,
                                        float reliefM) {
    float Lq = proc3LipschitzBound(p);
    return 1.65 * abs(reliefM) * Lq / max(tileWorld, 1.0e-6);
}

// Always-available normalized scalar relief helper used by scalar fallback /
// trace normal reconstruction for surface-shift materials.
float procMaterial3DShiftField(const ProceduralTextureParamsGpu p, const vec3 q) {
    Proc3Fields f = proc3FamilyFields(p, q);
    return proc3ReliefOfFields(p, f);
}

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
// Signed relief field in [-1,1] (slice/preview and legacy scalar helpers).
// Positive values move outward, negative values recess. The ray-marched solid
// path uses procMaterial3DSolidWorld() with real CSG (or the scalar surface
// shift for SurfaceShift materials) instead of this scalar helper.
float procMaterial3DField(const ProceduralTextureParamsGpu p, const vec3 q) {
    Proc3Fields f = proc3FamilyFields(p, q);
    return proc3ReliefField(p, f);
}

float procMaterial3DHeight(const ProceduralTextureParamsGpu p, const vec3 q) {
    return clamp(0.5 + 0.5 * procMaterial3DField(p, q), 0.0, 1.0);
}

// Full world-space material evaluation: volume components selected by the
// profile percentages produce albedo/roughness/AO/water plus the signed relief.
// The family/geometry composition is evaluated exactly once here and reused
// for component weights, relief and every colour/roughness term.
Proc3Sample proc3EvaluateFieldsLod(const ProceduralTextureParamsGpu p,
                                   const Proc3Fields f, const vec3 q,
                                   float qPixel) {
    vec4 w = proc3ComponentWeights(p, f);
    float relief = proc3ReliefField(p, f);

    float seed = float(p.header.w % 100000u);
    const int qOct = clamp(int(p.qualityParams.z + 0.5), 1, 5);
    const float qDetail = clamp(p.qualityParams.x, 0.25, 2.0);
    const float qShade = clamp(p.qualityParams.y, 0.0, 1.5);
    const float baseFreq = max(2.0, floor(p.shapeB.x * qDetail + 0.5));
    const float octaveBudget = procNoiseOctaveBudget(baseFreq, qPixel);
    float detail = proc3FbmLod(q, baseFreq, qOct, seed + 7.0, qPixel);
    // One periodic analytic wave supplies the grain channel instead of a
    // second independent 2-octave 3D fBm. Its single octave follows the same
    // Nyquist fade as the fBm octaves.
    const float grainFreq =
        max(2.0, floor(p.shapeC.x * 0.35 * qDetail + 0.5));
    const float grainFade = clamp(procNoiseOctaveBudget(grainFreq, qPixel),
                                  0.0, 1.0);
    float grain = proc3Wave1(q, grainFreq, seed + 11.0) * grainFade;
    const float detailFade = clamp(octaveBudget / float(qOct), 0.0, 1.0);

    float jitter = (f.cellHash - 0.5) *
                   clamp(p.extraA.w, 0.0, 2.0) * 0.40;
    vec3 c0 = p.colorA.rgb * (1.0 + jitter * 0.42 + f.macro * 0.10);
    vec3 c1 = p.colorB.rgb * (1.0 - jitter * 0.28 + detail * 0.09);
    vec3 c2 = p.colorC.rgb * (0.88 + 0.22 * (0.5 + 0.5 * detail));
    vec3 c3 = p.colorD.rgb * (0.88 + 0.24 * (0.5 + 0.5 * f.macro));

    float colorVar = clamp(p.colorA.w, 0.0, 1.0);
    c0 = mix(c0, c1, clamp(max(f.macro, 0.0) * colorVar * 0.22, 0.0, 0.22));
    // Strata / band tint: rock layers, wood latewood, sand ripples, flesh veins.
    c0 = mix(c0, c1, clamp(f.strata * colorVar * 0.35, 0.0, 0.35));
    // Secondary component colour follows its geometric mask.
    c1 = mix(c1, c0, clamp((1.0 - f.secondaryMix) * 0.18, 0.0, 0.18));

    // Joint tint bleeds onto the solid faces near crevices; edgeWear lightens
    // exposed rims. Both are driven by the same 3D SDF distance.
    float edgeNear = clamp(1.0 - abs(f.sdSolid) * 3.5, 0.0, 1.0) *
                     (1.0 - f.gapEstimate);
    float jointTint = clamp(p.colorC.w, 0.0, 1.0);
    c0 = mix(c0, c2, edgeNear * jointTint * 0.35);
    c1 = mix(c1, c2, edgeNear * jointTint * 0.25);
    // Accent amount modulates accent colour strength against primary colour.
    c3 = mix(c0, c3, clamp(0.55 + 0.45 * p.colorD.w, 0.0, 1.0));

    vec3 albedo = c0 * w.x + c1 * w.y + c2 * w.z + c3 * w.w;
    // Geometric pattern motifs (azulejo/patchwork/checker/plaid) paint the
    // secondary/joint/accent colour across the actual pattern volume.
    float motif = clamp(f.motif, 0.0, 1.0);
    if (motif > 0.0) {
        vec3 motifColor = mix(c1, c3, clamp(0.25 * p.colorD.w, 0.0, 0.4));
        albedo = mix(albedo, motifColor, motif * 0.90);
    }
    albedo *= 1.0 + clamp(p.shapeD.z, 0.0, 1.0) * edgeNear * 0.12;

    float micro = clamp(p.surfaceB.y, 0.0, 1.0) *
                  clamp(0.35 + 0.65 * qShade, 0.0, 1.5) *
                  mix(0.35, 1.0, detailFade);
    albedo *= 1.0 + detail * (0.10 + 0.12 * micro) +
              grain * (0.05 + 0.10 * micro);
    float pore = max(grain, 0.0);
    albedo *= 1.0 - pore * clamp(p.shapeC.y, 0.0, 1.0) * 0.18;

    float rough0 = clamp(p.surfaceA.x + (f.cellHash - 0.5) * 0.08 +
                         detail * 0.05, 0.02, 1.0);
    float rough1 = clamp(p.surfaceA.x + (f.cellHash - 0.5) * 0.10 -
                         0.04 + f.macro * 0.06, 0.02, 1.0);
    float rough2 = clamp(p.surfaceA.x + 0.14 +
                         (0.5 + 0.5 * detail) * 0.08, 0.02, 1.0);
    float rough3 = mix(p.surfaceA.x, 0.92, 0.55);
    float rough = rough0 * w.x + rough1 * w.y + rough2 * w.z + rough3 * w.w;
    rough += (f.macro * 0.05 + detail * 0.04 + grain * 0.03) *
             clamp(p.surfaceB.z, 0.0, 1.0);
    rough -= p.surfaceA.y * 0.20 + p.surfaceB.w * 0.25 +
             p.surfaceA.z * 0.22;
    rough = mix(rough, min(rough, 0.22),
                clamp(p.surfaceA.w * 0.55, 0.0, 0.8));
    rough = clamp(rough, 0.02, 1.0);

    float aoStrength = clamp(p.surfaceB.x, 0.0, 1.0);
    float cavity = w.z * (0.55 + 0.35 * clamp(p.shapeA.w, 0.0, 1.5)) +
                   pore * clamp(p.shapeC.y, 0.0, 1.0) * 0.25;
    float ao = clamp(1.0 - aoStrength * cavity, 0.15, 1.0);

    // Water: puddle surfaces become dark, smooth, reflective and unoccluded;
    // wet films darken and gloss the underlying material.
    float water = clamp(max(f.waterMask, f.wetMask * 0.55), 0.0, 1.0) *
                  smoothstep(0.04, 0.30, clamp(p.surfaceA.w, 0.0, 1.0));
    float wet = clamp(f.wetMask * smoothstep(0.02, 0.25,
                                             clamp(p.surfaceA.w, 0.0, 1.0)),
                      0.0, 1.0);
    albedo *= 1.0 - clamp(p.surfaceA.w, 0.0, 1.0) * 0.26;
    // Standing water tints the surface toward a deep water colour; wet films
    // only darken/saturate the substrate.
    vec3 waterTint = vec3(0.025, 0.045, 0.050);
    albedo = mix(albedo, mix(albedo * 0.55, waterTint, 0.45), f.waterMask);
    albedo *= 1.0 - wet * 0.14;
    rough = mix(rough, 0.035, clamp(water, 0.0, 1.0));
    ao = mix(ao, 1.0, clamp(f.waterMask * 0.85 + wet * 0.15, 0.0, 1.0));
    albedo = mix(albedo, p.colorB.rgb, clamp(p.surfaceB.w * 0.10, 0.0, 0.15));
    albedo = clamp(albedo, 0.0, 1.0);

    Proc3Sample s;
    s.relief = relief;
    s.height = clamp(0.5 + 0.5 * relief, 0.0, 1.0);
    s.albedo = albedo;
    s.roughness = rough;
    s.metallic = clamp(p.surfaceA.z, 0.0, 1.0) *
                 (1.0 - clamp(water * 0.65 + wet * 0.20, 0.0, 0.9));
    s.ao = ao;
    s.primaryWeight = w.x;
    s.secondaryWeight = w.y;
    s.jointWeight = w.z;
    s.accentWeight = w.w;
    s.water = clamp(water, 0.0, 1.0);
    s.wet = wet;
    return s;
}

Proc3Sample procEvaluateMaterial3DLod(const ProceduralTextureParamsGpu p,
                                      const vec3 q, float qPixel) {
    return proc3EvaluateFieldsLod(p, proc3FamilyFields(p, q), q, qPixel);
}

Proc3Sample procEvaluateMaterial3D(const ProceduralTextureParamsGpu p,
                                   const vec3 q) {
    return procEvaluateMaterial3DLod(p, q, 0.0);
}
#endif // OCTREE_PROCEDURAL_GEOMETRY_ONLY (shading-only evaluator)

#endif // PROCEDURAL_MATERIAL_3D_GLSL
