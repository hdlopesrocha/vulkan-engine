#ifndef PROCEDURAL_TEXTURE_FIELDS_GLSL
#define PROCEDURAL_TEXTURE_FIELDS_GLSL

// Coherent procedural texture evaluator for every source material family.
// One call returns the height, linear albedo and base roughness of a texel;
// the normal/AO stage differentiates the stored height field so all five
// material arrays describe the exact same surface. Every noise term uses
// integer frequencies from ProceduralNoise.glsl, so all patterns tile exactly.

#include "../../ssbo/ProceduralTextureParams.glsl"
#include "../noise/ProceduralNoise.glsl"
#include "ProceduralSdf.glsl"

struct ProcTexSample {
    float height;      // raw height in [0,1], neutral 0.5
    vec3 albedo;       // linear RGB
    float roughness;   // [0.02,1]
    float ao;          // SDF cavity occlusion in [0,1], 1 = open
};

float procTexSeed(const ProceduralTextureParamsGpu p) {
    return float(p.header.w % 100000u);
}

vec3 procColorJitter(vec3 c, float jitter, float amount, float seed) {
    return clamp(c * (1.0 + (jitter - 0.5) * amount * 0.55), 0.0, 1.0);
}

float procHueValue(float cellHash, float hueJitter) {
    return (cellHash - 0.5) * hueJitter;
}

float procFaceValue(float h) { return 0.86 + 0.28 * fract(h * 3.7); }
// Rotate an RGB colour around the neutral gray axis (used for subtle
// per-tile accent variation without discarding the user's base colour).
vec3 procShiftHue(vec3 c, float angle) {
    const vec3 axis = vec3(0.57735027);
    const float ca = cos(angle);
    const float sa = sin(angle);
    return c * ca + cross(axis, c) * sa + axis * dot(axis, c) * (1.0 - ca);
}
float macroGrain(float g) { return (g - 0.5) * 0.35; }
float grains(float g, float er) { return g * (0.6 + 0.6 * er); }
float buildRough(float base, float spark, float gloss, float wet, float w) {
    return clamp(base - gloss * 0.25 - wet * w * 0.3, 0.02, 1.0);
}
float microCheck(float grain, float micro) { return (0.5 + 0.5 * grain) * (0.7 + 0.3 * micro); }
float wildWet(float w) { return clamp(w, 0.0, 1.0); }
float glazeMix(float g) { return clamp(g, 0.0, 1.0); }

// Periodic anisotropic Voronoi (different cell counts on X/Y). Returns f1 as
// distance in cell units, edge as F2-F1, cellHash/2 as secondary hash.
ProcVoronoi procTileVoronoiAniso(vec2 uv, float cellsX, float cellsY,
                                 float jitter, float seed,
                                 out float cellHash2) {
    const float px = max(1.0, floor(cellsX + 0.5));
    const float py = max(1.0, floor(cellsY + 0.5));
    const vec2 q = uv * vec2(px, py);
    const vec2 base = floor(q);
    float f1 = 8.0;
    float f2 = 8.0;
    float id = 0.0;
    float id2 = 0.0;
    const float jit = clamp(jitter, 0.0, 1.0);
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            const vec2 cell = base + vec2(float(i), float(j));
            const vec2 wrapped = vec2(mod(cell.x, px), mod(cell.y, py));
            const vec2 h = vec2(procHash2(wrapped + vec2(11.7, 3.3), seed),
                                procHash2(wrapped + vec2(5.1, 19.4), seed + 7.0));
            const vec2 full = vec2(procHash2(wrapped + vec2(2.3, 8.8), seed + 13.0),
                                   procHash2(wrapped + vec2(9.2, 1.7), seed + 19.0));
            const vec2 site = cell + 0.5 + (h - 0.5) * jit;
            const vec2 d = q - site;
            // Anisotropic distance compensates the pixel-space cell aspect so
            // cells keep roughly isotropic visual roundness.
            const float dist = length(d / vec2(1.0, 1.0));
            if (dist < f1) {
                f2 = f1;
                f1 = dist;
                id = full.x;
                id2 = full.y;
            } else if (dist < f2) {
                f2 = dist;
            }
        }
    }
    ProcVoronoi v;
    v.f1 = f1;
    v.f2 = f2;
    v.edge = max(f2 - f1, 0.0);
    v.cellHash = id;
    cellHash2 = id2;
    return v;
}

// Tileable 2D value noise in [0,1] (smooth cell interpolation).
float procTileValue(vec2 uv, float period, float seed) {
    const float per = max(1.0, floor(period + 0.5));
    const vec2 p = uv * per;
    const vec2 i = floor(p);
    const vec2 f = fract(p);
    const vec2 u = f * f * (3.0 - 2.0 * f);
    const vec2 i0 = mod(i, vec2(per));
    const vec2 i1 = mod(i + vec2(1.0), vec2(per));
    const float a = procHash2(i0, seed);
    const float b = procHash2(vec2(i1.x, i0.y), seed);
    const float c = procHash2(vec2(i0.x, i1.y), seed);
    const float d = procHash2(i1, seed);
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

// Soft rectangular grid cell information for brick/tile/plank layouts.
struct ProcGrid {
    vec2 local;   // f in [0,1) inside the cell
    float edge;   // distance to nearest joint in cell-height units
    float hash;   // per-cell hash
    float hash2;
};

ProcGrid procGridCell(vec2 uv, float cellsY, float aspect, int offsetMode,
                      float jitter, float seed) {
    const float rows = max(1.0, floor(cellsY + 0.5));
    const float cols = max(1.0, floor(rows * max(aspect, 0.05) + 0.5));
    float y = uv.y * rows;
    float rowF = floor(y);
    float fy = fract(y);
    float xoff = 0.0;
    if (offsetMode == 1) xoff = mod(rowF, 2.0) * 0.5;
    else if (offsetMode == 2) xoff = 0.5 * (1.0 - cos(fy * 6.2831853)) * 0.5;
    else if (offsetMode == 3) xoff = mod(rowF, 3.0) / 3.0;
    float x = uv.x * cols + xoff;
    float colF = floor(x);
    float fx = fract(x);
    ProcGrid g;
    // Small deterministic jitter inside irregular masonry cells.
    vec2 c = vec2(mod(colF, cols), mod(rowF, rows));
    float jx = (procHash2(c + vec2(3.1, 7.7), seed) - 0.5) * jitter * 0.15;
    float jy = (procHash2(c + vec2(11.3, 2.9), seed + 5.0) - 0.5) * jitter * 0.15;
    fx = clamp(fx + jx, 0.0, 1.0);
    fy = clamp(fy + jy, 0.0, 1.0);
    g.local = vec2(fx, fy);
    // Horizontal distance (cell heights) and vertical distance (cell widths).
    const float dx = min(fx, 1.0 - fx) / max(aspect, 0.05);
    const float dy = min(fy, 1.0 - fy);
    g.edge = min(dx, dy);
    g.hash = procHash2(c, seed + 17.0);
    g.hash2 = procHash2(c, seed + 31.0);
    return g;
}

// Irregular Voronoi cell lookup for flagstone/cobble/rubble masonry.
ProcGrid procVoronoiCell(vec2 uv, float cells, float aspect, float jitter,
                         float seed) {
    float x = uv.x * max(aspect, 0.05);
    float h2 = 0.5;
    ProcVoronoi v = procTileVoronoiAniso(vec2(x, uv.y), cells, cells, jitter,
                                         seed, h2);
    ProcGrid g;
    g.local = vec2(v.f1, v.f1);
    g.edge = v.edge;
    g.hash = v.cellHash;
    g.hash2 = h2;
    return g;
}

// Herringbone approximation: diagonal 2:1 dominoes whose orientation
// alternates across the stair pattern.
ProcGrid procHerringboneCell(vec2 uv, float cells, float aspect, float jitter,
                             float seed) {
    const float s = max(1.0, floor(cells + 0.5));
    vec2 q = uv * s;
    vec2 r = vec2((q.x + q.y) * 0.5, (q.x - q.y) * 0.5);
    vec2 cell = floor(r);
    vec2 f = fract(r);
    float parity = mod(cell.x + cell.y, 2.0);
    if (parity > 0.5) f = f.yx;
    ProcGrid g;
    g.local = f;
    const float a = max(aspect, 0.5) * 0.6;
    const float dx = min(f.x, 1.0 - f.x) / a;
    const float dy = min(f.y, 1.0 - f.y);
    g.edge = min(dx, dy);
    g.hash = procHash2(cell, seed + 13.0);
    g.hash2 = procHash2(cell, seed + 29.0);
    return g;
}

// Basket-weave: blocks of 2x2 sub-planks alternating horizontal/vertical.
ProcGrid procBasketCell(vec2 uv, float cells, float jitter, float seed) {
    const float s = max(1.0, floor(cells + 0.5));
    vec2 q = uv * s;
    vec2 block = floor(q / 2.0);
    vec2 inBlock = mod(q, 2.0);
    float orient = mod(block.x + block.y, 2.0);
    vec2 f;
    vec2 brick;
    if (orient < 0.5) {
        // Two horizontal 2:1 bricks stacked in the block.
        f = vec2(inBlock.x * 0.5, fract(inBlock.y));
        brick = vec2(0.0, floor(inBlock.y));
    } else {
        // Two vertical 1:2 bricks side by side in the block.
        f = vec2(fract(inBlock.x), inBlock.y * 0.5);
        brick = vec2(floor(inBlock.x), 1.0);
    }
    ProcGrid g;
    g.local = f;
    float dx = min(f.x, 1.0 - f.x);
    float dy = min(f.y, 1.0 - f.y);
    g.edge = min(dx, dy);
    vec2 brickId = block * 2.0 + brick + vec2(orient * 17.0, 0.0);
    g.hash = procHash2(brickId, seed + 11.0);
    g.hash2 = procHash2(brickId + vec2(0.0, 7.0), seed + 23.0);
    return g;
}

// Common joint mask / brick face evaluator shared by masonry and tile.
struct ProcFace {
    float jointMask;  // 1 at joint, 0 on face
    float bevelMask;  // 0 at center, 1 near edges
    float faceHeight; // 0..1
    vec3 albedo;
    float roughness;
    float ao;
};

ProcFace procEvaluateFace(ProcGrid g, float jointWidth, float bevel,
                          float jointDepth, float erosion, float porosity,
                          float crackAmount, float mossAmount,
                          float edgeWear, float hueJitter, float colorVar,
                          float secondaryMix, float jointTint, float accentAmt,
                          vec3 primary, vec3 secondary, vec3 jointColor,
                          vec3 accent, float grainScale, float worm,
                          float detailScale, float seed, float roughBase) {
    ProcFace f;
    const float jw = clamp(jointWidth, 0.005, 0.35);
    const float bevelAmt = clamp(bevel, 0.0, 1.0) * 0.18;
    const float edge = g.edge;
    f.jointMask = 1.0 - smoothstep(jw, jw + 0.02 + bevelAmt * 0.45, edge);
    f.bevelMask = 1.0 - smoothstep(jw + 0.01, jw + bevelAmt + 0.015, edge);
    // Brick face height: per-brick offset + smooth bevel + erosion chips.
    const float chip = procTileFbm(vec2(g.local) * detailScale + vec2(seed),
                                   3.0 + detailScale * 0.2, 3, 0.5, 2.0,
                                   seed + 3.0);
    const float edgeChip = max(chip, 0.0) * erosion * (0.4 + f.bevelMask);
    f.faceHeight = clamp(0.80 + (g.hash - 0.5) * 0.16 +
                         (procHash2(g.local * 7.0 + seed, seed + 5.0) - 0.5) *
                             hueJitter * 0.10 -
                         edgeChip * 0.30,
                         0.15, 0.98);
    // Face colour: per-brick hue variation + low-frequency weathering.
    const float macro = procTileValue(g.local + vec2(seed * 0.01), 4.0,
                                      seed + 7.0);
    const float secMix = smoothstep(0.35, 0.75,
                                    secondaryMix * 0.65 + macro * 0.55 +
                                        (g.hash2 - 0.5) * 0.35);
    vec3 c = mix(primary, secondary, clamp(secMix * colorVar +
                                             (g.hash - 0.5) * hueJitter * 0.35,
                                             0.0, 1.0));
    c = procColorJitter(c, g.hash2, hueJitter, seed);
    // Erosion / exposed edge lightening.
    c = mix(c, c * 1.20 + vec3(0.03), clamp(edgeWear * f.bevelMask, 0.0, 1.0));
    // Pores/pits and fine grain.
    const float grain = procTileFbm(vec2(g.local) * grainScale, grainScale,
                                    2, 0.5, 2.0, seed + 11.0);
    c *= 0.92 + 0.16 * (grain * 0.5 + 0.5);
    const float pit = procTileVoronoi(vec2(g.local) * 8.0, 8.0, 0.8,
                                      seed + 17.0).f1;
    const float pore = 1.0 - smoothstep(0.05, 0.22, pit);
    c *= 1.0 - pore * porosity * 0.28;
    // Junction tint and moss/lichen/glue accents.
    c = mix(c, jointColor, clamp(f.jointMask * jointTint, 0.0, 1.0));
    const float mossNoise = procTileFbm(vec2(g.local) * 3.0 + vec2(seed),
                                        3.0, 3, 0.55, 2.0, seed + 23.0);
    const float mossMask = smoothstep(0.30, 0.72,
                                      mossAmount * 0.9 + mossNoise * 0.65 +
                                          f.jointMask * 0.25);
    c = mix(c, accent, clamp(mossMask * accentAmt, 0.0, 1.0));
    f.albedo = clamp(c, 0.0, 1.0);
    // Base roughness: per-brick variation + joints/grain.
    f.roughness = clamp(roughBase + (g.hash - 0.5) * 0.12 +
                            grain * 0.06 + f.jointMask * 0.10 +
                            pore * 0.15 - edgeWear * f.bevelMask * 0.08,
                        0.02, 1.0);
    f.ao = 1.0 - f.jointMask * jointDepth * 0.65 - pore * 0.25;
    return f;
}

// ── Ground ──────────────────────────────────────────────────────────────
ProcTexSample procGround(const ProceduralTextureParamsGpu p, vec2 uv,
                         vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    const float macroF = max(1.0, floor(p.extraA.x * 2.0 + 0.5));
    const float detailF = max(1.0, floor(p.shapeB.x + 0.5));
    const float grainF = max(2.0, floor(p.shapeC.x + 0.5));
    // Continuous 3D soil body: the fBm is sampled in a volumetric field (a
    // fixed depth slice of a periodic 3D noise) instead of a flat 2D pattern.
    const float macro = procSliceFbm(wuv, macroF, 0.37, 4, seed + 3.0);
    const float mid = procSliceFbm(wuv, detailF, 0.63, 3, seed + 11.0);
    const float grain = procSliceFbm(uv, grainF, 0.81, 3, seed + 19.0);
    const float pits = procTileVoronoi(uv, grainF * 0.75, p.extraA.z,
                                       seed + 29.0).f1;
    float h = 0.46 + macro * 0.16 + mid * 0.10 + grain * 0.03;
    // Embedded clods/pebbles: real 3D ellipsoids on a periodic lattice. The
    // top cap (not a 2D circle mask) supplies the relief and the flanks feed
    // the cavity AO below.
    const float clodCells = max(2.0, floor(grainF * 0.55 + 0.5));
    const vec2 clodCell = floor(uv * clodCells);
    const vec2 clodJitter = vec2(procHash2(clodCell, seed + 37.0),
                                 procHash2(clodCell + vec2(7.1, 3.7),
                                           seed + 41.0)) - 0.5;
    const vec2 clodLocal = fract(uv * clodCells) - 0.5 - clodJitter * 0.22;
    const float clodH = procHash2(clodCell + vec2(2.3, 9.1), seed + 43.0);
    const vec3 clodR = vec3(0.24 + 0.10 * clodH,
                            0.22 + 0.10 * fract(clodH * 7.0),
                            0.07 + 0.11 * fract(clodH * 13.0));
    const float clodTop = procEllipsoidTop(clodLocal, clodR);
    h += clodTop * p.shapeC.y * 0.42;
    float ao = 1.0 - clamp(p.shapeC.y * 0.30, 0.0, 0.5) *
                     (1.0 - smoothstep(0.0, 0.26, length(clodLocal)));
    vec3 c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * macro, 0.0, 1.0));
    float rough = p.surfaceA.x;
    if (sub == 0) { // Soil
        c = mix(c, p.colorD.rgb, clamp(0.18 * max(mid, 0.0), 0.0, 0.4));
        h += grain * 0.05 + (p.colorB.a - 0.5) * 0.02;
    } else if (sub == 1) { // Dirt
        // Base clods are real ellipsoid caps; reuse their top profile for the
        // dirt-specific colour relief instead of adding a flat 2D mask.
        float clod = smoothstep(0.0, 0.05, clodTop);
        h += clodTop * p.shapeC.y * 0.12 + grain * 0.06;
        c *= 0.88 + 0.24 * clod;
    } else if (sub == 2) { // Forest floor
        const float leafCells = max(3.0, floor(grainF * 0.8 + 0.5));
        const vec2 leafCell = floor(uv * leafCells);
        const vec2 leafLocal = fract(uv * leafCells) - 0.5;
        const float leafH = procHash2(leafCell + vec2(3.1, 5.7), seed + 41.0);
        const vec3 leafR = vec3(0.26 + 0.10 * leafH,
                                0.20 + 0.10 * fract(leafH * 5.7),
                                0.04 + 0.05 * fract(leafH * 9.3));
        const float leafTop = procEllipsoidTop(leafLocal, leafR);
        float leaf = smoothstep(0.0, 0.05, leafTop);
        c = mix(c, p.colorD.rgb, clamp((leaf - 0.35) * 0.75, 0.0, 0.55));
        h += leafTop * 0.16 + grain * 0.04;
        ao *= 1.0 - 0.16 * (1.0 - leaf);
        c *= 0.86 + 0.25 * leaf;
    } else if (sub == 3) { // Leaf litter
        float leafH = 0.5;
        ProcVoronoi lv = procTileVoronoiAniso(uv, 7.0, 11.0,
                                              clamp(p.extraA.z, 0.0, 1.0),
                                              seed + 47.0, leafH);
        // Each leaf is a thin raised ellipsoid/dome cap over the soil bed.
        const float leafTop = procDomeTop(vec2(lv.f1, 0.0), 0.30, 1.0);
        float leaf = smoothstep(0.0, 0.10, leafTop) *
                     smoothstep(0.90, 0.45, lv.f1);
        c = mix(p.colorA.rgb, p.colorB.rgb, lv.cellHash);
        c = mix(p.colorC.rgb, c, clamp(leaf * 1.1, 0.0, 1.0));
        c *= 0.9 + 0.25 * lv.f2 / (lv.f2 + 0.2);
        h += leafTop * 0.20 + (lv.cellHash - 0.5) * 0.04;
        ao *= 1.0 - 0.18 * (1.0 - leaf);
        rough = mix(rough, 0.70, leaf * 0.35);
    } else if (sub == 4) { // Wet ground
        float puddle = smoothstep(0.38, 0.62, 0.5 + macro * 0.5);
        h = mix(h, 0.5 - mid * 0.025, puddle);
        c *= mix(1.0, 0.62, puddle);
        rough = mix(rough, 0.22, puddle * clamp(p.surfaceA.w + 0.25, 0.0, 1.0));
        ao = mix(ao, 0.95, puddle);
    } else if (sub == 5) { // Snow
        const float drift = procSliceFbm(wuv, macroF * 2.0, 0.43, 3, seed + 53.0);
        float sparkle = step(0.985, procHash2(floor(uv * grainF * 4.0), seed));
        h = 0.5 + drift * 0.18 + macro * 0.10 + sparkle * 0.025;
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * drift, 0.0, 1.0));
        c += sparkle * 0.08;
        rough = clamp(p.surfaceA.x - p.surfaceB.w * 0.25 - p.surfaceA.y * 0.2 - p.surfaceA.w * 0.25, 0.02, 1.0);
        ao = 0.98;
    } else if (sub == 6) { // Mossy ground
        float moss = smoothstep(0.35, 0.72, 0.5 + 0.5 * macro);
        c = mix(c, p.colorD.rgb, moss * 0.8);
        h += grain * 0.08 * moss;
        rough = mix(rough, 0.96, moss);
    } else { // Peat
        const float peatFiberF = max(2.0, floor(p.extraA.y + 0.5));
        const float fib = procTileFbm3(
            vec3(uv.x * peatFiberF, uv.y * 3.0, 0.47 * peatFiberF),
            vec3(peatFiberF, 3.0, peatFiberF), 3, 0.55, 2.0, seed + 61.0);
        h += fib * 0.10;
        c = mix(c, p.colorD.rgb, clamp(0.5 + 0.5 * fib, 0.0, 0.35));
        c *= 0.86 + 0.2 * fib;
    }
    // Pores / small pebbles.
    float pebble = 1.0 - smoothstep(0.06, 0.22, pits);
    if (sub != 3 && sub != 5) {
        h -= pebble * p.shapeC.y * 0.16;
        c *= 1.0 - pebble * p.shapeC.y * 0.18;
        rough = clamp(rough + pebble * p.shapeC.y * 0.12, 0.02, 1.0);
    }
    c = mix(c, p.colorC.rgb, clamp(0.5 + 0.5 * mid, 0.0, 1.0) * p.colorC.a * 0.35);
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough, 0.02, 1.0);
    o.ao = clamp(ao, 0.0, 1.0);
    return o;
}

