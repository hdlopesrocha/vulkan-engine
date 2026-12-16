#ifndef PROCEDURAL_MATERIAL_3D_GLSL
#define PROCEDURAL_MATERIAL_3D_GLSL

// ─────────────────────────────────────────────────────────────────────────────
// True 3D SDF composite procedural material evaluator.
//
// Every procedural material is a volumetric signed-distance composition of
// four components (primary solid, secondary solid, joint/crevice void and
// accent growth) placed on integer-periodic 3D lattices. There is no flat 2D
// pattern and no fixed-depth slice in this definition: all structural shapes
// are real 3D SDF primitives (rounded boxes, ellipsoids, capsules, hex prisms,
// tori) combined with union / intersection / subtraction and 3D noise fields.
//
// The same pure evaluator is used:
//   * by the octree raymarcher to displace the surface field F = base - h(p)
//     and compute the displaced hit normal (procMaterial3DField);
//   * by the solid/water shading path for world-space albedo, roughness, AO
//     and component weights (procEvaluateMaterial3D);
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

struct Proc3Cell {
    vec3 local;    // cell-local position in [-0.5, 0.5]^3
    vec3 cell;     // wrapped cell index
    float hash;    // per-cell hash [0,1]
    float hash2;   // secondary hash [0,1]
    float edge;    // distance to nearest cell face [0, 0.5]
};

struct Proc3Fields {
    float sdSolid;     // structural SDF: negative inside solids, positive in gaps
    float sdAccent;    // accent blob SDF: negative inside the accent component
    float accentMask;  // accent coverage [0,1]
    float gapEstimate; // structural joint/crevice mask [0,1]
    float bump;        // additional SDF feature relief [0,1] (rivets, knots...)
    float cellHash;    // representative per-cell hash [0,1]
    float macro;       // low-frequency 3D noise [-1,1]
    float accentBias;  // family bias favouring accent growth in crevices
};

struct Proc3Sample {
    float height;          // canonical 0..1 height (slice bake / debug)
    float relief;          // signed field in [-1,1], positive = outward
    vec3 albedo;           // linear RGB
    float roughness;       // [0.02, 1]
    float ao;              // [0,1], 1 = open
    float primaryWeight;   // resolved component weights
    float secondaryWeight;
    float jointWeight;
    float accentWeight;
};

// ── Shared helpers ────────────────────────────────────────────────────────

vec4 proc3NormalizedPct(const ProceduralTextureParamsGpu p) {
    vec4 pct = max(p.componentA, vec4(0.0));
    float sum = pct.x + pct.y + pct.z + pct.w;
    if (!(sum > 1.0e-4)) return vec4(0.65, 0.15, 0.12, 0.08);
    return pct / sum;
}

