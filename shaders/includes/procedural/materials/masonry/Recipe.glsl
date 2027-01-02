#ifndef PROC3_RECIPE_MASONRY_GLSL
#define PROC3_RECIPE_MASONRY_GLSL
// Masonry / concrete / mortar recipe builder.
// recipeA=(mode 0 block/1 continuous, blockKind, bevelScale, erosionScale)
// recipeB=(bodyAmp, detAmp, aggregateAmp, extraAmp)
// recipeC=(crackFlag, jointFlag, accentBias, bumpScale)
// recipeD=(secondaryBias, extraFreq, surfaceBias, styleContrast)
void proc3BuildMasonry(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                       float seed, float rows, float aspect, float jw,
                       float bevel, float erosion, float erg,
                       vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int mode = int(A.x + 0.5);
    const int kind = int(A.y + 0.5);
    if (mode == 1) {
        // Architectural cast/precast concrete (stadium profiles): restrained
        // fine aggregate, sparse pores, formwork panel joints, board marks and
        // tie holes instead of continuous periodic chevron/lozenge waves.
        float panels = max(1.0, floor(rows + 0.5));
        Proc3Cell pc = proc3Cell(wq, vec3(panels), 0, seed + 17.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = pc.hash;
#endif
        float seam = 1.0 - smoothstep(jw * 0.35, jw * 0.95, pc.edge);
        float aggF = max(8.0, p.shapeC.x * 0.7);
        float agg = proc3Wave(q, vec3(aggF, aggF * 0.86, aggF * 0.93), seed + 47.0);
        float body = proc3Wave1(wq, max(2.0, panels * 2.0), seed + 41.0);
        float det = proc3Wave1(wq, max(2.0, floor(p.shapeB.x + 0.5)), seed + 43.0);
        float board = sin((q.y * max(6.0, floor(p.shapeC.x * 0.30 + 0.5)) +
                           0.10 * agg) * 6.2831853);
        Proc3Cell tc = proc3Cell(wq, vec3(panels * 2.0), 0, seed + 53.0);
        float tie = (tc.hash > 0.76) ?
            smoothstep(0.10, 0.035, length(tc.local.xz)) : 0.0;
        float h = -(body * B.x * 0.35 + det * B.y * 0.35 +
                    agg * B.z * 0.40 + board * B.x * 0.12) + f.macro * erg * 0.35;
        h -= tie * B.x * 0.30 + seam * clamp(p.shapeA.w, 0.0, 1.5) * 0.035;
        float pores = 0.0;
        if (p.shapeC.z > 0.025) {
            float cf = proc3Wave(wq, vec3(max(3.0, panels * 2.1),
                                           max(2.0, panels * 0.9),
                                           max(3.0, panels * 1.7)), seed + 45.0);
            float crack = smoothstep(0.022, 0.0, abs(cf)) *
                          clamp(p.shapeC.z * 4.0, 0.0, 1.0);
            h -= crack * B.x * 0.35;
            pores = max(pores, crack * 0.4);
        }
        Proc3Cell gc = proc3Cell(wq, vec3(max(8.0, floor(aggF * 0.7 + 0.5))),
                                 0, seed + 49.0);
        float poreMask = smoothstep(0.80, 0.96, gc.hash);
        float pore = procSdSphere(gc.local, 0.16 + 0.10 * gc.hash) * 2.4;
        h = max(h, -pore * poreMask * 0.10);
        pores = max(pores, poreMask * smoothstep(0.02, -0.04, pore) * 0.5);
        f.sdSolid = h;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.24 + 0.20 * det + 0.12 * f.macro + D.x, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.35 * det, 0.0, 1.0);
        f.jointMask = clamp((seam * C.y + pores * 0.65 + tie * 0.8) * C.y,
                            0.0, 1.0);
        f.bump = max(0.0, det) * 0.05;
#endif
    } else if (kind == 5) { // Portuguese wave paving
        float cc = max(4.0, floor(rows + 0.5));
        if (mod(cc, 2.0) > 0.5) cc += 1.0;
        Proc3Cell m = proc3Cell(wq, vec3(cc), 0, seed + 17.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = m.hash;
#endif
        float br = clamp(bevel * A.z * 0.5, 0.01, 0.06);
        f.sdSolid = procSdRoundBox(m.local, vec3(0.5 - jw * 0.5 - br), br) *
                        2.0 + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        float wave = sin((q.x * 1.5 + q.z * 0.5 + 0.25) * 6.2831853);
        float band = smoothstep(-0.18, 0.18, wave);
        float parity = mod(m.cell.x + m.cell.z, 2.0);
        f.motif = clamp(band * 0.62 + parity * 0.38, 0.0, 1.0);
        f.secondaryMix = clamp(0.25 + 0.55 * f.motif + D.x, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.9, m.edge),
                            0.0, 1.0);
        f.strata = band;
#endif
    } else {
        float cellY = max(2.0, rows);
        float cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
        float cellZ = cellX;
        int bond = 1;
        if (kind == 4) {
            cellX = max(2.0, rows); cellY = max(2.0, rows);
            cellZ = max(2.0, rows); bond = 0;
        } else if (kind == 1 || kind == 2) {
            cellX = max(2.0, rows); cellY = max(2.0, rows);
            cellZ = max(2.0, rows); bond = 0;
            if (mod(cellX, 2.0) > 0.5) cellX += 1.0;
            if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
            if (mod(cellZ, 2.0) > 0.5) cellZ += 1.0;
        } else if (kind == 3) {
            bond = 0;
        }
        if (bond == 1 && mod(cellY, 2.0) > 0.5) cellY += 1.0;
        Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), bond,
                                seed + 17.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        vec3 local = c.local;
        if (kind == 4) {
            float rr = 0.5 - jw * 0.55;
            float gap = 1.0 - smoothstep(jw * 0.5, jw * 0.5 + 0.08, c.edge);
            float stone = (C.x > 0.5)
                ? procSdEllipsoid(local, vec3(rr * 1.05, rr * 0.85, rr * 1.05))
                : length(local * vec3(1.0, 1.15, 1.0)) - rr;
            f.sdSolid = stone * 2.2 + gap * 0.22 + f.macro * erg;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.30 + 0.50 * c.hash +
                                   0.15 * f.macro + D.x, 0.0, 1.0);
            f.jointMask = clamp(gap * 0.9 * C.y, 0.0, 1.0);
            f.bump = max(clamp(-stone * 0.35, 0.0, 1.0) * 0.22, 0.0);
#endif
        } else if (kind == 6) { // hex concrete pavers
            float rr = 0.46 - jw * 0.5;
            float hex = procSdHexPrism(vec3(local.x, local.z, local.y),
                                       vec2(rr, 0.5 - jw * 0.55)) * 2.0;
            f.sdSolid = hex + f.macro * erg;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.25 + 0.55 * c.hash + D.x, 0.0, 1.0);
            f.jointMask = clamp(1.0 - smoothstep(rr - 0.08, rr, c.edge), 0.0, 1.0);