// ── Grass ───────────────────────────────────────────────────────────────
ProcTexSample procGrass(const ProceduralTextureParamsGpu p, vec2 uv,
                        vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    const float clumpF = max(1.0, floor(p.shapeA.x + 0.5));
    const float bladeF = max(6.0, floor(p.extraA.y + 0.5));
    const float clump = procSliceFbm(wuv, clumpF, 0.41, 4, seed + 5.0);
    const float fine = procSliceFbm(uv, p.shapeB.x * 2.0, 0.67, 3, seed + 13.0);
    // Blades are thin vertical cylinders: their rounded top cap is the ridge,
    // and clump domes lift whole tufts. This replaces the old flat sine streak.
    float bw = p.shapeB.y * 0.12;
    float bx = uv.x * bladeF + procSliceFbm(wuv, 3.0, 0.29, 2, seed + 23.0) * bw;
    float bladePhase = fract(bx);
    float bladeTop = procBarrelTop((bladePhase - 0.5) * 4.0, 1.0) * 0.5;
    float bladeMask = smoothstep(0.08, 0.42, bladeTop);
    float scatter = procTileValue(uv, bladeF * 1.7, seed + 31.0);
    float h = 0.44 + clump * 0.14 + bladeTop * 0.24 + fine * 0.05;
    vec3 c = mix(p.colorA.rgb, p.colorB.rgb,
                 clamp(0.5 + 0.5 * clump + (scatter - 0.5) * 0.6, 0.0, 1.0));
    c *= 0.78 + 0.34 * bladeMask + 0.12 * scatter;
    float rough = p.surfaceA.x;
    if (sub == 1) { // dry
        c = mix(c, p.colorD.rgb, 0.22 + 0.25 * scatter);
    } else if (sub == 3) { // tall
        c *= 0.85 + 0.3 * scatter;
    } else if (sub == 4) { // forest
        c *= 0.74;
    }
    // occasional dry/seed heads and mossy base.
    float tip = smoothstep(0.78, 0.98, scatter);
    c = mix(c, p.colorD.rgb, tip * 0.55 * clamp(p.colorD.a + 0.1, 0.0, 0.8));
    float moss = smoothstep(0.42, 0.8, 0.5 + 0.5 * clump);
    c = mix(c, p.colorC.rgb, moss * p.shapeC.w * 0.45);
    h -= (1.0 - bladeMask) * 0.05;
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough + fine * 0.05, 0.02, 1.0);
    o.ao = clamp(0.72 + 0.28 * bladeTop, 0.0, 1.0);
    return o;
}

// ── Rock ────────────────────────────────────────────────────────────────
ProcTexSample procRock(const ProceduralTextureParamsGpu p, vec2 uv,
                       vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    const float cells = max(1.0, floor(p.shapeA.x + 0.5));
    const float strataF = max(1.0, floor(p.shapeD.x + 0.5));
    const float macro = procSliceFbm(wuv, max(1.0, cells * 0.55), 0.37, 4,
                                     seed + 3.0);
    const float strataPhase = uv.y * strataF +
                              procSliceFbm(wuv, 2.0, 0.71, 3, seed + 7.0) *
                                  p.shapeB.y * 0.7;
    const float strata = sin(strataPhase * 6.2831853) * 0.5 + 0.5;
    float cellHash2 = 0.5;
    ProcVoronoi v = procTileVoronoiAniso(wuv, cells * p.shapeA.y, cells,
                                         p.extraA.z, seed + 11.0, cellHash2);
    float fracture = smoothstep(0.015, clamp(p.shapeA.z * 1.2 + 0.01, 0.02, 0.3),
                                v.edge);
    float cracks = 1.0 - fracture;
    // Secondary crack network (finer fractures).
    ProcVoronoi vf = procTileVoronoi(uv, cells * 2.4, p.extraA.z * 0.8,
                                     seed + 37.0);
    float fineCrack = 1.0 - smoothstep(0.01, 0.06, vf.edge);
    const float fine = procSliceFbm(uv, p.shapeB.x * 2.0, 0.59, 4, seed + 17.0);
    const float grain = procSliceFbm(uv, p.shapeC.x, 0.83, 3, seed + 23.0);
    float pit = procTileVoronoi(uv, p.shapeC.x * 0.7, p.extraA.z, seed + 31.0).f1;
    // Limestone pores are hemispherical 3D crater caps, not flat dots.
    const float pitTop = procDomeTop(vec2(pit, 0.0), 0.30, 1.0);
    float pits = smoothstep(0.0, 0.12, pitTop) * p.shapeC.y;
    // 3D boulder mass: a periodic lattice of ellipsoids with per-cell size and
    // height. Fractures and strata are carved into this solid body instead of
    // being painted onto a flat plane.
    const vec2 boulderCell = floor(wuv * cells);
    const vec2 boulderLocal = fract(wuv * cells) - 0.5;
    const float boulderHash = procHash2(boulderCell, seed + 53.0);
    const vec3 boulderR = vec3(0.34 + 0.14 * boulderHash,
                               0.30 + 0.14 * fract(boulderHash * 5.3),
                               0.12 + 0.18 * fract(boulderHash * 11.7));
    const float boulderTop = procEllipsoidTop(boulderLocal, boulderR);
    float h = 0.40 + boulderTop * p.shapeD.w * 0.34 + macro * 0.10;
    float ao = procJointAO(v.edge,
                           clamp(p.shapeA.z * 1.2 + 0.02, 0.02, 0.3),
                           clamp(p.shapeA.w + 0.25, 0.0, 0.9));
    vec3 c;
    float rough = p.surfaceA.x;
    if (sub == 1) { // granite speckle
        float speck = step(0.72, procHash2(floor(uv * p.shapeC.x * 1.5), seed + 41.0));
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * macro, 0.0, 1.0));
        c = mix(c, p.colorB.rgb * 1.1, speck * 0.45);
        h += (v.cellHash - 0.5) * 0.08 + fine * 0.06 + speck * 0.025;
    } else if (sub == 2) { // basalt columns
        float col = smoothstep(0.03, p.shapeA.z * 1.5 + 0.03, v.edge);
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(v.cellHash * 0.6 + macro * 0.4, 0.0, 1.0));
        c = mix(c, p.colorC.rgb, (1.0 - col) * 0.65);
        h = 0.34 + boulderTop * p.shapeD.w * 0.10 + col * 0.30 +
            (v.cellHash - 0.5) * 0.10 + fine * 0.05;
        cracks = 1.0 - col;
        ao = procJointAO(v.edge,
                         clamp(p.shapeA.z * 1.5 + 0.03, 0.03, 0.4),
                         clamp(p.shapeA.w + 0.35, 0.0, 0.95));
    } else if (sub == 3 || sub == 4 || sub == 6) { // layered/slate/canyon
        float band = sub == 4 ? smoothstep(0.35, 0.65, strata) : strata;
        c = mix(p.colorA.rgb, p.colorB.rgb,
                clamp(band * 0.65 + macro * 0.35 + (cellHash2 - 0.5) * 0.25, 0.44, 1.0));
        if (sub == 4) c *= 0.8 + 0.32 * (0.5 + 0.5 * fine);
        c = mix(c, p.colorC.rgb, cracks * p.colorC.a * 0.75);
        h += band * 0.10 + (v.cellHash - 0.5) * 0.07 + fine * 0.07;
    } else if (sub == 5) { // pitted limestone
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * macro, 0.0, 1.0));
        c *= 0.82 + 0.34 * (1.0 - pits);
        c = mix(c, p.colorC.rgb, pits * 0.55 + cracks * 0.3);
        h += macro * 0.08 + fine * 0.05 - pitTop * p.shapeC.y * 0.26;
    } else if (sub == 7) { // mossy
        float mossMask = smoothstep(0.34, 0.78,
                                    p.shapeC.w * 0.9 + 0.5 * macro + 0.5 * fine +
                                        0.25 * cracks);
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * macro, 0.0, 1.0));
        c = mix(c, p.colorD.rgb, clamp(mossMask * (0.45 + p.colorD.a * 0.6), 0.0, 1.0));
        h += macro * 0.08 + fine * 0.07 + (cellHash2 - 0.5) * 0.05;
        rough = mix(rough, 0.94, mossMask);
    } else if (sub == 8) { // wet
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * macro, 0.0, 1.0));
        c = mix(c, p.colorC.rgb, cracks * 0.6);
        h += (v.cellHash - 0.5) * 0.12 + fine * 0.06 + macro * 0.08;
        rough = mix(rough, 0.24, clamp(p.surfaceA.w * 0.8 + 0.15, 0.0, 1.0));
    } else { // stratified / chipped boulder
        float layerMix = 0.5 + 0.5 * strata;
        c = mix(p.colorA.rgb, p.colorB.rgb,
                clamp(0.35 + 0.45 * layerMix + (v.cellHash - 0.5) * 0.18,
                      0.0, 1.0));
        c = mix(c, p.colorC.rgb, cracks * p.colorC.a * 0.65);
        c *= 0.82 + 0.32 * layerMix;
        h += (v.cellHash - 0.5) * 0.12 + strata * 0.16 + fine * 0.07 -
             cracks * p.shapeA.w * 0.20;
    }
    // Shared erosion, pits, cracks, grain.
    h += (fine * grains(grain, p.shapeB.z)) * 0.05;
    h -= pitTop * p.shapeC.y * 0.12 + fineCrack * p.shapeC.z * 0.14;
    c *= 0.9 + 0.2 * (grain * 0.5 + 0.5) + procFaceValue(v.cellHash) * 0.08 - 0.04;
    if (p.shapeB.z > 0.0)
        c = mix(c, p.colorC.rgb, clamp(fineCrack * p.shapeC.z * 0.6 +
                                            cracks * p.colorC.a * 0.35, 0.0, 0.75));
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough + grain * 0.06 + cracks * 0.05, 0.02, 1.0);
    o.ao = clamp(ao * (1.0 - pitTop * p.shapeC.y * 0.30) *
                     (1.0 - fineCrack * 0.25), 0.0, 1.0);
    return o;
}