// Cheap analytic periodic 3D wave field. Every coordinate frequency is an
// integer, so all three nested sine couplings repeat exactly at the tile
// boundary. This is the fast structural-field primitive used by the geometry
// evaluator during ray marching (no hash lookups); the richer 3D fBm below is
// reserved for the final shading detail/colour evaluation.
float proc3Wave(vec3 q, vec3 freq, float seed) {
    vec3 f = max(floor(freq + 0.5), vec3(1.0));
    vec3 p = q * f * 6.28318530718;
    // Three integer-harmonic cross-coupled 3D waves: cheap (3 sin) and exactly
    // tile-periodic in every axis.
    float a = sin(p.x + p.y + p.z + seed);
    float b = sin(p.x - p.y + p.z * 2.0 + seed * 1.73 + 1.1);
    float c = sin(p.x * 2.0 + p.y - p.z + seed * 2.27 + 2.4);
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
#endif

// Periodic 3D domain warp (cheap analytic waves so geometry marching stays
// fast; still fully 3D and tile-periodic).
vec3 proc3Warp(vec3 q, float amount, float seed) {
    if (amount <= 1.0e-4) return q;
    const float w = 6.28318530718 * 2.0;
    vec3 n = vec3(sin((q.y + q.z) * w + seed * 1.31),
                  sin((q.z + q.x) * w + seed * 1.73 + 1.7),
                  sin((q.x + q.y) * w + seed * 2.27 + 3.1));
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

// Accent component: 3D fBm threshold calibrated by the accent percentage and
// biased toward crevices. Returns both a binary-ish mask and a normalized
// signed field so the accent blobs participate in the geometric relief.
struct Proc3Accent {
    float mask;
    float sd;
};

Proc3Accent proc3BuildAccent(const ProceduralTextureParamsGpu p, vec3 q,
                             float gapMask, float seed, float bias) {
    vec4 pct = proc3NormalizedPct(p);
    float target = clamp(pct.w * (0.45 + 0.9 * clamp(p.colorD.a, 0.0, 1.5)),
                         0.0, 1.0);
    float freq = max(2.0, floor(clamp(p.extraA.x * 2.0 + 2.0, 2.0, 8.0) + 0.5));
    float n = proc3Wave1(q, freq, seed + 91.0);
    float creviceBias = (0.12 + 0.55 * clamp(p.shapeC.w, 0.0, 1.0) + bias) *
                        gapMask;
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
    f.cellHash = 0.5;
    f.bump = 0.0;
    f.accentBias = 0.0;
    f.sdSolid = 0.2;
    float erg = erosion * 0.06;

    if (fam == 0) { // ── Ground / soil / leaf litter ──────────────────────
        float body = proc3Wave1(wq, max(2.0, rows * 0.7), seed + 21.0);
        f.sdSolid = -(body * 0.55 + 0.10) + f.macro * erg;
        float cells = max(2.0, rows * 0.75);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 5.0);
        f.cellHash = c.hash;
        vec3 pr = vec3(0.20 + 0.20 * c.hash,
                       0.78 * (0.20 + 0.20 * c.hash),
                       0.72 + 0.20 * c.hash2);
        if (sub == 3) { // dead leaves: flattened 3D ellipsoid cards
            pr = vec3(0.32 + 0.10 * c.hash2, 0.07 + 0.04 * c.hash,
                      0.22 + 0.08 * c.hash);
        }
        if (c.hash2 > 0.40) {
            vec3 off = (vec3(c.hash, c.hash2, fract(c.hash * 7.3)) - 0.5) * 0.14;
            float peb = procSdEllipsoid(c.local - off, pr) * 2.2;
            f.sdSolid = min(f.sdSolid, peb - 0.03);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            if (sub == 3) f.bump = max(f.bump, clamp(-peb * 0.5, 0.0, 1.0) * 0.30);
#endif
        }
    } else if (fam == 1) { // ── Grass (3D blades + soil body) ───────────────
        float soil = -(proc3Wave1(wq, max(2.0, rows * 0.5), seed + 23.0) *
                           0.45 + 0.08);
        float cells = max(2.0, rows);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 7.0);
        f.cellHash = c.hash;
        float r = 0.045 + 0.030 * c.hash2;
        vec3 a = vec3((c.hash - 0.5) * 0.20, -0.48,
                      (c.hash2 - 0.5) * 0.20);
        vec3 dir = normalize(vec3(c.hash2 - 0.5, 1.0, c.hash - 0.5));
        vec3 b = a + dir * (0.55 + 0.25 * c.hash);
        float blade = procSdCapsule(c.local, a, b, r) * 2.2;
        f.sdSolid = min(soil, blade);
        if (sub == 1) f.accentBias = 0.12;
    } else if (fam == 2) { // ── Rock (strata + fractured blocks) ────────────
        float layers = sin((q.y * max(2.0, floor(p.shapeD.x + 0.5)) +
                            f.macro * 0.35) * 6.2831853);
        float body = proc3Wave1(wq, max(2.0, rows * 0.7), seed + 27.0);
        f.sdSolid = -(body * 0.55 + layers * 0.10 + 0.10) + f.macro * erg;
        float cells = max(1.0, rows * 0.55);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 9.0);
        f.cellHash = c.hash;
        float crackW = jw * 0.35 + 0.02;
        float gap = 1.0 - smoothstep(0.0, crackW, c.edge);
        f.sdSolid += gap * (0.18 + 0.25 * clamp(p.shapeA.w, 0.0, 1.5));
        if (c.hash2 > 0.45) { // embedded mineral chunk / chipped boulder
            float r = 0.22 + 0.20 * c.hash;
            vec3 off = vec3(0.08 * (c.hash - 0.5), 0.08, 0.0);
            float chunk = procSdEllipsoid(c.local - off,
                                          vec3(r, r * 0.8, r * 0.9)) * 2.0;
            f.sdSolid = min(f.sdSolid, chunk - 0.02);
        }
    } else if (fam == 3) { // ── Sand (3D ripples + coarse grains) ───────────
        float body = proc3Wave1(wq, max(2.0, rows * 0.5), seed + 29.0);
        float phase = (wq.x * rows + wq.y * rows * 0.22 +
                       wq.z * rows * 0.41 + body * 0.55) * 6.2831853;
        float ripple = sin(phase);
        f.sdSolid = -(ripple * 0.26 + body * 0.22 + 0.08) + f.macro * erg;
        float cells = max(2.0, rows * 1.8);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 11.0);
        f.cellHash = c.hash;
        if (sub == 2 || sub == 4 || c.hash2 > 0.72) {
            float r = 0.16 + 0.12 * c.hash;
            float peb = procSdEllipsoid(c.local, vec3(r, r * 0.55, r * 0.8)) *
                        2.4;
            f.sdSolid = min(f.sdSolid, peb - 0.02);
        }
    } else if (fam == 4) { // ── Mud (dried plates + cracks) ─────────────────
        float cells = max(2.0, rows);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 13.0);
        f.cellHash = c.hash;
        float body = proc3Wave1(wq, max(2.0, cells * 0.6), seed + 31.0);
        float br = clamp(bevel + jw * 0.35, 0.01, 0.16);
        float hb = 0.5 - jw * 0.65 - br;
        float plate = procSdRoundBox(c.local, vec3(hb), br) * 2.0;
        plate += body * 0.12 + f.macro * erg;
        f.sdSolid = plate;
        if (sub == 2 || sub == 3) {
            float r = 0.18 + 0.14 * c.hash;
            float stone = procSdEllipsoid(c.local - vec3(0.05, 0.0, 0.0),
                                          vec3(r, r * 0.7, r)) * 2.2;
            if (c.hash2 > 0.55) f.sdSolid = min(f.sdSolid, stone - 0.02);
        }
        if (sub == 0 || sub == 4) f.accentBias = 0.10;
        if (sub == 1) {
            f.sdSolid += (1.0 - smoothstep(0.0, 0.06, c.edge)) * 0.10;
        }
    } else if (fam == 5) { // ── Gravel (packed 3D pebbles) ──────────────────
        float cells = max(2.0, rows);
        vec3 cnt = vec3(cells * max(1.0, aspect * 0.7), cells, cells);
        Proc3Cell c = proc3Cell(wq, cnt, 0, seed + 15.0);
        f.cellHash = c.hash;
        vec3 center = (vec3(c.hash, c.hash2,
                            fract(c.hash * 7.3 + c.hash2)) - 0.5) * 0.18;
        vec3 local = c.local - center;
        float r = 0.30 + 0.14 * c.hash2;
        float angular = clamp(p.shapeD.y, 0.0, 1.0);
        float peb;
        if (sub == 1 || (sub == 3 && c.hash > 0.5)) {
            float br = mix(0.18, 0.05, angular);
            peb = procSdRoundBox(local, vec3(r * 0.62) - br, br) * 2.2;
        } else {
            peb = procSdEllipsoid(local,
                                  vec3(r, r * (0.62 + 0.2 * c.hash),
                                       r * 0.82)) * 2.2;
        }
        f.sdSolid = peb + f.macro * erg * 0.5;
    } else if (fam == 6) { // ── Masonry (3D bricks/blocks + mortar) ─────────
        float cellY = max(2.0, rows);
        float cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
        float cellZ = max(2.0, floor(cellY * 0.55 + 0.5));
        int bond = 1;
        if (sub == 4 || sub == 5 || sub == 6) {
            cellY = max(2.0, rows);
            cellX = max(2.0, rows);
            cellZ = max(2.0, rows);
            bond = 0;
        } else if (sub == 1) {
            cellY = max(2.0, 3.0 * floor(rows / 3.0 + 0.5));
            bond = 2;
        } else if (sub == 3) {
            bond = 0;
        }
        if (bond == 1 && mod(cellY, 2.0) > 0.5) cellY += 1.0;
        if (bond == 2 && mod(cellY, 3.0) > 0.5)
            cellY += 3.0 - mod(cellY, 3.0);
        Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), bond,
                                seed + 17.0);
        f.cellHash = c.hash;
        vec3 local = c.local;
        if (sub == 4 || sub == 5 || sub == 6) { // rubble/cobble/flagstone
            float rr = 0.5 - jw * 0.55;
            float gap = 1.0 - smoothstep(jw * 0.5, jw * 0.5 + 0.08, c.edge);
            float stone = length(local * vec3(1.0, 1.15, 1.0)) - rr;
            if (sub == 6)
                stone = procSdEllipsoid(local, vec3(rr * 1.05, rr * 0.85,
                                                    rr * 1.05));
            f.sdSolid = stone * 2.2 + gap * 0.22 + f.macro * erg;
        } else if (sub == 10) { // hex pavers
            float rr = 0.46 - jw * 0.5;
            float hex = procSdHexPrism(vec3(local.x, local.z, local.y),
                                       vec2(rr, 0.5 - jw * 0.55)) * 2.0;
            f.sdSolid = hex + f.macro * erg;
        } else {
            float br = clamp(bevel, 0.01, 0.10);
            vec3 hb = vec3(0.5 - jw * 0.55 - br,
                           0.5 - jw * (sub == 8 ? 0.80 : 0.55) - br,
                           0.5 - jw * 0.75 - br);
            float brick = procSdRoundBox(local, hb, br) * 2.0;
            brick += max(proc3Wave1(q, max(2.0, rows * 0.6), seed + 37.0),
                         0.0) * erosion * 0.10;
            f.sdSolid = brick;
        }
        if (c.hash2 > 0.72) {
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            float r = 0.12 + 0.10 * c.hash;
            vec3 off = vec3(0.2 * (c.hash - 0.5), 0.15 * (c.hash2 - 0.5), 0.2);
            float chip = procSdEllipsoid(c.local - off,
                                         vec3(r, r * 0.6, r)) * 2.2;
            f.bump = max(f.bump, clamp(-chip * 0.9, 0.0, 1.0) * 0.20);
#endif
        }
    } else if (fam == 7) { // ── Tile / roof / ceramic ──────────────────────
        float cellY = max(1.0, rows);
        float cellX = max(1.0, floor(cellY * max(aspect, 0.5) + 0.5));
        float cellZ = max(1.0, floor(cellY * 0.5 + 0.5));
        int bond = 1;
        if (sub == 6 || sub == 7 || sub == 8 || sub == 9) {
            cellX = cellY;
            cellZ = cellY;
            bond = 0;
        }
        if (sub == 2 || sub == 4) {
            cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
            if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
        }
        if (sub == 0 || sub == 1 || sub == 10 || sub == 12) bond = 0;
        if (bond == 1 && mod(cellY, 2.0) > 0.5) cellY += 1.0;
        Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), bond,
                                seed + 19.0);
        f.cellHash = c.hash;
        vec3 local = c.local;
        float br = clamp(bevel + 0.01, 0.01, 0.14);
        float shape;
        if (sub == 8) { // hex tile prism
            shape = procSdHexPrism(vec3(local.x, local.z, local.y),
                                   vec2(0.44 - jw * 0.4,
                                        0.5 - jw * 0.5)) * 2.0;
        } else if (sub == 2 || sub == 4) { // curved roof barrel
            float radius = 0.46 - jw * 0.3;
            float radial = sqrt(local.x * local.x +
                                local.z * local.z * 0.65);
            shape = max(radial - radius,
                        abs(local.y) - (0.5 - jw * 0.4)) * 2.0;
        } else {
            vec3 hb = vec3(0.5 - jw * 0.55 - br,
                           0.5 - jw * 0.45 - br,
                           0.5 - jw * 0.55 - br);
            shape = procSdRoundBox(local, hb, br) * 2.0;
        }
        shape += f.macro * erg * 0.7;
        if (sub == 6 || sub == 7) { // azulejo: raised 3D star/ring motif
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            vec2 xy = vec2(local.x, local.z);
            float diamond = abs(xy.x) + abs(xy.y) - 0.22;
            float ring = abs(length(xy) - 0.28) - 0.035;
            float pattern = min(diamond, ring) * 2.0;
            f.bump = max(f.bump, clamp(-pattern, 0.0, 1.0) * 0.18);
#endif
        }
        f.sdSolid = shape;
    } else if (fam == 8) { // ── Wood (planks, boards, grain, knots) ────────
        float cellY = max(1.0, rows);
        float cellX = max(1.0, floor(cellY * max(aspect, 0.2) + 0.5));
        float cellZ = max(1.0, floor(cellY * 0.5 + 0.5));
        if (sub == 7) { // raw continuous 3D grain
            vec3 ff = vec3(max(2.0, cellX), max(2.0, cellY * 0.5),
                           max(2.0, cellZ));
            float fiber = proc3Wave(q, ff, seed + 23.0);
            float ring = sin((q.y * p.extraA.y + f.macro * 0.8 +
                              fiber * 0.5) * 6.2831853);
            f.sdSolid = -(ring * 0.22 + fiber * 0.28 + 0.08);
            Proc3Cell c = proc3Cell(wq, vec3(max(2.0, rows * 0.5)), 0,
                                    seed + 21.0);
            f.cellHash = c.hash;
            if (c.hash2 > 0.78) {
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                float knot = procSdTorus(vec3(c.local.x, c.local.z,
                                              c.local.y),
                                         vec2(0.22, 0.06)) * 2.2;
                f.bump = max(f.bump, clamp(-knot, 0.0, 1.0) * 0.25);
#endif
            }
        } else if (sub == 8) { // hex wood tiles
            Proc3Cell c = proc3Cell(wq, vec3(max(1.0, rows)), 0,
                                    seed + 19.0);
            f.cellHash = c.hash;
            f.sdSolid = procSdHexPrism(vec3(c.local.x, c.local.z, c.local.y),
                                       vec2(0.44 - jw * 0.4,
                                            0.5 - jw * 0.5)) * 2.0;
            f.sdSolid += f.macro * erg * 0.5;
        } else {
            if (sub == 1) { float t = cellX; cellX = cellY; cellY = t; }
            Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), 0,
                                    seed + 19.0);
            f.cellHash = c.hash;
            vec3 local = c.local;
            float br = clamp(bevel, 0.01, 0.10);
            vec3 hb = vec3(0.5 - jw * 0.7 - br,
                           0.5 - jw * 0.55 - br,
                           0.5 - jw * 0.75 - br);
            float plank = procSdRoundBox(local, hb, br) * 2.0;
            vec3 ff = vec3(max(2.0, floor(p.extraA.y * 0.5 + 0.5)),
                           max(2.0, floor(cellY * 0.5)),
                           max(2.0, floor(cellZ)));
            float fiber = proc3Wave(
                vec3(local.x * 2.0, c.cell.y, c.cell.z),
                vec3(2.0, ff.y, ff.z), seed + 29.0);
            plank += fiber * 0.035;
            f.sdSolid = plank + f.macro * erg * 0.4;
            if (c.hash2 > 0.82) { // knot boss
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                float r = 0.12 + 0.08 * c.hash;
                vec3 off = vec3(0.15 * (c.hash - 0.5), 0.0, 0.12);
                float knot = procSdEllipsoid(local - off,
                                             vec3(r * 1.5, r, r)) * 2.2;
                f.bump = max(f.bump, clamp(-knot, 0.0, 1.0) * 0.22);
#endif
            }
        }
    } else if (fam == 9) { // ── Bark (ridges, plates, furrows) ─────────────
        float cols = max(2.0, rows);
        float rowsY = max(1.0, floor((sub == 4 ? rows * 0.5 : rows * 0.35) +
                                     0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cols, rowsY, cols), 0, seed + 23.0);
        f.cellHash = c.hash;
        if (sub == 4) { // pine plate bark: rounded 3D plates
            float br = clamp(bevel, 0.02, 0.14);
            float hb = 0.5 - jw * 0.5 - br;
            float plate = procSdRoundBox(c.local, vec3(hb), br) * 2.0;
            f.sdSolid = plate + f.macro * erg * 0.5;
        } else { // vertical ridge capsules + deep furrows
            float r = 0.20 + 0.14 * c.hash;
            if (sub == 2) r *= 0.78;
            vec3 center = c.local - vec3((c.hash - 0.5) * 0.12, 0.0,
                                         (c.hash2 - 0.5) * 0.12);
            float ridge = procSdVerticalCapsule(center, 0.58, r) * 2.0;
            if (sub == 2) ridge += clamp(f.macro, -1.0, 1.0) * 0.15;
            if (sub == 1) ridge -= 0.05;
            float crack = 1.0 - smoothstep(0.0, jw * 0.6 + 0.02, c.edge);
            ridge += crack * (0.10 + 0.18 * clamp(p.shapeA.w, 0.0, 1.5));
            f.sdSolid = ridge + f.macro * erg * 0.6;
        }
        if (sub == 3) f.accentBias = 0.12;
    } else if (fam == 10) { // ── Metal / tech ───────────────────────────────
        float cells = max(1.0, rows);
        if (sub == 0) { // brushed streaks
            float fz = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
            float streak = proc3Wave(q, vec3(3.0, 2.0, fz), seed + 11.0);
            f.sdSolid = -(streak * 0.16 + 0.10) + f.macro * erg * 0.4;
        } else if (sub == 8) { // diamond tread plate
            float cn = max(2.0, cells * 1.5);
            Proc3Cell c = proc3Cell(wq, vec3(cn), 0, seed + 25.0);
            f.cellHash = c.hash;
            vec2 r = vec2(c.local.x * 0.65 + c.local.z * 0.75,
                          -c.local.x * 0.75 + c.local.z * 0.65);
            float br = 0.06;
            float loz = procSdRoundBox(vec3(r.x, r.y, c.local.y),
                                       vec3(0.20 - br, 0.085 - br, 0.38),
                                       br) * 2.0;
            float plate = -0.32;
            f.sdSolid = min(plate, loz);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.bump = max(f.bump, clamp(-loz, 0.0, 1.0) * 0.45);
#endif
        } else if (sub == 9) { // rusted steel with corrosion pits
            float plate = -0.30 + f.macro * 0.04 +
                          proc3Wave1(wq, max(2.0, cells), seed + 27.0) * 0.05;
            float rc = max(2.0, cells * 1.5);
            Proc3Cell c = proc3Cell(wq, vec3(rc), 0, seed + 29.0);
            f.cellHash = c.hash;
            float r = 0.20 + 0.12 * c.hash2;
            float pit = procSdSphere(c.local, r) * 2.4;
            f.sdSolid = max(plate, -pit);
            if (c.hash > 0.45)
                f.sdSolid = max(f.sdSolid,
                                -procSdEllipsoid(c.local,
                                                 vec3(r, r * 0.7, r)) * 2.0);
            f.accentBias = 0.15;
        } else if (sub == 10) { // plastic mesh with real through-holes
            float plate = -0.26;
            float cn = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cn), 0, seed + 31.0);
            f.cellHash = c.hash;
            float hole = procSdRoundBox(c.local, vec3(0.28, 0.28, 0.5),
                                        0.06) * 2.0;
            f.sdSolid = max(plate, -hole);
        } else { // riveted plates / panels / greeble / armor
            float cellY = max(1.0, cells);
            float cellX = max(1.0, floor(cellY * max(aspect, 0.5) + 0.5));
            float cellZ = max(1.0, floor(cellY * 0.7 + 0.5));
            if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
            Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), 1,
                                    seed + 33.0);
            f.cellHash = c.hash;
            float br = clamp(bevel, 0.01, 0.10);
            vec3 hb = vec3(0.5 - jw * 0.7 - br,
                           0.5 - jw * 0.7 - br,
                           0.5 - jw * 0.7 - br);
            float plate = procSdRoundBox(c.local, hb, br) * 2.0;
            f.sdSolid = plate + f.macro * erg * 0.4;
            if (sub == 2) { // rivets near corners (true 3D sphere bosses)
                vec3 rp = vec3(abs(c.local.x) - 0.30,
                               abs(c.local.y) - 0.30,
                               abs(c.local.z) - 0.30);
                float rv = procSdSphere(rp, 0.075) * 2.2;
                f.sdSolid = min(f.sdSolid, rv - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.bump = max(f.bump, clamp(-rv, 0.0, 1.0) * 0.35);
#endif
            } else if (sub == 4 || sub == 5 || sub == 6 || sub == 7) {
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                float bar = procSdRoundBox(c.local - vec3(0.0, 0.05, 0.0),
                                           vec3(0.28, 0.08, 0.34),
                                           0.04) * 2.2;
                f.bump = max(f.bump, clamp(-bar, 0.0, 1.0) * 0.28);
#endif
            }
        }
    } else if (fam == 11) { // ── Coating / plaster / floor ──────────────────
        float cells = max(1.0, rows);
        if (sub == 3) { // asphalt aggregate
            float plate = -(0.18 + f.macro * 0.07);
            float ac = max(2.0, floor(p.shapeC.x * 0.7 + 0.5));
            Proc3Cell c = proc3Cell(wq, vec3(ac), 0, seed + 35.0);
            f.cellHash = c.hash;
            float r = 0.25 + 0.13 * c.hash;
            float stone = procSdEllipsoid(c.local, vec3(r, r * 0.65,
                                                        r * 0.85)) * 2.0;
            f.sdSolid = min(plate, stone - 0.04);
        } else if (sub == 5) { // terrazzo chips
            float plate = -0.18 + f.macro * 0.04;
            float ac = max(2.0, cells * 1.5);
            Proc3Cell c = proc3Cell(wq, vec3(ac), 0, seed + 37.0);
            f.cellHash = c.hash;
            float r = 0.16 + 0.12 * c.hash2;
            float chip = procSdEllipsoid(c.local, vec3(r, r * 0.65, r)) * 2.2;
            f.sdSolid = min(plate, chip);
        } else if (sub == 7) { // pavement stones
            float cellY = max(2.0, rows);
            if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
            float cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
            Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellY), 1,
                                    seed + 39.0);
            f.cellHash = c.hash;
            float br = clamp(bevel + 0.02, 0.01, 0.12);
            float slab = procSdRoundBox(c.local,
                                        vec3(0.5 - jw * 0.65 - br), br) * 2.0;
            f.sdSolid = slab + f.macro * erg;
        } else {
            float body = proc3Wave1(wq, max(2.0, cells * 0.7), seed + 41.0);
            float det = proc3Wave1(wq, max(2.0, cells * 1.7), seed + 43.0);
            float h = -(body * 0.42 + det * 0.16 + 0.10);
            if (sub == 2 || sub == 6) { // cracked plaster / peeling paint
                float cc = max(2.0, cells);
                Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 45.0);
                f.cellHash = c.hash;
                float crack = 1.0 - smoothstep(0.0, jw * 0.9 + 0.025,
                                               c.edge);
                h += crack * (0.16 + 0.22 * clamp(p.shapeA.w, 0.0, 1.5));
            }
            if (sub == 8) { // concrete pores
                float pc = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
                Proc3Cell c = proc3Cell(q, vec3(pc), 0, seed + 47.0);
                f.cellHash = c.hash;
                float pore = procSdSphere(c.local,
                                          0.16 + 0.10 * c.hash) * 2.4;
                h = max(h, -pore);
            }
            f.sdSolid = h + f.macro * erg * 0.4;
        }
    } else { // ── Organic / crystal / abstract ──────────────────────────
        float cells = max(1.0, rows);
        if (sub == 0) {
            float phase = (wq.x * 2.0 + wq.y * 0.5 * aspect +
                           wq.z * 0.35 + f.macro * 0.5) * 6.2831853;
            f.sdSolid = -(sin(phase) * 0.30 + f.macro * 0.10 + 0.08);
        } else if (sub == 3) {
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 49.0);
            f.cellHash = c.hash;
            float r = 0.44 + 0.10 * c.hash;
            float blob = procSdEllipsoid(c.local, vec3(r, r * 0.85, r)) * 2.0;
            f.sdSolid = blob + f.macro * 0.10;
        } else if (sub == 4) { // lava crust plates + glowing fissures
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 51.0);
            f.cellHash = c.hash;
            float br = clamp(bevel + 0.02, 0.01, 0.12);
            float plate = procSdRoundBox(c.local,
                                         vec3(0.5 - jw * 0.55 - br), br) * 2.0;
            plate += f.macro * 0.10 +
                     proc3Wave1(wq, cc * 1.5, seed + 53.0) * 0.05;
            f.sdSolid = plate;
            f.accentBias = 0.35;
        } else if (sub == 5 || sub == 6) { // crystal shards
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 55.0);
            f.cellHash = c.hash;
            vec3 local = c.local;
            float facet = max(max(abs(local.x), abs(local.y)), abs(local.z)) -
                          (0.38 + 0.08 * c.hash);
            vec3 d = abs(local) * vec3(1.0, 1.15, 0.85);
            float diag = (d.x + d.y + d.z) * 0.57735027 -
                         (0.36 + 0.08 * c.hash2);
            f.sdSolid = max(facet, diag) * 2.2 + f.macro * erg * 0.4;
        } else if (sub == 7) { // marble vein slab
            float vein = sin((wq.x * cells * 1.5 + wq.y * aspect * 2.0 +
                              wq.z * 0.7 + f.macro * 1.2) * 6.2831853);
            f.sdSolid = -(vein * 0.12 + f.macro * 0.08) + 0.04;
        } else if (sub == 8) { // plaid woven bars
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 57.0);
            f.cellHash = c.hash;
            vec3 local = c.local;
            float barX = procSdRoundBox(local,
                                        vec3(0.5 - jw * 0.4, 0.16, 0.16),
                                        0.05);
            float barY = procSdRoundBox(local,
                                        vec3(0.16, 0.5 - jw * 0.4, 0.16),
                                        0.05);
            float barZ = procSdRoundBox(local,
                                        vec3(0.16, 0.16, 0.5 - jw * 0.4),
                                        0.05);
            f.sdSolid = min(barX, min(barY, barZ)) * 2.2;
        } else if (sub == 9) { // concentric rings (torus cross-sections)
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 59.0);
            f.cellHash = c.hash;
            float ring = abs(length(c.local * vec3(1.0, 0.85, 1.0)) -
                             (0.22 + 0.16 * c.hash)) - 0.09;
            f.sdSolid = ring * 2.2;
        } else { // cellular / wavy abstract
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 61.0);
            f.cellHash = c.hash;
            if (sub == 2) {
                float wave = sin((wq.x * cells + wq.y * cells * 0.4 +
                                  wq.z * cells * 0.6 + f.macro * 0.7) *
                                 6.2831853);
                f.sdSolid = -(wave * 0.26 +
                              proc3Wave1(wq, cc, seed + 63.0) * 0.12 +
                              0.08);
            } else {
                float r = 0.36 + 0.12 * c.hash;
                float blob = procSdEllipsoid(c.local, vec3(r, r * 0.85, r)) *
                             2.2;
                f.sdSolid = blob + f.macro * erg * 0.4;
            }
        }
    }

    // Accent component depends on the structural gap layout, so it is built
    // after the family geometry.
    float gapMask = smoothstep(-0.02, 0.05, f.sdSolid);
    Proc3Accent acc = proc3BuildAccent(p, q, gapMask, seed, f.accentBias);
    f.sdAccent = acc.sd;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.gapEstimate = gapMask;
    f.accentMask = acc.mask;
    if (fam == 4 && (sub == 0 || sub == 4)) { // wet mud/slurry puddles
        f.accentMask = max(f.accentMask, acc.mask);
    }
    if (fam == 12 && sub == 4) { // lava fissures glow along joints
        vec4 pct = proc3NormalizedPct(p);
        f.accentMask = max(f.accentMask,
                           smoothstep(0.0, 0.08, gapMask) *
                               clamp(pct.w * 4.0, 0.0, 1.0));
    }
    f.gapEstimate = clamp(f.gapEstimate, 0.0, 1.0);
    f.accentMask = clamp(f.accentMask, 0.0, 1.0);
    if (f.bump < 0.0) f.bump = 0.0;