#endif
        } else {
            bool herringbone = (kind == 1 || kind == 2);
            float br = clamp(bevel * A.z * (0.78 + 0.34 * c.hash),
                             0.008, 0.11);
            vec3 hb = vec3(0.5 - jw * 0.55 - br,
                           0.5 - jw * 0.55 - br,
                           0.5 - jw * 0.55 - br);
            vec3 l = local;
            if (herringbone) {
                float block = mod(floor(c.cell.x * 0.5) +
                                  floor(c.cell.z * 0.5), 2.0);
                if (block > 0.5) l.xz = l.zx;
                hb = vec3(0.47 - jw * 0.55 - br,
                          0.5 - jw * 0.55 - br,
                          0.47 - jw * 0.55 - br);
            }
            vec3 shifted;
            float brick = proc3ImperfectBlock(l, hb, br, c.hash, c.hash2,
                                              jw, erosion * A.w, shifted);
            brick += max(proc3Wave1(q, max(2.0, rows * 0.6), seed + 37.0),
                         0.0) * erosion * A.w * 0.10;
            brick += B.w * proc3Wave1(wq, max(2.0, rows * D.y),
                                      seed + 41.0);
            f.sdSolid = brick;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.30 + 0.55 * c.hash +
                                   0.12 * f.macro + D.x, 0.0, 1.0);
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                 c.edge), 0.0, 1.0);
            f.bump = max(0.0, c.hash2 - 0.72) * 0.8 * C.w;
#endif
        }
    }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    if (f.jointMask < 0.0)
        f.jointMask = clamp(smoothstep(-0.02, 0.06, f.sdSolid), 0.0, 1.0);
    f.accentBias += C.z;
    f.bump *= C.w;
    f.materialStyle = vec4(D.z, C.y * 0.4, 0.0, D.w);
#endif
}
#endif