// ── Sand ────────────────────────────────────────────────────────────────
ProcTexSample procSand(const ProceduralTextureParamsGpu p, vec2 uv,
                       vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    const float macroF = max(1.0, floor(p.extraA.x * 2.0 + 0.5));
    const float rippleF = max(2.0, floor(p.shapeA.x * 0.8 + 0.5));
    const float macro = procSliceFbm(wuv, macroF, 0.33, 3, seed + 3.0);
    const float grain = procSliceFbm(uv, p.shapeC.x, 0.77, 3, seed + 7.0);
    const float speck = procTileValue(uv, p.shapeC.x * 1.6, seed + 13.0);
    float warp = procSliceFbm(wuv, 2.0, 0.51, 2, seed + 17.0) *
                 p.shapeB.y * 0.35;
    float ripple = sin((uv.x * rippleF + warp * 1.4) * 6.2831853 +
                       uv.y * p.shapeA.y * 2.0) * 0.5 + 0.5;
    // 3D grain bed: periodic high-frequency 3D noise plus rounded sand grains
    // on a wrapped lattice. The bed stays continuous, so no tile seam is
    // visible even though the field repeats exactly.
    const float sandCells = max(4.0, floor(p.shapeC.x * 0.75 + 0.5));
    const vec2 sandCell = floor(uv * sandCells);
    const vec2 sandLocal = fract(uv * sandCells) - 0.5;
    const float sandHash = procHash2(sandCell, seed + 61.0);
    const vec3 sandR = vec3(0.30 + 0.18 * sandHash,
                            0.28 + 0.18 * fract(sandHash * 7.3),
                            0.04 + 0.06 * fract(sandHash * 13.1));
    const float sandTop = procEllipsoidTop(sandLocal, sandR);
    float h = 0.44 + macro * 0.14 + ripple * 0.10 + grain * 0.05 +
              sandTop * p.shapeC.y * 0.20;
    float ao = 1.0 - clamp(p.shapeC.y * 0.18, 0.0, 0.35) *
                     (1.0 - smoothstep(0.0, 0.30, length(sandLocal)));
    float rough = p.surfaceA.x;
    vec3 c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * macro, 0.0, 1.0));
    c *= 0.9 + 0.2 * speck;
    if (sub == 1) { // fine
        ripple *= 0.35;
        h = 0.5 + macro * 0.08 + ripple * 0.10 + grain * 0.05;
        c = mix(c, p.colorB.rgb, 0.2);
    } else if (sub == 2) { // coarse beach
        const float pebCells = max(3.0, floor(p.shapeA.x * 2.0 + 0.5));
        const vec2 pebCell = floor(uv * pebCells);
        const vec2 pebLocal = fract(uv * pebCells) - 0.5;
        const float pebHash = procHash2(pebCell, seed + 23.0);
        const vec3 pebR = vec3(0.24 + 0.12 * pebHash,
                               0.22 + 0.12 * fract(pebHash * 5.1),
                               0.08 + 0.10 * fract(pebHash * 9.7));
        const float pebTop = procEllipsoidTop(pebLocal, pebR);
        float peb = smoothstep(0.0, 0.08, pebTop);
        h += pebTop * 0.20;
        ao *= 1.0 - 0.15 * (1.0 - peb);
        c = mix(c, p.colorD.rgb, peb * 0.32);
        c *= 0.88 + 0.28 * peb;
        rough = clamp(rough + peb * 0.06, 0.02, 1.0);
    } else if (sub == 3) { // wet tidal
        float wet = smoothstep(0.32, 0.68, 0.5 + 0.5 * macro);
        h = mix(h, 0.5 + macro * 0.04, wet * 0.6);
        c = mix(c, p.colorC.rgb, wet * 0.45);
        c *= mix(1.0, 0.70, wet);
        rough = mix(rough, 0.22, wet * 0.85);
    } else if (sub == 4) { // pebbled
        const float pebCells = max(3.0, floor(p.shapeA.x * 1.5 + 0.5));
        const vec2 pebCell = floor(uv * pebCells);
        const vec2 pebLocal = fract(uv * pebCells) - 0.5;
        const float pebHash = procHash2(pebCell, seed + 29.0);
        const vec3 pebR = vec3(0.28 + 0.12 * pebHash,
                               0.26 + 0.12 * fract(pebHash * 5.7),
                               0.10 + 0.12 * fract(pebHash * 9.3));
        const float pebTop = procEllipsoidTop(pebLocal, pebR);
        float peb = smoothstep(0.0, 0.09, pebTop);
        h += pebTop * 0.24;
        ao *= 1.0 - 0.20 * (1.0 - peb);
        c = mix(c, p.colorD.rgb, peb * 0.55);
        c *= 0.9 + 0.3 * peb;
    }
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough + grain * 0.03, 0.02, 1.0);
    o.ao = clamp(ao, 0.0, 1.0);
    return o;
}

// ── Mud ─────────────────────────────────────────────────────────────────
ProcTexSample procMud(const ProceduralTextureParamsGpu p, vec2 uv,
                      vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    const float macroF = max(1.0, floor(p.extraA.x * 2.0 + 0.5));
    const float patchN = procSliceFbm(wuv, macroF, 0.39, 3, seed + 3.0);
    const float fine = procSliceFbm(uv, p.shapeB.x * 2.0, 0.61, 3, seed + 7.0);
    const float grain = procSliceFbm(uv, p.shapeC.x, 0.79, 2, seed + 11.0);
    float cellHash2 = 0.5;
    ProcVoronoi v = procTileVoronoiAniso(wuv, max(1.0, p.shapeA.x),
                                         max(1.0, p.shapeA.x * p.shapeA.y),
                                         p.extraA.z, seed + 17.0, cellHash2);
    float crack = 1.0 - smoothstep(0.012, 0.07 * p.shapeA.z + 0.02, v.edge);
    // 3D mud plates: each Voronoi cell is a shallow dome with a real gap at the
    // boundary; the crack is the gap between neighbouring plates.
    const float plateTop = procDomeTop(vec2(v.f1, 0.0), 0.55, 1.0);
    float h = 0.44 + plateTop * 0.10 + patchN * 0.09 + fine * 0.04;
    float ao = 1.0 - clamp(crack * (0.25 + p.shapeA.w * 0.55), 0.0, 0.8);
    vec3 c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * patchN, 0.0, 1.0));
    float rough = p.surfaceA.x;
    if (sub == 1) { // dry cracked
        crack = 1.0 - smoothstep(0.015, p.shapeA.z * 0.7 + 0.03, v.edge);
        h = 0.44 + plateTop * 0.12 + patchN * 0.09 +
            (v.cellHash - 0.5) * 0.06 - crack * p.shapeA.w * 0.26;
        ao = 1.0 - clamp(crack * (0.35 + p.shapeA.w * 0.65), 0.0, 0.9);
        c *= 0.86 + 0.24 * (0.5 + 0.5 * patchN);
        c = mix(c, p.colorC.rgb, crack * 0.7);
        rough = clamp(rough + 0.12, 0.02, 1.0);
    } else if (sub == 2) { // rocky mud
        const float stoneTop = procDomeTop(vec2(v.f1, 0.0), 0.30, 1.0);
        float stone = smoothstep(0.0, 0.10, stoneTop);
        c = mix(c, p.colorC.rgb, stone * 0.45);
        c = mix(c, p.colorD.rgb, stone * 0.35);
        h += stoneTop * 0.20 + (v.cellHash - 0.5) * 0.04 - crack * 0.08;
        ao *= 1.0 - 0.25 * (1.0 - stone);
    } else if (sub == 0 || sub == 4) { // wet smooth / slurry
        float wet = clamp(p.surfaceA.w + (sub == 4 ? 0.25 : 0.0), 0.0, 1.0);
        float puddle = smoothstep(0.42, 0.64, 0.5 + 0.5 * patchN);
        h = mix(h, 0.5 + patchN * 0.02, puddle * 0.7);
        c = mix(c, p.colorC.rgb, puddle * 0.35);
        c *= mix(1.0, 0.65, puddle * wet);
        rough = mix(rough, 0.16, clamp(wet * (0.5 + puddle * 0.5), 0.0, 1.0));
        crack *= 0.35;
    } else { // clay
        float band = sin((uv.y * p.shapeD.x + procTileFbm(wuv, 2.0, 2, 0.5, 2.0,
                                                           seed + 23.0) * 0.5) * 6.2831853) * 0.5 + 0.5;
        c = mix(c, p.colorD.rgb, band * 0.25);
        h += band * 0.07 + fine * 0.03;
    }
    // small pebbles / pits and moss.
    float pore = 1.0 - smoothstep(0.05, 0.22,
                                  procTileVoronoi(uv, p.shapeC.x * 0.6,
                                                  p.extraA.z, seed + 31.0).f1);
    h -= pore * p.shapeC.y * 0.12;
    c *= 1.0 - pore * p.shapeC.y * 0.2;
    float moss = smoothstep(0.35, 0.78, p.shapeC.w * 0.8 + 0.5 * patchN);
    c = mix(c, p.colorD.rgb, moss * p.shapeC.w * 0.5);
    c = mix(c, p.colorC.rgb, crack * 0.5);
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough + grain * 0.03, 0.02, 1.0);
    o.ao = clamp(ao * (1.0 - pore * p.shapeC.y * 0.35), 0.0, 1.0);
    return o;
}

// ── Gravel ──────────────────────────────────────────────────────────────
ProcTexSample procGravel(const ProceduralTextureParamsGpu p, vec2 uv,
                         vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    const float cells = max(2.0, floor(p.shapeA.x + 0.5));
    float cellHash2 = 0.5;
    ProcVoronoi v = procTileVoronoiAniso(wuv, cells * p.shapeA.y, cells,
                                         p.extraA.z, seed + 3.0, cellHash2);
    const float edgeW = clamp(p.shapeA.z, 0.02, 0.45);
    // Real 3D pebbles: every Voronoi cell is a rounded solid dome (or a
    // faceted cone for angular gravel). The gap mask is the space between
    // neighbouring solids, so the relief and the cavity AO agree.
    const float pebbleRadius = 0.58;
    const float dome = procDomeTop(vec2(v.f1, 0.0), pebbleRadius, 1.0);
    const float cone = max(1.0 - v.f1 / pebbleRadius, 0.0);
    const float angular = clamp(p.shapeD.y, 0.0, 1.0);
    const float solid = mix(dome, cone, angular);
    const float pebble = smoothstep(0.0, 0.08, solid);
    const float profile = solid;
    const float gap = 1.0 - smoothstep(0.0, edgeW * 1.2, v.edge);
    const float grain = procSliceFbm(uv, p.shapeC.x, 0.73, 3, seed + 11.0);
    const float micro = procSliceFbm(uv, p.shapeB.x * 3.0, 0.47, 2,
                                     seed + 17.0);
    float h = 0.30 + profile * 0.42 + (cellHash2 - 0.5) * 0.10 + micro * 0.03;
    float ao = 1.0 - clamp(gap * (0.25 + p.shapeA.w * 0.55), 0.0, 0.9);
    vec3 c = mix(p.colorA.rgb, p.colorB.rgb,
                 clamp(v.cellHash * p.colorD.a + (cellHash2 - 0.5) * 0.5 +
                           macroGrain(grain), 0.0, 1.0));
    c = procColorJitter(c, v.cellHash, p.extraA.w, seed);
    c = mix(p.colorC.rgb, c, clamp(profile * 1.15, 0.0, 1.0));
    c = mix(c, p.colorC.rgb * 0.8, gap * 0.45);
    float rough = p.surfaceA.x;
    if (sub == 0) {
        // rounded pebbles: default
    } else if (sub == 1) { // angular gravel
        h = 0.27 + cone * 0.43 + (cellHash2 - 0.5) * 0.12 + micro * 0.04;
        c = mix(p.colorC.rgb, c, clamp(cone * 1.2, 0.0, 1.0));
    } else if (sub == 2) { // wet pebbles
        c *= 0.78;
        rough = mix(rough, 0.20, 0.8);
        h += 0.02;
    } else if (sub == 3) { // mixed cobble
        cellHash2 = fract(cellHash2 * 1.7);
        h += (cellHash2 - 0.5) * 0.16;
    } else if (sub == 4) { // fine gravel
        h = 0.31 + dome * 0.33 + micro * 0.03;
    }
    float moss = smoothstep(0.4, 0.8, p.shapeC.w * 0.85 + 0.5 * procTileFbm(uv, 3.0, 2, 0.5, 2.0, seed + 29.0));
    c = mix(c, p.colorD.rgb, moss * p.shapeC.w * 0.65 * gap + moss * 0.15);
    h -= gap * p.shapeA.w * 0.22;
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough + grain * 0.04 + (1.0 - profile) * 0.08, 0.02, 1.0);
    o.ao = clamp(ao, 0.0, 1.0);
    return o;
}

