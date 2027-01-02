#ifndef PROC3_RECIPE_COATING_GLSL
#define PROC3_RECIPE_COATING_GLSL
// Coating / floor / plaster / concrete recipe builder.
// recipeA=(mode 0 plaster,1 linoleum,2 asphalt,3 pavement,4 terrazzo,5 concrete/mortar,6 cracked/mixed; bodyAmp, detAmp, crackedFlag)
// recipeB=(poresFlag, peelFlag, peelScale, aggAmp)
// recipeC=(accentBias, bumpScale, secondaryBias, jointBias)
// recipeD=(extraAmp, extraFreq, surfaceBias, styleContrast)
void proc3BuildCoating(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                       float seed, float rows, float aspect, float jw,
                       float bevel, float erosion, float erg,
                       vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int mode = int(A.x + 0.5);
    const float cells = max(1.0, rows);
    if (mode == 1) { // linoleum checker
        float cc = max(2.0, floor(rows + 0.5));
        if (mod(cc, 2.0) > 0.5) cc += 1.0;
        float body = proc3Wave1(wq, max(2.0, cc * 0.5), seed + 43.0);
        f.sdSolid = -(body * A.y * 0.25 + 0.06) + f.macro * erg * 0.35 +
                    D.x * proc3Wave1(wq, max(2.0, cc * D.y), seed + 45.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 41.0);
        f.cellHash = c.hash;
        float parity = mod(c.cell.x + c.cell.z, 2.0);
        f.motif = clamp(parity, 0.0, 1.0);
        f.secondaryMix = clamp(parity + C.z, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(0.01, 0.045, c.edge), 0.0, 1.0);
        f.bump = max(0.0, body) * 0.08;
#endif
    } else if (mode == 2) { // asphalt aggregate
        float plate = -(0.18 + f.macro * 0.07);
        float ac = max(2.0, floor(p.shapeC.x * 0.7 + 0.5));
        Proc3Cell c = proc3Cell(wq, vec3(ac), 0, seed + 35.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float r = (0.22 + 0.12 * c.hash) * B.z;
        float stone = procSdEllipsoid(c.local - vec3(0.05 * (c.hash - 0.5),
                                      0.04, 0.05 * (c.hash2 - 0.5)),
                                      vec3(r, r * 0.65, r * 0.85)) * 2.0;
        f.sdSolid = min(plate, stone - 0.04) +
                    D.x * proc3Wave1(wq, max(2.0, cells * D.y), seed + 37.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(smoothstep(0.05, -0.03, stone - plate) + C.z,
                               0.0, 1.0);
        f.jointMask = clamp(smoothstep(0.02, -0.04, stone - plate) * 0.35 *
                            C.w, 0.0, 1.0);
        f.bump = clamp(-stone * 0.35, 0.0, 1.0) * 0.25;
#endif
    } else if (mode == 3) { // pavement stone
        float cellY = max(2.0, rows);
        if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
        float cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellY), 1, seed + 39.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float br = clamp(bevel + 0.02, 0.01, 0.12);
        float slab = procSdRoundBox(c.local, vec3(0.5 - jw * 0.65 - br), br) *
                     2.0 + f.macro * erg;
        slab += D.x * proc3Wave1(wq, max(2.0, cells * D.y), seed + 41.0);
        f.sdSolid = slab;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.25 + 0.55 * c.hash + 0.12 * f.macro + C.z,
                               0.0, 1.0);
        f.jointMask = clamp((1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                              c.edge)) * C.w, 0.0, 1.0);
#endif
    } else if (mode == 4) { // terrazzo chips
        float plate = -0.18 + f.macro * 0.04;
        float ac = max(2.0, cells * 1.5);
        Proc3Cell c = proc3Cell(wq, vec3(ac), 0, seed + 37.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float r = (0.16 + 0.12 * c.hash2) * B.z;
        float chip = procSdEllipsoid(c.local - vec3(0.07 * (c.hash - 0.5),
                                      0.04, 0.07 * (c.hash2 - 0.5)),
                                     vec3(r, r * 0.65, r)) * 2.2;
        f.sdSolid = min(plate, chip - 0.01) +
                    D.x * proc3Wave1(wq, max(2.0, cells * D.y), seed + 43.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(smoothstep(0.04, -0.03, chip - plate) + C.z,
                               0.0, 1.0);
        f.motif = smoothstep(0.04, -0.03, chip - plate) * step(0.68, c.hash);
        f.jointMask = clamp(smoothstep(0.01, -0.03, chip - plate) * 0.2 *
                            C.w, 0.0, 1.0);
#endif
    } else if (mode == 8) {
        // Architectural paint / render / painted plaster: fine roller stipple
        // and float marks, very low height contrast, no cracks or peeling.
        float nFine = proc3Wave(q, vec3(48.0, 44.0, 50.0), seed + 41.0);
        float nMed = proc3Wave(wq, vec3(17.0, 15.0, 19.0), seed + 43.0);
        float nLow = proc3Wave1(wq, max(2.0, cells * max(D.y, 0.25)), seed + 45.0);
        float roller = sin((q.x * 7.0 + q.y * 3.0 + 0.25 * nMed) * 6.2831853);
        float h = -(nFine * A.y * 0.35 + nMed * A.z * 0.35 +
                    nLow * D.x * 0.60 + roller * A.y * 0.08 + 0.03);
        f.sdSolid = h + f.macro * erg * 0.30;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = clamp(0.5 + 0.5 * nMed, 0.0, 1.0);
        f.secondaryMix = clamp(0.30 + 0.25 * nMed + 0.12 * f.macro + C.z,
                               0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * nLow, 0.0, 1.0);
        f.jointMask = 0.0;
        f.bump = max(0.0, nFine) * 0.04;
#endif
    } else if (mode == 9) {
        // Woven upholstery: crossed warp/weft threads, muted yarn slub.
        float fx = max(8.0, floor(p.shapeC.x * 0.64 + 0.5));
        float fy = max(8.0, floor(p.shapeC.x * 0.70 + 0.5));
        float warp = proc3Wave(q, vec3(fx, 7.0, 9.0), seed + 41.0);
        float weft = proc3Wave(q, vec3(7.0, fy, 9.0), seed + 43.0);
        float slub = proc3Wave1(wq, max(2.0, cells * max(D.y, 0.25)), seed + 45.0);
        float weave = warp * weft;
        float h = -(warp * 0.18 + weft * 0.16 + weave * 0.10 + slub * 0.25 +
                    0.06) * A.y * 2.0;
        f.sdSolid = h + f.macro * erg * 0.20;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = clamp(0.5 + 0.5 * weave, 0.0, 1.0);
        f.secondaryMix = clamp(0.35 + 0.30 * weave + 0.18 * slub + C.z,
                               0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * warp, 0.0, 1.0);
        f.jointMask = clamp(smoothstep(0.10, 0.02, abs(weave)) * 0.35 * C.w,
                            0.0, 1.0);
        f.bump = max(0.0, weave) * 0.10;
#endif
    } else if (mode == 10) {
        // Large-format terrazzo / linoleum floor: thin grout joints and fine
        // mineral chips, without checker parity or lozenge motifs.
        float cc = max(1.0, floor(rows + 0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 41.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float br = clamp(bevel + 0.01, 0.01, 0.08);
        float tile = procSdRoundBox(c.local, vec3(0.5 - jw * 0.55 - br), br) * 2.0;
        float chipF = max(16.0, floor(p.shapeC.x * 0.85 + 0.5));
        float chip = proc3Wave(q, vec3(chipF, chipF * 0.9, chipF * 0.95), seed + 47.0);
        float macroN = proc3Wave1(wq, max(2.0, cells * max(D.y, 0.25)), seed + 45.0);
        f.sdSolid = tile + chip * C.y * 0.015 + macroN * D.x + f.macro * erg * 0.28;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.28 + 0.45 * c.hash + 0.20 * chip + C.z,
                               0.0, 1.0);
        f.motif = clamp(smoothstep(0.35, 0.75, chip) * 0.35, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95, c.edge),
                            0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * chip, 0.0, 1.0);
        f.bump = max(0.0, 0.5 - c.edge) * 0.06;
#endif
    } else if (mode == 11) {
        // Acoustic ceiling panels: square modular grid with fine perforation.
        float cc = max(1.0, floor(rows + 0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cc), 1, seed + 41.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float br = clamp(bevel + 0.012, 0.01, 0.09);
        float panel = procSdRoundBox(c.local, vec3(0.5 - jw * 0.55 - br), br) * 2.0;
        float perf = proc3Wave(q, vec3(64.0, 64.0, 60.0), seed + 47.0);
        float perf2 = proc3Wave(q, vec3(96.0, 92.0, 88.0), seed + 49.0);
        f.sdSolid = panel - max(perf, 0.0) * 0.008 * C.y + f.macro * erg * 0.20;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.26 + 0.30 * c.hash + 0.18 * perf + C.z,
                               0.0, 1.0);
        f.motif = clamp((0.5 - c.edge) * 1.5, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.30, jw * 0.95, c.edge),
                            0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * perf2, 0.0, 1.0);
        f.bump = max(0.0, perf) * 0.05;
#endif
    } else if (mode == 12) {
        // Woven cord / net fibre: fine crossing braid with subdued sheen.
        float cord = proc3Wave(q, vec3(96.0, 8.0, 8.0), seed + 41.0);
        float braid = proc3Wave(q, vec3(8.0, 96.0, 12.0), seed + 43.0);
        float fib = proc3Wave1(wq, max(2.0, cells * max(D.y, 0.25)), seed + 45.0);
        f.sdSolid = -(cord * 0.10 + braid * 0.10 + fib * 0.15 + 0.05);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = clamp(0.5 + 0.5 * cord * braid, 0.0, 1.0);
        f.secondaryMix = clamp(0.40 + 0.30 * cord + 0.20 * braid, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * cord, 0.0, 1.0);
        f.jointMask = 0.0;
        f.bump = max(0.0, cord) * 0.08;
#endif
    } else { // plaster / concrete / cracked / worn paint
        float body = proc3Wave1(wq, max(2.0, cells * 0.7), seed + 41.0);
        float det = proc3Wave1(wq, max(2.0, cells * 1.7), seed + 43.0);
        float h = -(body * A.y + det * A.z + 0.10);
        h += B.w * proc3Wave(wq,
            vec3(max(2.0, cells * 1.8), max(2.0, cells * 1.3),
                 max(2.0, cells * 1.6)), seed + 51.0);
        h += D.x * proc3Wave1(wq, max(2.0, cells * D.y), seed + 53.0);
        float joints = 0.0;
        if (A.w > 0.5) {
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 45.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
#endif
            float crack = 1.0 - smoothstep(0.0, jw * 0.9 + 0.025, c.edge);
            float crackScale = max(clamp(p.shapeC.z * 2.0, 0.0, 1.5),
                                   A.w > 1.5 ? 0.65 : 0.0);
            h += crack * (0.16 + 0.22 * clamp(p.shapeA.w, 0.0, 1.5)) *
                 crackScale;
            joints = crack * 0.85 * clamp(crackScale, 0.0, 1.0);
            if (B.y > 0.5) {
                float peel = smoothstep(0.15, 0.42, f.macro + 0.35 * det);
                h -= peel * 0.035;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.motif = clamp(peel, 0.0, 1.0);
                f.secondaryMix = clamp(peel, 0.0, 1.0);
#endif
            }
        } else {
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = clamp(0.5 + 0.5 * det, 0.0, 1.0);
            if (B.y > 0.5) {
                float peel = smoothstep(0.15, 0.42, f.macro + 0.35 * det);
                f.secondaryMix = clamp(peel, 0.0, 1.0);
                f.motif = clamp(peel, 0.0, 1.0);
            }
#endif
        }
        if (B.x > 0.5) { // concrete/mortar pores
            float pc = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
            Proc3Cell c = proc3Cell(q, vec3(pc), 0, seed + 47.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
#endif
            float pore = procSdSphere(c.local, 0.16 + 0.10 * c.hash) * 2.4;
            h = max(h, -pore);
            joints = max(joints, smoothstep(0.02, -0.04, pore) * 0.5);
        }
        f.sdSolid = h + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        if (B.y < 0.5)
            f.secondaryMix = clamp(0.35 + 0.40 * det + 0.20 * f.macro,
                                   0.0, 1.0);
        f.jointMask = clamp(joints, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * det, 0.0, 1.0);
        f.bump = max(0.0, det) * 0.12;
#endif
    }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.accentBias += C.x;
    f.bump *= C.y;
    if (f.secondaryMix < 0.0) f.secondaryMix = 0.0;
    f.secondaryMix = clamp(f.secondaryMix + C.z, 0.0, 1.0);
    if (f.jointMask < 0.0) f.jointMask = clamp(smoothstep(-0.02, 0.06, f.sdSolid), 0.0, 1.0);
    f.jointMask = clamp(f.jointMask * C.w, 0.0, 1.0);
    f.materialStyle = vec4(D.z, C.w * 0.4, 0.0, D.w);
#endif
}
#endif