#endif
    return f;
}

// ── Shared composition / output ──────────────────────────────────────────

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
float proc3ReliefField(const ProceduralTextureParamsGpu p,
                       const Proc3Fields f) {
    float sdCombined = min(f.sdSolid, f.sdAccent * 0.72 + 0.015);
    float r = clamp(-sdCombined * 1.65, -1.0, 1.0);
    float bumpAmt = clamp(p.shapeD.w, 0.0, 2.0) *
                    clamp(p.shapeB.w, 0.0, 2.0);
    r = clamp(r + f.bump * (0.35 + 0.65 * f.bump) *
                    clamp(bumpAmt, 0.0, 1.5),
              -1.0, 1.0);
    return r;
}

vec4 proc3ComponentWeights(const ProceduralTextureParamsGpu p,
                           const Proc3Fields f) {
    vec4 pct = proc3NormalizedPct(p);
    float organic = clamp(p.componentB.x, 0.0, 1.0);
    // Secondary share is selected inside the solid area by a 3D cell/noise
    // selector. The explicit percentage sets the threshold; organicBlend
    // widens the transition so biomes/grounds mix organically.
    float ratio = pct.y / max(pct.x + pct.y, 1.0e-4);
    float fieldSel = clamp(f.cellHash * 0.55 +
                               (0.5 + 0.5 * f.macro) * 0.25 +
                               (0.5 + 0.5 * f.gapEstimate) * 0.20,
                           0.0, 1.0);
    float spread = mix(0.015, 0.28, organic);
    float sec = smoothstep(1.0 - ratio - spread,
                           1.0 - ratio + spread, fieldSel);
    float joint = smoothstep(0.0, 0.10, f.gapEstimate) *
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

// True 3D material solid SDF in world metres. Negative inside the structural
// solid components (primary/secondary solids plus accent blobs), positive in
// the joint/gap/void space between them. This is the field used by the
// raymarcher's CSG composition with the base terrain: unioning/clipping it in
// a shell around the base surface produces real protruding component geometry
// and carved joints that change silhouettes and cast shadows, instead of a
// scalar surface-height offset.
float procMaterial3DSolidWorld(const ProceduralTextureParamsGpu p, const vec3 q,
                               const float tileWorld) {
    Proc3Fields f = proc3FamilyFields(p, q);
    float sd = min(f.sdSolid, f.sdAccent);
    float rows = max(1.0, floor(p.shapeA.x + 0.5));
    float aspect = clamp(p.shapeA.y, 0.2, 4.0);
    float cells = max(rows * max(aspect, 1.0), 2.0);
    // Conservative world scaling: keep the field approximately 1-Lipschitz
    // while preserving the zero set of the 3D component composition.
    float worldScale = max(tileWorld, 1.0e-6) / (4.0 * cells);
    return sd * worldScale;
}

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
// Signed relief field in [-1,1] (slice/preview and legacy scalar helpers).
// Positive values move outward, negative values recess. The ray-marched solid
// path uses procMaterial3DSolidWorld() with real CSG instead of this scalar
// helper.
float procMaterial3DField(const ProceduralTextureParamsGpu p, const vec3 q) {
    Proc3Fields f = proc3FamilyFields(p, q);
    return proc3ReliefField(p, f);
}

float procMaterial3DHeight(const ProceduralTextureParamsGpu p, const vec3 q) {
    return clamp(0.5 + 0.5 * procMaterial3DField(p, q), 0.0, 1.0);
}

// Full world-space material evaluation: volume components selected by the
// profile percentages produce albedo/roughness/AO plus the signed relief.
// The family/geometry composition is evaluated exactly once here and reused
// for component weights, relief and every colour/roughness term.
Proc3Sample procEvaluateMaterial3D(const ProceduralTextureParamsGpu p,
                                   const vec3 q) {
    Proc3Fields f = proc3FamilyFields(p, q);
    vec4 w = proc3ComponentWeights(p, f);
    float relief = proc3ReliefField(p, f);

    float seed = float(p.header.w % 100000u);
    float detail = proc3Fbm(q, max(2.0, floor(p.shapeB.x + 0.5)), 2,
                            seed + 7.0);
    // One periodic analytic wave supplies the grain channel instead of a
    // second independent 2-octave 3D fBm (four fBm octaves per shaded
    // contribution were the dominant procedural shading cost).
    float grain = proc3Wave1(q, max(2.0, floor(p.shapeC.x * 0.35 + 0.5)),
                             seed + 11.0);

    float jitter = (f.cellHash - 0.5) *
                   clamp(p.extraA.w, 0.0, 2.0) * 0.40;
    vec3 c0 = p.colorA.rgb * (1.0 + jitter * 0.35 + f.macro * 0.10);
    vec3 c1 = p.colorB.rgb * (1.0 - jitter * 0.25 + detail * 0.08);
    vec3 c2 = p.colorC.rgb * (0.90 + 0.20 * (0.5 + 0.5 * detail));
    vec3 c3 = p.colorD.rgb * (0.90 + 0.20 * (0.5 + 0.5 * f.macro));

    float colorVar = clamp(p.colorA.w, 0.0, 1.0);
    c0 = mix(c0, c1, clamp(max(f.macro, 0.0) * colorVar * 0.25, 0.0, 0.25));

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
    albedo *= 1.0 + clamp(p.shapeD.z, 0.0, 1.0) * edgeNear * 0.12;

    float micro = clamp(p.surfaceB.y, 0.0, 1.0);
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
                clamp(p.surfaceA.w * 0.85, 0.0, 0.9));
    rough = clamp(rough, 0.02, 1.0);

    float aoStrength = clamp(p.surfaceB.x, 0.0, 1.0);
    float cavity = w.z * (0.55 + 0.35 * clamp(p.shapeA.w, 0.0, 1.5)) +
                   pore * clamp(p.shapeC.y, 0.0, 1.0) * 0.25;
    float ao = clamp(1.0 - aoStrength * cavity, 0.15, 1.0);

    albedo *= 1.0 - clamp(p.surfaceA.w, 0.0, 1.0) * 0.30;
    albedo = mix(albedo, p.colorB.rgb, clamp(p.surfaceB.w * 0.10, 0.0, 0.15));
    albedo = clamp(albedo, 0.0, 1.0);

    Proc3Sample s;
    s.relief = relief;
    s.height = clamp(0.5 + 0.5 * relief, 0.0, 1.0);
    s.albedo = albedo;
    s.roughness = rough;
    s.ao = ao;
    s.primaryWeight = w.x;
    s.secondaryWeight = w.y;
    s.jointWeight = w.z;
    s.accentWeight = w.w;
    return s;
}
#endif // OCTREE_PROCEDURAL_GEOMETRY_ONLY (shading-only evaluator)

#endif // PROCEDURAL_MATERIAL_3D_GLSL