// ── Masonry ─────────────────────────────────────────────────────────────
ProcTexSample procMasonry(const ProceduralTextureParamsGpu p, vec2 uv,
                          vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    ProcGrid g;
    if (sub == 1) {
        g = procHerringboneCell(wuv, p.shapeA.x, p.shapeA.y, 0.0, seed);
    } else if (sub == 2) {
        g = procBasketCell(wuv, p.shapeA.x, 0.0, seed);
    } else if (sub == 10) {
        // Hexagonal concrete pavers: offset rows of hex cells.
        const float cells = max(2.0, floor(p.shapeA.x + 0.5));
        vec2 q = wuv * cells;
        float row = floor(q.y * 1.15);
        float x = q.x + mod(row, 2.0) * 0.5;
        vec2 cell = vec2(floor(x), row);
        vec2 f = vec2(fract(x), fract(q.y * 1.15));
        vec2 cc = abs(f - 0.5);
        float shapeEdge = 0.5 - max(max(cc.x, cc.y * 0.88),
                                    (cc.x + cc.y) * 0.70);
        g.local = f;
        g.edge = max(shapeEdge, 0.0);
        g.hash = procHash2(cell, seed + 11.0);
        g.hash2 = procHash2(cell, seed + 23.0);
    } else if (sub == 4 || sub == 5 || sub == 6) {
        float cells = max(2.0, floor(p.shapeA.x + 0.5));
        g = procVoronoiCell(wuv, cells, p.shapeA.y, p.extraA.z, seed + 5.0);
        // Convert voronoi edge (cell units) to a consistent joint scale.
        g.edge *= 0.6;
    } else {
        int mode = 0;
        if (sub == 0 || sub == 7 || sub == 9 || sub == 8) mode = 1;
        if (sub == 3) mode = 0;
        if (sub == 8) {
            // Portuguese wave paving: undulating rows of small stones.
            vec2 wv = uv;
            wv.x += sin(wv.y * 6.2831853 * 3.0) * 0.04;
            g = procGridCell(wv, p.shapeA.x, p.shapeA.y, 1, 0.35, seed);
        } else {
            g = procGridCell(wuv, p.shapeA.x, p.shapeA.y, mode,
                             sub == 7 ? 0.15 : 0.35, seed);
        }
        if (sub == 3) g.edge = min(g.edge, 0.5);
    }
    if (sub == 4 || sub == 5 || sub == 6) {
        // Irregular stones: each Voronoi cell is a rounded 3D dome. `g.local.x`
        // is the F1 distance from the cell site, so the dome is radial and the
        // joint is the real gap between neighbouring solids.
        const float edge = g.edge;
        const float bevelAmt = clamp(p.shapeD.y, 0.0, 1.0) * 0.20;
        const float joint = 1.0 - smoothstep(p.shapeA.z, p.shapeA.z + bevelAmt + 0.02, edge);
        const float face = smoothstep(0.0, 0.25, edge);
        const float dome = sub == 5 ? (1.0 - smoothstep(0.08, 0.42, g.local.x)) : 1.0;
        const float stoneTop = procDomeTop(vec2(g.local.x, 0.0), 0.48, 1.0);
        const float erosion = procSliceFbm(uv, p.shapeB.z * 4.0 + 2.0, 0.53,
                                           3, seed + 9.0);
        const float grain = procSliceFbm(uv, p.shapeC.x, 0.69, 3, seed + 13.0);
        float h = 0.30 + stoneTop * 0.38 *
                          (sub == 5 ? 0.6 + 0.4 * dome : 1.0) +
                  (g.hash - 0.5) * 0.10 + erosion * p.shapeB.z * 0.08 +
                  grain * 0.04;
        float roughBase = p.surfaceA.x + (g.hash - 0.5) * 0.10;
        ProcFace pf = procEvaluateFace(
            g, p.shapeA.z, p.shapeD.y, p.shapeA.w, p.shapeB.z, p.shapeC.y,
            p.shapeC.z, p.shapeC.w, p.shapeD.z, p.extraA.w, p.colorA.a,
            p.colorB.a, p.colorC.a, p.colorD.a, p.colorA.rgb, p.colorB.rgb,
            p.colorC.rgb, p.colorD.rgb, p.shapeC.x, p.shapeB.y, p.shapeB.x,
            seed, roughBase);
        h -= joint * p.shapeA.w * 0.18;
        vec3 c = mix(pf.albedo, p.colorC.rgb, joint * p.colorC.a * 0.8);
        // per-stone hue jitter
        c = procColorJitter(c, g.hash, p.extraA.w, seed);
        float moss = smoothstep(0.36, 0.8, p.shapeC.w * 0.9 + (1.0 - face) * 0.3);
        c = mix(c, p.colorD.rgb, moss * p.shapeC.w * 0.55);
        o.height = clamp(h, 0.0, 1.0);
        o.albedo = clamp(c, 0.0, 1.0);
        o.roughness = clamp(pf.roughness - p.surfaceA.y * 0.12 * (sub != 5 ? 0.5 : 0.0), 0.02, 1.0);
        o.ao = clamp(procJointAO(edge, p.shapeA.z + bevelAmt + 0.02,
                                 clamp(p.shapeA.w + 0.30, 0.0, 0.95)),
                     0.0, 1.0);
        // Wetness/shine handled by common post pass.
        return o;
    }
    // Grid-based brick/tile masonry: the face is a rounded 3D box. The flat
    // top sits at the per-brick height, the rim is a real quarter-round bevel,
    // and the mortar is the recessed space between boxes.
    ProcFace f = procEvaluateFace(
        g, p.shapeA.z, p.shapeD.y, p.shapeA.w, p.shapeB.z, p.shapeC.y,
        p.shapeC.z, p.shapeC.w, p.shapeD.z, p.extraA.w, p.colorA.a,
        p.colorB.a, p.colorC.a, p.colorD.a, p.colorA.rgb, p.colorB.rgb,
        p.colorC.rgb, p.colorD.rgb, p.shapeC.x, p.shapeB.y, p.shapeB.x,
        seed, p.surfaceA.x);
    const float jointW = clamp(p.shapeA.z, 0.005, 0.35);
    const float bevelR = clamp(p.shapeD.y, 0.0, 1.0) * 0.14;
    const float aspect = clamp(p.shapeA.y, 0.3, 3.0);
    const vec2 local = (g.local - 0.5) * vec2(aspect, 1.0);
    const float faceH = clamp(0.20 + f.faceHeight * 0.42, 0.12, 0.72);
    const float brickTop = procRoundBoxTop(
        local, vec3(0.5 * aspect - jointW, 0.5 - jointW,
                    max(faceH - bevelR, 0.02)), bevelR);
    float h = 0.22 + brickTop - f.jointMask * p.shapeA.w * 0.18;
    // Fine surface irregularities / pores.
    const float grain = procSliceFbm(uv, p.shapeC.x, 0.71, 3, seed + 37.0);
    h += grain * 0.030 * p.surfaceB.y;
    vec3 c = f.albedo;
    // Additional moss along joints (brick example requested explicitly).
    float jointMoss = smoothstep(0.45, 0.85,
                                 p.shapeC.w * 0.9 + f.jointMask * 0.35 +
                                     procSliceFbm(wuv, 4.0, 0.57, 3,
                                                  seed + 43.0) * 0.5);
    c = mix(c, p.colorD.rgb, jointMoss * p.shapeC.w * 0.55);
    if (sub == 8) { // Portuguese wave: two-tone stone mosaic
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(g.hash * 0.9 + 0.05, 0.0, 1.0));
        c *= 0.9 + 0.2 * grain;
        c = mix(c, p.colorC.rgb, f.jointMask * 0.65);
    }
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(f.roughness, 0.02, 1.0);
    o.ao = clamp(procJointAO(g.edge, jointW + bevelR * 0.5,
                             clamp(p.shapeA.w + 0.30, 0.0, 0.95)),
                 0.0, 1.0);
    return o;
}

// ── Tile / roof / ceramic ──────────────────────────────────────────────
ProcTexSample procTile(const ProceduralTextureParamsGpu p, vec2 uv,
                       vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    const float cells = max(1.0, floor(p.shapeA.x + 0.5));
    const float grain = procSliceFbm(uv, p.shapeC.x, 0.77, 3, seed + 7.0);
    const float fine = procSliceFbm(uv, p.shapeB.x * 2.0, 0.51, 3, seed + 13.0);
    float h = 0.5;
    vec3 c = mix(p.colorA.rgb, p.colorB.rgb, 0.5);
    float rough = p.surfaceA.x;
    float joint = 0.0;
    float bevel = 0.0;
    float hash = 0.5;
    float ao = 1.0;
    if (sub == 2 || sub == 4) { // curved / Japanese roof tiles
        float rows = cells;
        float cols = max(1.0, floor(rows * max(p.shapeA.y, 0.2) + 0.5));
        float y = uv.y * rows;
        float row = floor(y);
        float fy = fract(y);
        float x = uv.x * cols + (mod(row, 2.0) * 0.5);
        float col = floor(x);
        float fx = fract(x);
        // Real barrel/cylinder roof tile: the crown is the top cap of a
        // half-cylinder, not a sine painted onto a plane.
        float arch = procBarrelTop((fx - 0.5) * 2.0, 1.0);
        if (sub == 4) arch = pow(arch, 0.65);
        float rowProfile = smoothstep(0.0, 0.35, fy) * (1.0 - 0.30 * smoothstep(0.65, 1.0, fy));
        float edge = min(min(fx, 1.0 - fx) * 0.55, min(fy, 1.0 - fy));
        joint = 1.0 - smoothstep(0.025, 0.055 + p.shapeA.z * 0.6, edge);
        bevel = 1.0 - smoothstep(0.03, 0.16, edge);
        hash = procHash2(vec2(mod(col, cols), mod(row, rows)), seed + 19.0);
        h = 0.18 + arch * 0.40 * rowProfile + rowProfile * 0.18 +
            (hash - 0.5) * 0.06 + grain * 0.018;
        ao = procJointAO(edge, 0.05 + p.shapeA.z * 0.6, p.shapeA.w + 0.30);
        vec3 baseCol = mix(p.colorA.rgb, p.colorB.rgb,
                           clamp(hash * p.colorB.a + 0.25 * (0.5 + 0.5 * fine), 0.0, 1.0));
        // Raised tile crowns get slightly lighter/glazed wear; valleys collect dirt/moss.
        baseCol *= 0.88 + 0.22 * arch * rowProfile;
        baseCol = mix(baseCol, p.colorD.rgb, clamp(p.shapeC.w * 0.6 * (1.0 - arch), 0.0, 0.45));
        c = baseCol;
        c = mix(c, p.colorC.rgb, joint * p.colorC.a * 0.7);
    } else if (sub == 6 || sub == 7) { // azulejo tile pattern
        const float tileScale = cells;
        vec2 q = uv * tileScale;
        vec2 cell = floor(q);
        vec2 f = fract(q);
        // Keep square tiles regardless of aspect.
        float edge = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y));
        const float jw = 0.045 + p.shapeA.z * 0.25;
        joint = 1.0 - smoothstep(jw, jw + 0.02, edge);
        bevel = 1.0 - smoothstep(jw, jw + 0.14, edge);
        hash = procHash2(cell, seed + 23.0);
        vec2 cc = f - 0.5;
        float r = length(cc);
        float ang = atan(cc.y, cc.x);
        float pattern = 0.0;
        if (sub == 6) {
            // Blue & white diamond / star motif.
            float diamond = abs(cc.x) + abs(cc.y);
            float ring = smoothstep(0.28, 0.31, r) * (1.0 - smoothstep(0.37, 0.40, r));
            float petals = smoothstep(0.03, 0.09, abs(sin(ang * 4.0)) * 0.20 - r +
                                     0.28);
            pattern = max(1.0 - smoothstep(0.06, 0.11, abs(diamond - 0.32)),
                          max(ring, petals));
            pattern = max(pattern, 1.0 - smoothstep(0.07, 0.11, r));
            c = mix(p.colorA.rgb, p.colorD.rgb,
                    clamp(pattern * p.colorD.a + p.colorD.a * 0.15, 0.0, 1.0));
            c = mix(c, p.colorB.rgb, clamp((1.0 - pattern) * p.colorB.a * 0.55, 0.0, 1.0));
        } else {
            // Patterned azulejo: four-quadrant geometric floral motif.
            float star = abs(sin(ang * 6.0)) * 0.5 + 0.5;
            pattern = smoothstep(0.12, 0.28, star * 0.34 + 0.10 - r);
            float border = smoothstep(0.34, 0.38, max(abs(cc.x), abs(cc.y)));
            c = mix(p.colorA.rgb, p.colorB.rgb,
                    clamp(pattern * 0.85 + border * 0.55 + p.colorB.a * 0.2, 0.0, 1.0));
            c = mix(c, p.colorD.rgb, clamp((star - 0.55) * 0.8 * p.colorD.a, 0.0, 0.6));
        }
        // crazing / glaze cracks.
        float crazing = procSliceFbm(uv, p.shapeC.x * p.shapeA.x * 0.6, 0.43,
                                     3, seed + 31.0);
        float hairline = 1.0 - smoothstep(0.0, 0.035, abs(crazing) * p.shapeC.z);
        c = mix(c, p.colorC.rgb, clamp(hairline * 0.25 + joint * 0.8, 0.0, 0.85));
        // Glazed tile is a shallow rounded box: flat face, real rim bevel.
        const float bevelR = clamp(p.shapeD.y, 0.0, 1.0) * 0.08 + 0.015;
        const float tileTop = procRoundBoxTop(
            f - 0.5, vec3(0.5 - jw, 0.5 - jw, max(0.5 - bevelR, 0.02)),
            bevelR);
        h = 0.30 + tileTop * 0.28 + pattern * 0.015 -
            joint * 0.18 * p.shapeA.w + hairline * 0.02;
        ao = procJointAO(edge, jw, p.shapeA.w + 0.30);
        c *= 0.95 + 0.10 * grain;
    } else if (sub == 8 || sub == 9) { // hex / octagon tiles
        // Approximate hex/octagon with square grid pattern plus clipped corners.
        vec2 q = uv * cells;
        vec2 cell = floor(q);
        vec2 f = fract(q);
        vec2 cc = abs(f - 0.5);
        float shapeEdge;
        if (sub == 8) {
            // Hexagonal-like nearest-edge distance (two interleaved rows).
            float row = floor(q.y * 1.15);
            float x = q.x + mod(row, 2.0) * 0.5;
            vec2 fx = vec2(fract(x), fract(q.y * 1.15));
            vec2 c2 = abs(fx - 0.5);
            shapeEdge = 0.5 - max(max(c2.x, c2.y * 0.88), (c2.x + c2.y) * 0.70);
            hash = procHash2(vec2(floor(x), row), seed + 43.0);
        } else {
            // Octagon tile + small square inserts.
            float oct = 0.5 - max(max(cc.x, cc.y), (cc.x + cc.y) * 0.70710678);
            float sq = min(cc.x, cc.y);
            shapeEdge = max(oct, -sq + 0.17);
            hash = procHash2(cell, seed + 43.0);
        }
        joint = 1.0 - smoothstep(0.03, 0.03 + p.shapeA.z + 0.04, shapeEdge);
        bevel = 1.0 - smoothstep(0.03, 0.15, shapeEdge);
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(hash * 0.7 + 0.3 * p.colorB.a, 0.0, 1.0));
        c = mix(c, p.colorD.rgb, clamp(bevel * 0.2 * p.colorD.a, 0.0, 0.5));
        c = mix(c, p.colorC.rgb, joint * 0.85);
        // Hex/octagon tile top: flat prism face with a rounded rim.
        const float bevelR = 0.06 + p.shapeD.y * 0.08;
        h = 0.32 + smoothstep(0.0, bevelR, shapeEdge) * 0.26 -
            joint * 0.20 * p.shapeA.w + grain * 0.015;
        ao = procJointAO(shapeEdge, 0.03 + p.shapeA.z, p.shapeA.w + 0.30);
    } else { // square / floor / quarry / shingle / terracotta wall
        float cellsY = cells;
        float aspect = (sub == 1 || sub == 3) ? max(0.25, p.shapeA.y)
                       : (sub == 5 ? 1.2 : (sub == 11 ? 1.7 : 1.0));
        int mode = ((sub == 1 && aspect > 1.15) || sub == 3 || sub == 5 ||
                    sub == 11) ? 1 : 0;
        ProcGrid g = procGridCell(wuv, cellsY, aspect, mode,
                                  sub == 5 ? 0.5 : 0.18, seed + 47.0);
        float jw = clamp(p.shapeA.z, 0.01, 0.25);
        joint = 1.0 - smoothstep(jw, jw + 0.015 + p.shapeD.y * 0.06, g.edge);
        bevel = 1.0 - smoothstep(jw, jw + 0.12 + p.shapeD.y * 0.1, g.edge);
        hash = g.hash;
        vec3 baseCol = mix(p.colorA.rgb, p.colorB.rgb,
                           clamp(g.hash2 * p.colorB.a + 0.25 * (0.5 + 0.5 * fine), 0.0, 1.0));
        if (sub == 12) { // patchwork tile: mostly plain cells with sparse accents
            float accentCell = step(1.0 - clamp(p.colorD.a, 0.0, 0.75), g.hash);
            vec3 accentCol = procShiftHue(p.colorD.rgb,
                                          (g.hash2 - 0.5) * 1.8) *
                             1.15;
            baseCol = mix(baseCol, accentCol, accentCell);
        }
        // Every tile/plank face is a rounded 3D box; the flat top is the
        // visible face and the rim is a real bevel.
        const float bevelR = clamp(p.shapeD.y, 0.0, 1.0) * 0.10 + 0.015;
        const float tileTop = procRoundBoxTop(
            g.local - 0.5, vec3(0.5 - jw, 0.5 - jw, max(0.5 - bevelR, 0.02)),
            bevelR);
        if (sub == 5) { // wood shingle: curved 3D barrel + fiber grain
            const float fiberF = max(2.0, floor(p.extraA.y + 0.5));
            float fib = procTileFbm3(
                vec3(uv.x * fiberF, uv.y * 4.0, 0.61 * fiberF),
                vec3(fiberF, 4.0, fiberF), 3, 0.55, 2.0, seed + 53.0);
            baseCol *= 0.80 + 0.35 * (0.5 + 0.5 * fib);
            h = 0.28 + procBarrelTop((g.local.x - 0.5) * 2.0, 1.0) * 0.16 +
                (1.0 - g.local.y) * 0.06 + (g.hash - 0.5) * 0.06 - joint * 0.15;
        } else if (sub == 0 || sub == 1 || sub == 10 || sub == 12) {
            // Ceramic floor tile: beveled pillow face + glaze wear.
            h = 0.27 + tileTop * 0.28 + bevel * 0.04 -
                joint * 0.20 * p.shapeA.w + grain * 0.015;
            baseCol *= 0.92 + 0.16 * bevel;
        } else {
            // Roof/stone/terracotta tiles: overlapping rows, row lip.
            h = 0.28 + tileTop * 0.24 + (1.0 - g.local.y) * 0.10 + bevel * 0.04 -
                joint * 0.20 * p.shapeA.w + grain * 0.02;
            baseCol *= 0.86 + 0.24 * (1.0 - g.local.y) + 0.08 * g.hash;
        }
        ao = procJointAO(g.edge, jw, p.shapeA.w + 0.30);
        float chip = max(procSliceFbm(uv, p.shapeB.x * 2.0 + 2.0, 0.67, 2,
                                      seed + 59.0), 0.0) * p.shapeB.z;
        h -= chip * bevel * 0.08;
        // Moss grows in joints/depressions.
        float moss = smoothstep(0.38, 0.82,
                                p.shapeC.w * 0.95 + joint * 0.35 +
                                    procSliceFbm(wuv, 3.0, 0.53, 3,
                                                 seed + 61.0) * 0.45);
        baseCol = mix(baseCol, p.colorD.rgb, clamp(moss * p.shapeC.w * 0.65, 0.0, 0.75));
        c = mix(baseCol, p.colorC.rgb, joint * p.colorC.a * 0.85);
        c *= 0.94 + 0.12 * grain;
    }
    // common fine micro/glaze variation
    c *= 0.96 + 0.08 * microCheck(grain, p.surfaceB.y);
    if (p.surfaceB.w > 0.0) {
        c += vec3(0.04) * p.surfaceB.w * smoothstep(0.1, 0.5, bevel);
    }
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough + (hash - 0.5) * 0.10 + grain * 0.04 +
                            joint * 0.10, 0.02, 1.0);
    o.ao = clamp(ao, 0.0, 1.0);
    return o;
}

// ── Wood ────────────────────────────────────────────────────────────────
ProcTexSample procWood(const ProceduralTextureParamsGpu p, vec2 uv,
                       vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    // Plank layout: rows of boards running along X (or Y for vertical).
    vec2 puv = uv;
    if (sub == 1 || sub == 2 || sub == 7 || sub == 8) puv = uv.yx;
    if (sub == 7) {
        // Continuous raw wood grain: no plank rows/joints, just long wavy
        // pores, rings and occasional checks running along the grain.
        const float rawFiberF = max(2.0, floor(p.extraA.y * 0.40 + 0.5));
        float warpN = procSliceFbm(wuv, max(2.0, floor(p.extraA.x * 2.0 + 0.5)),
                                   0.35, 3, seed + 7.0) * p.shapeB.y * 0.28;
        float across = uv.x * p.extraA.y * 0.35 + warpN * 2.0;
        float rings = sin(across * 6.2831853 +
                          procSliceFbm(wuv, 3.0, 0.71, 2, seed + 11.0) * 2.5) *
                          0.5 + 0.5;
        // 3D fibre field: stretched along the grain, varying with depth too.
        float fine = procTileFbm3(
            vec3(uv.x * rawFiberF, uv.y * p.shapeC.x * 0.70,
                 0.43 * rawFiberF),
            vec3(rawFiberF, max(2.0, floor(p.shapeC.x * 0.70)),
                 rawFiberF), 4, 0.55, 2.0, seed + 13.0);
        float grain = procTileFbm3(
            vec3(uv.x * p.shapeC.x * 0.70, uv.y * p.shapeC.x * 0.35,
                 0.81 * rawFiberF),
            vec3(max(2.0, floor(p.shapeC.x * 0.70)),
                 max(2.0, floor(p.shapeC.x * 0.35)), rawFiberF),
            3, 0.5, 2.0, seed + 17.0);
        float h = 0.44 + rings * 0.10 + fine * 0.08 + grain * 0.03;
        vec3 c = mix(p.colorA.rgb, p.colorB.rgb,
                     clamp(rings * 0.55 + (0.5 + 0.5 * fine) * 0.35, 0.0, 1.0));
        c *= 0.82 + 0.30 * (0.5 + 0.5 * fine);
        float crackLine = 1.0 - smoothstep(
            0.0, 0.03, abs(procTileFbm(vec2(uv.x * 3.0, uv.y * 0.7),
                                       p.shapeA.x * 2.0, 2, 0.5, 2.0,
                                       seed + 29.0)));
        c = mix(c, p.colorC.rgb, clamp(crackLine * p.shapeC.z * 0.55, 0.0, 0.55));
        h -= crackLine * p.shapeC.z * 0.08;
        o.height = clamp(h, 0.0, 1.0);
        o.albedo = clamp(c, 0.0, 1.0);
        o.roughness = clamp(p.surfaceA.x + grain * 0.04 + rings * 0.03, 0.02, 1.0);
        o.ao = clamp(1.0 - crackLine * p.shapeC.z * 0.5, 0.0, 1.0);
        return o;
    }
    if (sub == 8) {
        // Hexagonal wood tiles: wood grain inside an offset hex grid.
        const float cells = max(1.0, floor(p.shapeA.x + 0.5));
        vec2 q = uv * cells;
        float row = floor(q.y * 1.15);
        float x = q.x + mod(row, 2.0) * 0.5;
        vec2 cell = vec2(floor(x), row);
        vec2 f = vec2(fract(x), fract(q.y * 1.15));
        vec2 cc = abs(f - 0.5);
        float shapeEdge = 0.5 - max(max(cc.x, cc.y * 0.88),
                                    (cc.x + cc.y) * 0.70);
        float hash = procHash2(cell, seed + 3.0);
        float edge = max(shapeEdge, 0.0);
        float joint = 1.0 - smoothstep(p.shapeA.z,
                                       p.shapeA.z + 0.03 + p.shapeD.y * 0.05,
                                       edge);
        float bevel = 1.0 - smoothstep(p.shapeA.z, p.shapeA.z + 0.12, edge);
        const float hexFiberF = max(2.0, floor(p.shapeC.x * 0.40 + 0.5));
        float grain = procTileFbm3(
            vec3(uv.x * hexFiberF, uv.y * p.shapeC.x, 0.59 * hexFiberF),
            vec3(hexFiberF, max(2.0, floor(p.shapeC.x)), hexFiberF),
            3, 0.5, 2.0, seed + 17.0);
        float rings = sin((uv.x * p.extraA.y + uv.y * p.extraA.y * 0.25 +
                           hash * 2.0) * 6.2831853) * 0.5 + 0.5;
        // Hexagonal wood tile: a real hex prism top with a rounded rim.
        const float bevelR = 0.06 + p.shapeD.y * 0.08;
        float h = 0.28 + procHexTop(f - 0.5, 0.5, 0.28, bevelR) +
                  rings * 0.04 + grain * 0.03 - joint * p.shapeA.w * 0.18;
        vec3 c = mix(p.colorA.rgb, p.colorB.rgb,
                     clamp(rings * 0.55 + hash * p.extraA.w * 0.45 + 0.12,
                           0.0, 1.0));
        c *= 0.86 + 0.24 * (0.5 + 0.5 * grain);
        c = mix(c, p.colorC.rgb, joint * 0.85);
        o.height = clamp(h, 0.0, 1.0);
        o.albedo = clamp(c, 0.0, 1.0);
        o.roughness = clamp(p.surfaceA.x + (hash - 0.5) * 0.10 + grain * 0.04,
                            0.02, 1.0);
        o.ao = clamp(procJointAO(edge, p.shapeA.z, p.shapeA.w + 0.30),
                     0.0, 1.0);
        return o;
    }
    float rows = max(1.0, floor(p.shapeA.x + 0.5));
    float cols = max(1.0, floor(rows * max(p.shapeA.y, 0.12) + 0.5));
    float y = puv.y * rows;
    float row = floor(y);
    float fy = fract(y);
    float x = puv.x * cols + mod(row, 2.0) * 0.15;
    float col = floor(x);
    float fx = fract(x);
    float hash = procHash2(vec2(mod(col, cols), mod(row, rows)), seed + 3.0);
    float edge = min(min(fx, 1.0 - fx) / max(p.shapeA.y * 2.5, 0.25), min(fy, 1.0 - fy));
    float joint = 1.0 - smoothstep(p.shapeA.z, p.shapeA.z + 0.015 + p.shapeD.y * 0.05, edge);
    float bevel = 1.0 - smoothstep(p.shapeA.z, p.shapeA.z + 0.12, edge);
    // Grain runs along plank length (puv.x). Warp the across-coordinate by noise.
    float warpN = procSliceFbm(wuv, max(2.0, floor(p.extraA.x * 2.0 + 0.5)),
                               0.35, 3, seed + 7.0) * p.shapeB.y * 0.20;
    float across = puv.y * p.extraA.y + warpN * 2.0 + hash * 3.0;
    float rings = sin(across * 6.2831853 +
                      procSliceFbm(wuv, 3.0, 0.71, 2, seed + 11.0) * 2.5) *
                      0.5 + 0.5;
    // 3D fibre field for the plank: long along X, shallow across Y, with a
    // depth component so the grain reads as material rather than a decal.
    const float fineAlong = max(2.0, floor(p.extraA.y * 0.60 + 0.5));
    const float fineAcross = max(2.0, floor(p.extraA.y * 0.08 * 6.0 + 0.5));
    float fine = procTileFbm3(
        vec3(puv.x * fineAlong, puv.y * fineAcross, 0.43 * fineAlong),
        vec3(fineAlong, fineAcross, fineAlong), 4, 0.55, 2.0, seed + 13.0);
    const float grainAlong = max(2.0, floor(p.shapeC.x * 0.35 * 4.0 + 0.5));
    const float grainAcross = max(2.0, floor(p.shapeC.x * 0.70 * 4.0 + 0.5));
    float grain = procTileFbm3(
        vec3(puv.x * grainAlong, puv.y * grainAcross, 0.81 * grainAlong),
        vec3(grainAlong, grainAcross, grainAlong), 3, 0.5, 2.0, seed + 17.0);
    float knotH = 0.5;
    ProcVoronoi knots = procTileVoronoiAniso(uv, max(1.0, p.extraA.x), max(1.0, p.extraA.x),
                                             p.extraA.z, seed + 19.0, knotH);
    float knot = 1.0 - smoothstep(0.04, 0.22, knots.f1);
    // Plank is a rounded 3D board: flat top, real rim bevel, joint gap.
    const float aspect = clamp(p.shapeA.y, 0.3, 4.0);
    const float jointW = clamp(p.shapeA.z, 0.005, 0.25);
    const float bevelR = clamp(p.shapeD.y, 0.0, 1.0) * 0.12 + 0.01;
    const float plankTop = procRoundBoxTop(
        vec2((fx - 0.5) * aspect, fy - 0.5),
        vec3(0.5 * aspect - jointW, 0.5 - jointW,
             max(0.5 - bevelR, 0.02)), bevelR);
    float h = 0.26 + plankTop * 0.34 + rings * 0.08 + fine * 0.06 +
              grain * 0.025 - joint * p.shapeA.w * 0.20 + bevel * 0.04 -
              knot * 0.03;
    vec3 c = mix(p.colorA.rgb, p.colorB.rgb,
                 clamp(rings * 0.55 + (hash - 0.5) * p.extraA.w * 0.5 + 0.15, 0.0, 1.0));
    c *= 0.82 + 0.32 * (0.5 + 0.5 * fine);
    c *= 0.94 + 0.12 * grain;
    c = mix(c, p.colorC.rgb, clamp(joint * 0.85, 0.0, 1.0));
    c = mix(c, p.colorB.rgb * 0.55, knot * 0.55);
    float rough = p.surfaceA.x;
    if (sub == 3) { // weathered
        c = mix(c, p.colorD.rgb, clamp((0.5 + 0.5 * fine) * 0.25, 0.0, 0.35));
        rough = clamp(rough + 0.12, 0.02, 1.0);
    } else if (sub == 4) { // polished
        c *= 1.05;
        rough = clamp(rough - 0.20, 0.02, 1.0);
        h += 0.02;
    } else if (sub == 5) { // rough timber
        h += abs(fine) * 0.08;
        rough = clamp(rough + 0.10, 0.02, 1.0);
    } else if (sub == 2) { // parquet: alternate block grain orientation
        float block = mod(floor(uv.x * p.shapeA.x) + floor(uv.y * p.shapeA.x), 2.0);
        if (block > 0.5) {
            float rings2 = sin((puv.x * p.extraA.y + warpN) * 6.2831853) * 0.5 + 0.5;
            c = mix(c, p.colorB.rgb, rings2 * 0.18);
        }
    }
    // Moss / dirt in joints.
    float moss = smoothstep(0.38, 0.82, p.shapeC.w * 0.8 + joint * 0.45 +
                                           procTileFbm(wuv, 3.0, 2, 0.5, 2.0,
                                                       seed + 23.0) * 0.4);
    c = mix(c, p.colorD.rgb, moss * p.shapeC.w * 0.55);
    // cracks along the grain
    float crackLine = 1.0 - smoothstep(0.0, 0.035,
                                       abs(procTileFbm(vec2(puv.x * 3.0, puv.y * 0.7),
                                                       p.shapeA.x * 2.0, 2, 0.5, 2.0,
                                                       seed + 29.0)));
    float cracks = crackLine * p.shapeC.z * (0.3 + 0.7 * smoothstep(0.2, 0.9, 1.0 - fy));
    c = mix(c, p.colorC.rgb, clamp(cracks * 0.55, 0.0, 0.6));
    h -= cracks * 0.10;
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough + (hash - 0.5) * 0.10 + grain * 0.04, 0.02, 1.0);
    o.ao = clamp(procJointAO(edge, jointW, p.shapeA.w + 0.30) *
                     (1.0 - knots.f1 * 0.10), 0.0, 1.0);
    return o;
}

// ── Bark ────────────────────────────────────────────────────────────────
ProcTexSample procBark(const ProceduralTextureParamsGpu p, vec2 uv,
                       vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    const float cols = max(1.0, floor(p.shapeA.x + 0.5));
    const float fiber = max(2.0, floor(p.extraA.y + 0.5));
    // Stretch noise vertically for bark ridges/furrows. The trunk is a solid
    // cylinder-like body: ridges are rounded vertical capsules standing proud
    // of a recessed furrow floor.
    const float ridgeWarp = procSliceFbm(wuv, 2.0, 0.37, 3, seed + 3.0) *
                            p.shapeB.y * 0.15;
    vec2 nuv = vec2(uv.x * cols + ridgeWarp, uv.y * 2.0);
    float ridgeN = procSliceFbm(nuv, fiber, 0.71, 4, seed + 7.0);
    float ridges = 1.0 - abs(ridgeN);
    const float fineAlong = max(2.0, floor(fiber * 1.5 + 0.5));
    float fine = procTileFbm3(vec3(uv.x * fineAlong, uv.y * 3.0, 0.43 * fineAlong),
                              vec3(fineAlong, 3.0, fineAlong),
                              3, 0.5, 2.0, seed + 11.0);
    float grain = procSliceFbm(uv, p.shapeC.x, 0.83, 3, seed + 17.0);
    float cellHash2 = 0.5;
    ProcVoronoi plates = procTileVoronoiAniso(uv, cols * 1.2, cols * 0.7,
                                              p.extraA.z, seed + 19.0, cellHash2);
    float plateEdge = smoothstep(0.015, p.shapeA.z * 1.3 + 0.035, plates.edge);
    // Rounded vertical capsule per ridge: the top cap gives the bark ridge its
    // rounded crest and the flanks are the furrow walls.
    const float ridgeTop = procBarrelTop((ridges * 2.0 - 1.0), 1.0);
    const float plateTop = procDomeTop(vec2(plates.f1, 0.0), 0.52, 1.0);
    float h = 0.26 + ridgeTop * 0.30 + plateTop * plateEdge * 0.12 +
              fine * 0.09 + grain * 0.03;
    float ao = procJointAO(plates.edge, 0.02 + p.shapeA.z * 1.3,
                           clamp(p.shapeA.w + 0.25, 0.0, 0.9));
    ao *= 0.72 + 0.28 * ridgeTop;
    vec3 c = mix(p.colorA.rgb, p.colorB.rgb,
                 clamp(ridges * 0.6 + (0.5 + 0.5 * fine) * 0.4, 0.0, 1.0));
    c *= 0.82 + 0.35 * plateEdge;
    c = procColorJitter(c, plates.cellHash, p.extraA.w, seed);
    if (sub == 1) { // ridged
        h = 0.24 + ridgeTop * 0.36 + plateTop * plateEdge * 0.10 + grain * 0.03;
        ao *= 0.66 + 0.34 * ridgeTop;
    } else if (sub == 2) { // smooth
        h = 0.42 + ridgeTop * 0.10 + fine * 0.07 + grain * 0.03;
        ao = mix(1.0, ao, 0.45);
        c = mix(c, p.colorB.rgb, 0.18);
    } else if (sub == 3) { // peeling
        float peel = smoothstep(0.35, 0.72, ridges);
        c = mix(p.colorD.rgb, c, clamp(peel, 0.0, 1.0));
        // Peeling flakes are thin curved shells lifted off the surface.
        h += ridgeTop * peel * 0.12;
        ao *= 1.0 - 0.22 * peel * (1.0 - ridges);
    } else if (sub == 4) { // pine plate
        h = 0.18 + plateTop * plateEdge * 0.44 + ridgeTop * 0.10 + grain * 0.03;
        ao = procJointAO(plates.edge, 0.02 + p.shapeA.z * 1.6,
                         clamp(p.shapeA.w + 0.40, 0.0, 0.95));
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(plates.cellHash * 0.82 + 0.1, 0.0, 1.0));
        c *= 0.8 + 0.4 * plateEdge;
    } else if (sub == 5) { // cork
        const float poreCells = max(2.0, floor(cols * 2.0 + 0.5));
        const vec2 poreLocal = fract(uv * poreCells) - 0.5;
        const float poreTop = procDomeTop(vec2(poreLocal.x * 2.0, 0.0), 0.5, 1.0);
        float pores = 1.0 - smoothstep(0.02, 0.16, poreTop);
        h = 0.44 + grain * 0.07 - pores * p.shapeC.y * 0.22 + ridgeTop * 0.04;
        ao *= 1.0 - pores * p.shapeC.y * 0.45;
        c = mix(c, p.colorC.rgb, pores * p.shapeC.y * 0.55);
    } else if (sub == 6) { // grey weathered
        c = mix(c, p.colorB.rgb, 0.25);
        c *= 0.86 + 0.22 * (0.5 + 0.5 * grain);
    }
    float crack = 1.0 - smoothstep(0.01, 0.07 * max(p.shapeC.z, 0.05) + 0.02,
                                   plates.edge);
    h -= crack * p.shapeA.w * 0.30;
    ao *= 1.0 - crack * (0.25 + p.shapeA.w * 0.5);
    c = mix(c, p.colorC.rgb, crack * 0.80);
    float moss = smoothstep(0.38, 0.82, p.shapeC.w * 0.9 + crack * 0.25 +
                                       procSliceFbm(wuv, 3.0, 0.57, 3,
                                                    seed + 31.0) * 0.45);
    c = mix(c, p.colorD.rgb, moss * p.shapeC.w * 0.65);
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(p.surfaceA.x + fine * 0.05 + (1.0 - plateEdge) * 0.10,
                        0.02, 1.0);
    o.ao = clamp(ao, 0.0, 1.0);
    return o;
}

// ── Metal / tech ────────────────────────────────────────────────────────
ProcTexSample procMetal(const ProceduralTextureParamsGpu p, vec2 uv,
                        vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    const float cells = max(1.0, floor(p.shapeA.x + 0.5));
    const float grain = procSliceFbm(uv, p.shapeC.x, 0.77, 2, seed + 3.0);
    const float fine = procSliceFbm(uv, p.shapeB.x * 2.0, 0.51, 3, seed + 7.0);
    float h = 0.5;
    vec3 c = p.colorA.rgb;
    float rough = p.surfaceA.x;
    float joint = 0.0;
    float hash = 0.5;
    float ao = 1.0;
    if (sub == 0) { // brushed: stretched directional streaks
        const float brushAlong = 5.0;
        float streak = procTileFbm3(
            vec3(uv.x * brushAlong, uv.y * p.shapeC.x * 0.6,
                 0.43 * brushAlong),
            vec3(brushAlong, max(2.0, floor(p.shapeC.x * 0.6)), brushAlong),
            3, 0.55, 2.0, seed + 11.0);
        h = 0.50 + streak * 0.06 + grain * 0.02;
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * streak, 0.0, 1.0));
        c *= 0.90 + 0.22 * (0.5 + 0.5 * fine);
        rough = clamp(rough + streak * 0.06, 0.02, 1.0);
    } else if (sub == 8) { // diamond plate raised lozenges
        vec2 q = uv * cells * 2.0;
        vec2 cell = floor(q);
        vec2 f = fract(q);
        float orient = mod(cell.x + cell.y, 2.0);
        vec2 d = orient > 0.5 ? vec2(f.x - 0.5, f.y - 0.5) : vec2(f.y - 0.5, f.x - 0.5);
        vec2 r = vec2(d.x * 0.55 + d.y * 0.85, -d.x * 0.85 + d.y * 0.55);
        // Each lozenge is a raised truncated prism with a rounded rim, not a
        // flat mask: the top cap gives the highlight and the flanks the AO.
        const float lozenge = procRoundBoxTop(
            r, vec3(0.20, 0.075, 0.11), 0.055);
        const float diamond = smoothstep(0.0, 0.02, lozenge);
        h = 0.38 + lozenge * 0.26 + grain * 0.02;
        ao = 1.0 - 0.30 * (1.0 - smoothstep(0.0, 0.16, length(r)));
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(diamond * 0.65 + 0.2, 0.0, 1.0));
        rough = clamp(rough - diamond * 0.08 + (1.0 - diamond) * 0.08, 0.02, 1.0);
    } else if (sub == 9) { // rusted steel
        float rust = smoothstep(0.32, 0.75,
                                p.colorD.a * 1.1 + 0.5 * procSliceFbm(wuv, 3.0,
                                                                     0.37, 3,
                                                                     seed + 13.0));
        // Corrosion pits are real hemispherical bites out of the plate.
        const float pitCells = max(2.0, floor(cells * 2.0 + 0.5));
        const vec2 pitLocal = fract(uv * pitCells) - 0.5;
        const float pitDepth = 0.08 + 0.14 * procHash2(floor(uv * pitCells),
                                                       seed + 17.0);
        const float pitTop = procDomeTop(pitLocal, 0.5, 1.0);
        float pits = 1.0 - smoothstep(0.02, 0.20, pitTop);
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * fine, 0.0, 1.0));
        c = mix(c, p.colorD.rgb, clamp(rust * 0.85 + pits * 0.25, 0.0, 1.0));
        c *= 0.84 + 0.26 * (0.5 + 0.5 * grain) - pits * p.shapeC.y * 0.15;
        h = 0.48 + rust * 0.07 + grain * 0.04 - pitTop * pitDepth * p.shapeC.y;
        ao = 1.0 - clamp(pitTop * p.shapeC.y * 0.9, 0.0, 0.6);
        rough = clamp(rough + rust * 0.25 + pits * 0.10, 0.02, 1.0);
    } else if (sub == 1) { // interlocking chevron / diamond tread plate
        vec2 q = uv * cells;
        vec2 f = fract(q) - 0.5;
        float arm = min(abs(f.x + f.y), abs(f.x - f.y));
        float chevron = 1.0 - smoothstep(0.055, 0.15, arm);
        float seam = 1.0 - smoothstep(0.02, 0.065,
                                      min(min(f.x + 0.5, 0.5 - f.x),
                                          min(f.y + 0.5, 0.5 - f.y)));
        // The tread rib is a rounded V-section bar standing on the plate.
        const float rib = procRoundBoxTop(
            vec2(arm, f.x * 0.0), vec3(0.055, 0.5, 0.10), 0.035);
        h = 0.41 + rib * 0.24 + grain * 0.02;
        ao = 1.0 - seam * 0.45;
        c = mix(p.colorA.rgb, p.colorB.rgb,
                clamp(chevron * 0.65 + 0.15 + fine * 0.12, 0.0, 1.0));
        c = mix(c, p.colorC.rgb, seam * 0.85);
        c *= 0.92 + 0.16 * (0.5 + 0.5 * fine);
        rough = clamp(rough + seam * 0.10 + grain * 0.03, 0.02, 1.0);
    } else if (sub == 10) { // plastic mesh: grid of holes
        vec2 q = uv * cells;
        vec2 f = fract(q);
        vec2 cc = abs(f - 0.5);
        float hole = smoothstep(0.26, 0.30, max(cc.x, cc.y));
        float rim = 1.0 - hole;
        float edge = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y));
        joint = 1.0 - smoothstep(0.10, 0.16, edge);
        // The strands are rounded bars framing a real through-hole.
        const float strand = procRoundBoxTop(
            vec2(cc.x, 0.0), vec3(0.5, 0.5, 0.18), 0.10);
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(rim * 0.5 + 0.2, 0.0, 1.0));
        c = mix(c, p.colorC.rgb, hole * 0.85);
        h = 0.30 + strand * 0.28 + grain * 0.02;
        ao = 1.0 - hole * 0.55;
        rough = clamp(rough + rim * 0.1, 0.02, 1.0);
    } else {
        // Panels / plates / greeble / sci-fi layouts use grid cells.
        int mode = 1;
        float aspect = p.shapeA.y;
        if (sub == 4 || sub == 5 || sub == 6 || sub == 7) aspect = 1.0 + (sub == 4 ? 0.2 : 0.5);
        if (sub == 2) aspect = 1.5;
        if (sub == 3) aspect = 1.8;
        ProcGrid g = procGridCell(wuv, cells, aspect, mode, p.extraA.z, seed + 23.0);
        float jw = clamp(p.shapeA.z, 0.01, 0.2);
        joint = 1.0 - smoothstep(jw, jw + 0.02, g.edge);
        float bevel = 1.0 - smoothstep(jw, jw + 0.12, g.edge);
        hash = g.hash;
        // Each panel is a raised plate with a rounded rim; surrounding seams
        // are recessed channels.
        const float rimR = clamp(p.shapeD.y, 0.0, 1.0) * 0.10 + 0.02;
        const float plateTop = procRoundBoxTop(
            g.local - 0.5, vec3(0.5 - jw, 0.5 - jw, max(0.5 - rimR, 0.02)),
            rimR);
        float panelH = 0.28 + plateTop * 0.26 + (g.hash - 0.5) * 0.05 +
                       grain * 0.02;
        vec3 panelC = mix(p.colorA.rgb, p.colorB.rgb,
                          clamp(g.hash * 0.65 + 0.2 * (0.5 + 0.5 * fine), 0.0, 1.0));
        if (sub == 4 || sub == 5 || sub == 6 || sub == 7) {
            // Tech greeble: recessed rectangles + raised strips within each cell.
            vec2 f = g.local;
            vec2 cc = abs(f - 0.5);
            float inset = step(0.10, cc.x) * step(0.10, cc.y);
            float strip = inset * step(0.32, abs(f.x - 0.5) + abs(f.y - 0.5) * 1.7);
            float accent = step(0.46, f.y) * step(f.y, 0.56) * step(0.18, f.x) * step(f.x, 0.82);
            panelH += strip * 0.07 - accent * 0.04;
            panelC = mix(panelC, p.colorD.rgb, clamp(accent * p.colorD.a * 1.15, 0.0, 0.85));
            panelC *= 0.88 + 0.18 * strip;
            ao *= 1.0 - accent * 0.22;
        }
        if (sub == 2) { // rivets near plate corners
            vec2 f = g.local;
            // Rivet heads are hemispherical bosses, not a flat dot.
            float r0 = procSphereTop(f - vec2(0.12, 0.14), 0.055);
            float r1 = procSphereTop(f - vec2(0.88, 0.86), 0.055);
            float rivet = max(r0, r1);
            panelH += rivet * 0.09;
            ao *= 1.0 - 0.22 * (1.0 - smoothstep(0.0, 0.05,
                                                 min(length(f - vec2(0.12, 0.14)),
                                                     length(f - vec2(0.88, 0.86)))));
            panelC = mix(panelC, p.colorB.rgb * 1.1,
                         smoothstep(0.0, 0.04, rivet) * 0.4);
        }
        h = panelH - joint * p.shapeA.w * 0.22;
        ao *= procJointAO(g.edge, jw, clamp(p.shapeA.w + 0.30, 0.0, 0.95));
        c = mix(panelC, p.colorC.rgb, joint * 0.85);
        rough = clamp(rough + (g.hash - 0.5) * 0.10 + joint * 0.10 +
                    grain * 0.03, 0.02, 1.0);
    }
    // Rust / dust / wear accents on metal.
    if (sub != 9) {
        float wear = smoothstep(0.42, 0.82, p.colorD.a * 0.8 +
                                             procSliceFbm(wuv, 3.0, 0.57, 3,
                                                          seed + 31.0) * 0.6);
        c = mix(c, p.colorD.rgb, wear * p.shapeC.w * 0.6 + wear * 0.10);
        h += wear * p.shapeB.z * 0.04;
        ao *= 1.0 - wear * 0.08;
    }
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough, 0.02, 1.0);
    o.ao = clamp(ao, 0.0, 1.0);
    return o;
}

// ── Coating / plaster / floor ───────────────────────────────────────────
ProcTexSample procCoating(const ProceduralTextureParamsGpu p, vec2 uv,
                          vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    const float macro = procSliceFbm(wuv, max(1.0, p.extraA.x * 2.0), 0.37, 4,
                                     seed + 3.0);
    const float detail = procSliceFbm(uv, p.shapeB.x, 0.63, 3, seed + 7.0);
    const float grain = procSliceFbm(uv, p.shapeC.x, 0.81, 3, seed + 11.0);
    float h = 0.5 + macro * 0.07 + detail * 0.04;
    vec3 c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * macro, 0.0, 1.0));
    float rough = p.surfaceA.x;
    float joint = 0.0;
    float ao = 1.0;
    if (sub == 1) { // rough stucco
        // Troweled stucco: 3D noise body plus shallow trowel ridges.
        const float stuccoF = max(2.0, floor(p.shapeB.x * 2.5 + 0.5));
        float stucco = procTileFbm3(
            vec3(uv.x * stuccoF, uv.y * stuccoF, 0.47 * stuccoF),
            vec3(stuccoF, stuccoF, stuccoF), 3, 0.55, 2.0, seed + 13.0);
        h += stucco * 0.09;
        ao = 0.88 + 0.12 * (0.5 + 0.5 * stucco);
        c *= 0.88 + 0.20 * (0.5 + 0.5 * detail);
    } else if (sub == 2) { // cracked plaster
        float cellHash2 = 0.5;
        ProcVoronoi v = procTileVoronoiAniso(wuv, max(1.0, p.shapeA.x),
                                             max(1.0, p.shapeA.x),
                                             p.extraA.z, seed + 17.0, cellHash2);
        float crack = 1.0 - smoothstep(0.008, 0.06 * p.shapeC.z + 0.012, v.edge);
        float fineCrack = 1.0 - smoothstep(0.01, 0.05, abs(detail) * p.shapeC.z);
        float crackMask = max(crack, fineCrack * 0.6);
        // The plaster plates are shallow domes; the crack is the real gap.
        const float plate = procDomeTop(vec2(v.f1, 0.0), 0.55, 1.0);
        h = 0.44 + plate * 0.07 + macro * 0.04 - crackMask * p.shapeA.w * 0.18;
        ao = 1.0 - clamp(crackMask * (0.28 + p.shapeA.w * 0.55), 0.0, 0.85);
        c = mix(c, p.colorC.rgb, crackMask * 0.75);
        rough = clamp(rough + crackMask * 0.08, 0.02, 1.0);
        joint = crackMask;
    } else if (sub == 3) { // asphalt
        // Aggregate is a bed of embedded stones: each cell is a rounded
        // ellipsoid cap and the bitumen is the recessed matrix between them.
        const float aggrCells = max(3.0, floor(p.shapeC.x * 2.0 + 0.5));
        const vec2 aggrCell = floor(uv * aggrCells);
        const vec2 aggrLocal = fract(uv * aggrCells) - 0.5;
        const float aggrHash = procHash2(aggrCell, seed + 23.0);
        const vec3 aggrR = vec3(0.30 + 0.14 * aggrHash,
                                0.28 + 0.14 * fract(aggrHash * 5.9),
                                0.05 + 0.10 * fract(aggrHash * 11.3));
        const float stoneTop = procEllipsoidTop(aggrLocal, aggrR);
        const float stone = smoothstep(0.0, 0.08, stoneTop);
        c = mix(c, p.colorD.rgb, stone * 0.55 + p.colorD.a * 0.1);
        c *= 0.82 + 0.32 * stone;
        h = 0.40 + stoneTop * 0.16 + detail * 0.04;
        ao = 1.0 - 0.30 * (1.0 - stone);
        float crack = 1.0 - smoothstep(0.008, 0.05 * p.shapeC.z + 0.01,
                                       procTileVoronoi(uv, aggrCells * 0.7,
                                                       p.extraA.z, seed + 27.0).edge);
        c = mix(c, p.colorC.rgb, crack * 0.55);
        h -= crack * 0.08;
        ao *= 1.0 - crack * 0.35;
    } else if (sub == 4) { // linoleum (checkerboard sheet)
        const float canvas = max(2.0, floor(p.shapeA.x + 0.5));
        vec2 q = uv * canvas;
        vec2 cell = floor(q);
        float checker = mod(cell.x + cell.y, 2.0);
        c = mix(p.colorA.rgb, p.colorB.rgb, checker);
        float marble = procSliceFbm(uv, 5.0, 0.43, 3, seed + 29.0);
        c *= 0.90 + 0.16 * (0.5 + 0.5 * marble) + 0.04 * (0.5 + 0.5 * detail);
        // Flat pressed sheet: micro relief only, no plate geometry.
        h = 0.50 + (0.5 + 0.5 * marble) * 0.02 + detail * 0.006;
        rough = clamp(rough - 0.16, 0.02, 1.0);
    } else if (sub == 5) { // terrazzo
        float cellHash2 = 0.5;
        ProcVoronoi v = procTileVoronoiAniso(uv, max(2.0, p.shapeA.x * 2.0),
                                             max(2.0, p.shapeA.x * 2.0),
                                             p.extraA.z, seed + 31.0, cellHash2);
        float chip = 1.0 - smoothstep(0.12, 0.42, v.edge);
        vec3 chipC = mix(p.colorB.rgb, p.colorD.rgb, v.cellHash);
        c = mix(p.colorA.rgb, chipC, clamp(chip * 0.75, 0.0, 1.0));
        c *= procFaceValue(v.cellHash);
        // Polished terrazzo: chips are cut flush, only a faint edge shadow.
        h = 0.5 + chip * 0.012 + detail * 0.012;
        ao = 1.0 - 0.10 * chip;
        rough = clamp(p.surfaceA.x - 0.14, 0.02, 1.0);
    } else if (sub == 6) { // painted concrete
        float peelN = procSliceFbm(wuv, 4.0, 0.57, 3, seed + 37.0);
        float peel = smoothstep(0.42, 0.78, peelN * 0.8 + p.colorD.a * 0.55);
        c = mix(c, p.colorD.rgb, peel * 0.55);
        float crack = 1.0 - smoothstep(0.008, 0.045 * p.shapeC.z + 0.01,
                                       abs(detail));
        c = mix(c, p.colorC.rgb, crack * 0.5);
        // Paint flakes are thin lifted shells over a recessed substrate.
        h = 0.47 + detail * 0.04 + peel * 0.03 - crack * 0.05;
        ao = 1.0 - 0.18 * (1.0 - smoothstep(0.0, 0.35, peelN));
        ao *= 1.0 - crack * 0.30;
    } else if (sub == 7) { // pavement stone
        float cellHash2 = 0.5;
        ProcVoronoi v = procTileVoronoiAniso(wuv, max(1.0, p.shapeA.x),
                                             max(1.0, p.shapeA.x * p.shapeA.y),
                                             p.extraA.z, seed + 41.0, cellHash2);
        joint = 1.0 - smoothstep(0.012, p.shapeA.z * 0.75 + 0.025, v.edge);
        // Each paving stone is a rounded slab; the joint is the real gap.
        const float slab = procDomeTop(vec2(v.f1, 0.0), 0.56, 1.0);
        h = 0.28 + slab * 0.34 + (v.cellHash - 0.5) * 0.10 + grain * 0.04 -
            joint * p.shapeA.w * 0.20;
        ao = procJointAO(v.edge, 0.012 + p.shapeA.z * 0.75,
                         clamp(p.shapeA.w + 0.30, 0.0, 0.95));
        c = mix(p.colorA.rgb, p.colorB.rgb,
                clamp(v.cellHash * 0.75 + 0.25 * (0.5 + 0.5 * detail), 0.0, 1.0));
        c = procColorJitter(c, v.cellHash, p.extraA.w, seed);
        c = mix(c, p.colorD.rgb, clamp(p.shapeC.w * 0.65 * joint, 0.0, 0.55));
        c = mix(c, p.colorC.rgb, joint * 0.8);
        rough = clamp(p.surfaceA.x + (v.cellHash - 0.5) * 0.10 + grain * 0.04, 0.02, 1.0);
    } else if (sub == 8) { // concrete
        float pour = procSliceFbm(wuv, 3.0, 0.39, 4, seed + 43.0);
        const float poreCells = max(2.0, floor(p.shapeC.x * 0.7 + 0.5));
        const vec2 poreLocal = fract(uv * poreCells) - 0.5;
        const float poreTop = procDomeTop(poreLocal, 0.5, 1.0);
        float pore = 1.0 - smoothstep(0.02, 0.18, poreTop);
        h = 0.47 + pour * 0.06 - poreTop * p.shapeC.y * 0.16;
        ao = 1.0 - clamp(pore * p.shapeC.y * 0.55, 0.0, 0.7);
        c *= 0.88 + 0.20 * (0.5 + 0.5 * pour) - pore * p.shapeC.y * 0.18;
        rough = clamp(rough + grain * 0.04, 0.02, 1.0);
    }
    // Shared trowel/mottling variation.
    c = procColorJitter(c, procTileValue(uv, 5.0, seed + 53.0), 0.20, seed);
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough, 0.02, 1.0);
    return o;
}

// ── Organic / crystal / abstract ────────────────────────────────────────
ProcTexSample procOrganic(const ProceduralTextureParamsGpu p, vec2 uv,
                          vec2 wuv, float seed) {
    ProcTexSample o;
    o.ao = 1.0;
    const int sub = int(p.header.z);
    const float cells = max(1.0, floor(p.shapeA.x + 0.5));
    const float macro = procSliceFbm(wuv, max(1.0, p.extraA.x * 2.0), 0.37, 4,
                                     seed + 3.0);
    const float fine = procSliceFbm(uv, p.shapeB.x * 2.0, 0.63, 3, seed + 7.0);
    const float grain = procSliceFbm(uv, p.shapeC.x, 0.81, 3, seed + 11.0);
    float h = 0.5 + macro * 0.09 + fine * 0.04;
    vec3 c = mix(p.colorA.rgb, p.colorB.rgb, clamp(0.5 + 0.5 * macro, 0.0, 1.0));
    float rough = p.surfaceA.x;
    float ao = 1.0;
    if (sub == 0) { // swirling abstract: marbled bands
        float warpN = procSliceFbm(wuv, 2.0, 0.43, 4, seed + 13.0);
        float phase = (uv.x * 2.0 + uv.y * p.shapeA.y + warpN * p.shapeB.y) * 6.2831853;
        float band = sin(phase) * 0.5 + 0.5;
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(band * 0.85 + macro * 0.2, 0.0, 1.0));
        c = mix(c, p.colorD.rgb, clamp(smoothstep(0.75, 0.98, band) * p.colorD.a, 0.0, 0.8));
        // Swirled resin ribbons: a soft 3D ridge per band.
        h = 0.44 + procBarrelTop((band - 0.5) * 2.0, 0.5) * 0.10 + macro * 0.06;
        ao = 0.90 + 0.10 * band;
    } else if (sub == 1) { // cellular abstract
        float h2 = 0.5;
        ProcVoronoi v = procTileVoronoiAniso(wuv, cells * p.shapeA.y, cells,
                                             p.extraA.z, seed + 17.0, h2);
        float cellEdge = smoothstep(0.015, p.shapeA.z * 1.2 + 0.04, v.edge);
        // Cells are rounded blobs with a real crease at their boundary.
        const float blob = procDomeTop(vec2(v.f1, 0.0), 0.54, 1.0);
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(v.cellHash * 0.8 + h2 * 0.2, 0.0, 1.0));
        c = mix(p.colorC.rgb, c, clamp(cellEdge * 1.1, 0.0, 1.0));
        h = 0.28 + blob * 0.36 + (v.cellHash - 0.5) * 0.10 + fine * 0.04;
        ao = procJointAO(v.edge, 0.015 + p.shapeA.z * 1.2,
                         clamp(p.shapeA.w + 0.30, 0.0, 0.9));
    } else if (sub == 2) { // wavy abstract
        float warpN = procSliceFbm(wuv, 3.0, 0.57, 3, seed + 19.0);
        float wave = sin((uv.x * p.shapeA.x * 2.0 + warpN * p.shapeB.y * 1.5) * 6.2831853 +
                         sin(uv.y * 6.2831853 * 2.0) * 0.8) * 0.5 + 0.5;
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(wave * 0.75 + macro * 0.25, 0.0, 1.0));
        c = mix(c, p.colorD.rgb, clamp(smoothstep(0.8, 0.98, wave) * p.colorD.a, 0.0, 0.7));
        h = 0.44 + procBarrelTop((wave - 0.5) * 2.0, 0.5) * 0.12 + fine * 0.04;
        ao = 0.92 + 0.08 * wave;
    } else if (sub == 3) { // flesh
        float h2 = 0.5;
        ProcVoronoi v = procTileVoronoiAniso(wuv, cells * 1.4, cells * 1.4,
                                             p.extraA.z, seed + 23.0, h2);
        float cellEdge = smoothstep(0.015, 0.10, v.edge);
        // Soft tissue: broad domes separated by shallow creases.
        const float bulge = procDomeTop(vec2(v.f1, 0.0), 0.56, 1.0);
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(v.cellHash * 0.5 + macro * 0.5, 0.0, 1.0));
        c = mix(c, p.colorD.rgb, clamp(smoothstep(0.55, 0.82, macro) * 0.45, 0.0, 0.5));
        c = mix(c, p.colorC.rgb, (1.0 - cellEdge) * 0.55);
        h = 0.34 + bulge * 0.28 + macro * 0.07 + fine * 0.04;
        ao = procJointAO(v.edge, 0.10, 0.35);
        rough = clamp(p.surfaceA.x + (1.0 - cellEdge) * 0.12 - 0.08, 0.02, 1.0);
    } else if (sub == 4) { // lava crust
        float h2 = 0.5;
        ProcVoronoi v = procTileVoronoiAniso(wuv, cells * p.shapeA.y, cells,
                                             p.extraA.z, seed + 29.0, h2);
        float crust = smoothstep(0.02, p.shapeA.z * 1.5 + 0.04, v.edge);
        float glow = (1.0 - crust) * p.colorD.a;
        float hot = smoothstep(0.42, 0.72,
                               0.5 + 0.5 * procSliceFbm(wuv, 3.0, 0.71, 3, seed + 31.0));
        vec3 crustCol = mix(p.colorA.rgb, p.colorB.rgb,
                            clamp(v.cellHash * 0.7 + fine * 0.2 + 0.1, 0.0, 1.0));
        // Cooled crust plates sit proud; the fissures between them are deep.
        const float plateTop = procDomeTop(vec2(v.f1, 0.0), 0.56, 1.0);
        c = mix(crustCol, p.colorD.rgb, clamp(glow * 1.25 + hot * 0.12 * p.colorD.a, 0.0, 1.0));
        c *= 0.85 + 0.25 * (0.5 + 0.5 * grain);
        h = 0.26 + plateTop * 0.44 + (v.cellHash - 0.5) * 0.10 - glow * 0.05 +
            fine * 0.05;
        ao = procJointAO(v.edge, 0.02 + p.shapeA.z * 1.5,
                         clamp(p.shapeA.w + 0.45, 0.0, 0.95));
        rough = clamp(p.surfaceA.x + (1.0 - crust) * 0.10, 0.02, 1.0);
    } else if (sub == 5 || sub == 6) { // crystal / sapphire / crystal metal
        float h2 = 0.5;
        ProcVoronoi v = procTileVoronoiAniso(wuv, cells * p.shapeA.y, cells,
                                             p.extraA.z, seed + 37.0, h2);
        float facet = smoothstep(0.015, 0.15, v.edge);
        float facet2 = smoothstep(0.15, 0.55, v.edge);
        c = mix(p.colorA.rgb, p.colorB.rgb,
                clamp(v.cellHash * 0.75 + facet2 * 0.25, 0.0, 1.0));
        c = mix(c, p.colorD.rgb, clamp((1.0 - facet) * p.colorD.a * 0.75 +
                                           facet2 * p.colorD.a * 0.12, 0.0, 0.85));
        c = mix(p.colorC.rgb, c, clamp(facet * 1.05, 0.0, 1.0));
        // Crystal shards are faceted prisms: a flat top at per-cell height with
        // a steep rim, so neighbouring shards read as cut stone.
        const float shardTop = procDomeTop(vec2(v.f1, 0.0), 0.54, 1.0);
        const float faceted = floor(shardTop * 4.0 + 0.5) * 0.25;
        h = 0.28 + mix(shardTop, faceted, 0.6) * 0.34 + v.cellHash * 0.10 +
            fine * 0.03;
        ao = procJointAO(v.edge, 0.015 + p.shapeA.z * 1.2, 0.55);
        float vein = 1.0 - smoothstep(0.008, 0.035,
                                      abs(procSliceFbm(wuv, 5.0, 0.47, 3, seed + 41.0)));
        c = mix(c, p.colorC.rgb, vein * p.shapeC.z * 0.45);
        rough = clamp(p.surfaceA.x + (1.0 - facet) * 0.15, 0.02, 1.0);
    } else if (sub == 7) { // marble vein
        float warpN = procSliceFbm(wuv, 3.0, 0.33, 4, seed + 43.0);
        float veinT = sin((uv.x * p.shapeA.x * 1.5 + uv.y * p.shapeA.y * 2.0 +
                           warpN * p.shapeB.y) * 6.2831853) * 0.5 + 0.5;
        float vein = smoothstep(0.72, 0.96, veinT);
        c = mix(p.colorA.rgb, p.colorB.rgb, clamp(veinT * 0.5 + macro * 0.35, 0.0, 1.0));
        c = mix(c, p.colorC.rgb, clamp(vein * p.shapeC.z * 1.2, 0.0, 0.85));
        // Polished marble slab: very shallow relief, veins are flush.
        h = 0.49 + vein * 0.03 + macro * 0.03 + fine * 0.02;
        ao = 0.96 + 0.04 * (1.0 - vein);
        rough = clamp(p.surfaceA.x + vein * 0.05, 0.02, 1.0);
    } else if (sub == 8) { // plaid abstract
        float bands = max(2.0, floor(p.shapeA.x + 0.5));
        vec2 q = uv * bands;
        float warpN = procSliceFbm(wuv, 2.0, 0.59, 3, seed + 47.0) *
                      p.shapeB.y * 0.35;
        q += vec2(warpN, -warpN);
        float a = abs(fract(q.x + q.y) - 0.5) * 2.0;
        float b = abs(fract(q.x - q.y) - 0.5) * 2.0;
        float bandA = smoothstep(0.35, 0.85, a);
        float bandB = smoothstep(0.35, 0.85, b);
        float mixT = clamp(bandA * 0.45 + bandB * 0.45 + macro * 0.20, 0.0, 1.0);
        c = mix(p.colorA.rgb, p.colorB.rgb, mixT);
        float line = max(smoothstep(0.90, 0.98, bandA),
                         smoothstep(0.90, 0.98, bandB));
        c = mix(c, p.colorD.rgb, line * p.colorD.a * 0.70);
        // Woven plaid: crossing threads are shallow rounded bars.
        const float weave = max(procBarrelTop((bandA - 0.5) * 2.0, 0.5),
                                procBarrelTop((bandB - 0.5) * 2.0, 0.5));
        h = 0.44 + weave * 0.10 + line * 0.03 + fine * 0.03;
        ao = 0.88 + 0.12 * weave;
    } else { // concentric rings
        float cellsR = max(2.0, floor(p.shapeA.x + 0.5));
        vec2 q = uv * cellsR;
        vec2 f = fract(q) - 0.5;
        float r = length(f);
        float ring = 0.5 + 0.5 * sin(r * 6.2831853 * 4.0 + macro * 1.2);
        float ridge = smoothstep(0.35, 0.75, ring);
        c = mix(p.colorA.rgb, p.colorB.rgb, ridge);
        c = mix(c, p.colorD.rgb,
                clamp(smoothstep(0.82, 0.98, ring) * p.colorD.a, 0.0, 0.75));
        // Concentric growth ridges: each ring is a torus cross-section.
        const float ringTop = procBarrelTop(ring * 2.0 - 1.0, 0.85);
        h = 0.40 + ringTop * 0.20 + fine * 0.03;
        ao = 0.82 + 0.18 * ringTop;
    }
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough, 0.02, 1.0);
    o.ao = clamp(ao, 0.0, 1.0);
    return o;
}

// Common final adjustments shared by every family.
ProcTexSample procEvaluateTexture(const ProceduralTextureParamsGpu p, vec2 uv) {
    const float seed = procTexSeed(p);
    // Periodic domain warp; wuv stays in tile space.
    const float warpF = max(1.0, floor(p.extraA.x * 2.0 + 0.5));
    vec2 warp = vec2(procTileFbm(uv, warpF, 3, 0.55, 2.0, seed + 101.0),
                     procTileFbm(uv, warpF, 3, 0.55, 2.0, seed + 211.0));
    vec2 wuv = uv + warp * p.shapeB.y * 0.06;

    const int family = int(p.header.y);
    ProcTexSample o;
    o.ao = 1.0;
    if (family == 0) o = procGround(p, uv, wuv, seed);
    else if (family == 1) o = procGrass(p, uv, wuv, seed);
    else if (family == 2) o = procRock(p, uv, wuv, seed);
    else if (family == 3) o = procSand(p, uv, wuv, seed);
    else if (family == 4) o = procMud(p, uv, wuv, seed);
    else if (family == 5) o = procGravel(p, uv, wuv, seed);
    else if (family == 6) o = procMasonry(p, uv, wuv, seed);
    else if (family == 7) o = procTile(p, uv, wuv, seed);
    else if (family == 8) o = procWood(p, uv, wuv, seed);
    else if (family == 9) o = procBark(p, uv, wuv, seed);
    else if (family == 10) o = procMetal(p, uv, wuv, seed);
    else if (family == 11) o = procCoating(p, uv, wuv, seed);
    else o = procOrganic(p, uv, wuv, seed);

    // Shared macro / micro variation so every material has organic breakup.
    // The shared fields are slices of the same periodic 3D noise domain used by
    // the family evaluators, so they stay seamless and depth-coherent.
    const float macroF = max(1.0, floor(p.extraA.x * 2.0 + 0.5));
    const float macro = procSliceFbm(wuv, macroF, 0.29, 3, seed + 307.0);
    const float detailF = max(1.0, floor(p.shapeB.x + 0.5));
    const float detailN = procSliceFbm(uv, detailF, 0.47, 3, seed + 313.0);
    const float grainN = procSliceFbm(uv, max(2.0, floor(p.shapeC.x + 0.5)),
                                      0.83, 3, seed + 317.0);
    const float fiberF = max(1.0, floor(p.extraA.y + 0.5));
    const float fiberN = procTileFbm3(
        vec3(uv.x * fiberF, uv.y * 3.0, 0.61 * fiberF),
        vec3(fiberF, 3.0, fiberF), 3, 0.55, 2.0, seed + 331.0);
    const float strataN = sin((uv.y * max(1.0, floor(p.shapeD.x + 0.5)) +
                               macro * 0.35) * 6.2831853) * 0.5 + 0.5;

    // Global micro-junction network driven by pattern scale/aspect, junction
    // width/depth, bevel, edge wear and joint tint. It is deliberately subtle
    // on families with their own pattern so those controls still affect every
    // generated material without overpowering the material-specific layout.
    const float patCells = max(2.0, floor(p.shapeA.x * 0.65 + 0.5));
    const float patAspect = clamp(p.shapeA.y, 0.3, 3.0);
    float gvH = 0.5;
    ProcVoronoi gv = procTileVoronoiAniso(
        wuv, patCells, max(2.0, floor(patCells / patAspect + 0.5)),
        clamp(p.extraA.z, 0.0, 1.0), seed + 503.0, gvH);
    const float gjW = clamp(p.shapeA.z * 0.55 + p.shapeD.y * 0.06,
                            0.008, 0.35);
    const float microJoint = 1.0 -
        smoothstep(gjW, gjW + 0.06 + p.shapeD.y * 0.05, gv.edge);

    // Height: mid-surface + relief/bump scaling.
    const float scale = clamp(p.shapeD.w * p.shapeB.w, 0.0, 4.0);
    float h = 0.5 + (o.height - 0.5) * max(scale, 0.05) +
              macro * 0.02 * p.shapeB.y + detailN * 0.012 * p.shapeB.x;
    h += (strataN - 0.5) * 0.015 * p.shapeD.x * 0.3;
    h += (fiberN - 0.5) * 0.008 * p.extraA.y * 0.6;
    h -= microJoint * p.shapeA.w * 0.025;
    h += (gv.cellHash - 0.5) * 0.004 * p.extraA.z;
    // Micro surface imperfections: grain, porosity/pits, cracks and erosion.
    float micro = procSliceFbm(uv, max(2.0, floor(p.shapeC.x)), 0.71, 2,
                               seed + 409.0);
    h += micro * 0.018 * p.surfaceB.y * p.shapeD.w;
    h += grainN * 0.012 * p.shapeC.x * 0.15;
    const float poreCells = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
    const vec2 poreLocal = fract(uv * poreCells) - 0.5;
    const float poreTop = procDomeTop(poreLocal, 0.5, 1.0);
    float poreCell = 1.0 - smoothstep(0.02, 0.20, poreTop);
    h -= poreTop * p.shapeC.y * 0.03;
    float crackField = abs(procSliceFbm(
        uv, max(2.0, floor(p.shapeA.x * 1.4 + 0.5)), 0.37, 3,
        seed + 421.0));
    float globalCrack = 1.0 - smoothstep(
        0.005, 0.025 + p.shapeA.z * 0.3 + p.shapeC.z * 0.08, crackField);
    h -= globalCrack * p.shapeC.z * 0.025;
    float erN = max(procSliceFbm(uv, detailF * 2.0, 0.59, 3, seed + 431.0),
                    0.0);
    h -= erN * p.shapeB.z * 0.018;

    // wetness / glaze / metallic effects on colour, plus shared colour roles.
    vec3 c = o.albedo;
    const float macroMix = smoothstep(0.35, 0.78, 0.5 + 0.5 * macro);
    const float colorVar = clamp(p.colorA.a, 0.0, 1.0);
    const float secMix = clamp(p.colorB.a, 0.0, 1.0);
    const float lum = dot(c, vec3(0.299, 0.587, 0.114));
    const vec3 sharedPatch = p.colorB.rgb * (0.55 + 0.9 * lum);
    c = mix(c, sharedPatch, clamp(macroMix * secMix * colorVar * 0.28,
                                  0.0, 0.35));
    c = mix(c, p.colorC.rgb,
            clamp((microJoint * 0.14 + globalCrack * 0.35) *
                      p.colorC.a, 0.0, 0.45));
    const float accentField = smoothstep(
        0.35, 0.78, 0.5 + 0.5 * procTileFbm(wuv, max(1.0, macroF), 3,
                                           0.55, 2.0, seed + 521.0));
    const float accentMask = clamp(
        accentField * (0.35 + 0.65 * p.shapeC.w) * p.colorD.a, 0.0, 1.0);
    c = mix(c, p.colorD.rgb, accentMask * 0.22);
    c *= 1.0 - clamp(p.surfaceA.w, 0.0, 1.0) * 0.32;
    c = mix(c, p.colorB.rgb, clamp(p.surfaceB.w * 0.10, 0.0, 0.15));
    c *= 1.0 + p.shapeD.z * (microJoint - 0.35) * 0.18;
    c *= 0.92 + 0.16 * (0.5 + 0.5 * detailN);
    c *= 0.94 + 0.12 * (0.5 + 0.5 * grainN);
    c *= 0.95 + 0.10 * (0.5 + 0.5 * fiberN);
    c *= 0.92 + 0.16 * strataN * 0.35 + 0.08;
    c *= 1.0 + (gv.cellHash - 0.5) * p.extraA.w * 0.12;
    c *= 1.0 - poreCell * p.shapeC.y * 0.10;
    c *= 1.0 - erN * p.shapeB.z * 0.12;
    c *= 1.0 - globalCrack * p.shapeC.z * 0.16;

    float rough = o.roughness;
    rough += (macro * 0.08 + micro * 0.045 + grainN * 0.03) *
             p.surfaceB.z;
    rough += microJoint * 0.04 + poreCell * p.shapeC.y * 0.08 +
             globalCrack * p.shapeC.z * 0.06;
    rough -= p.surfaceA.y * 0.22 + p.surfaceB.w * 0.28 +
             p.surfaceA.z * 0.22;
    rough = mix(rough, min(rough, 0.25),
                clamp(p.surfaceA.w * 0.85, 0.0, 0.9));
    // AO estimate is refined by the normal stage from the stored height.
    if (p.surfaceB.x > 0.0) {
        float poreAO = 1.0 - p.surfaceB.x * 0.12 *
                                 max(0.0, 0.5 - o.height);
        c *= 0.92 + 0.08 * poreAO;
    }
    // SDF cavity AO from the family evaluator, plus shared micro-junction,
    // pore and crack occlusion. The normal stage multiplies this with the
    // height-cavity term before writing the AO array.
    float ao = o.ao;
    ao *= 1.0 - clamp(microJoint * (0.10 + p.shapeA.w * 0.25), 0.0, 0.55);
    ao *= 1.0 - clamp(poreTop * p.shapeC.y * 0.45, 0.0, 0.55);
    ao *= 1.0 - clamp(globalCrack * p.shapeC.z * 0.30, 0.0, 0.45);
    ao *= 1.0 - clamp(erN * p.shapeB.z * 0.12, 0.0, 0.25);
    o.ao = clamp(ao, 0.0, 1.0);
    o.height = clamp(h, 0.0, 1.0);
    o.albedo = clamp(c, 0.0, 1.0);
    o.roughness = clamp(rough, 0.02, 1.0);
    return o;
}

#endif // PROCEDURAL_TEXTURE_FIELDS_GLSL
