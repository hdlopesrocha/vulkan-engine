#ifndef PROC3_RECIPE_METAL_GLSL
#define PROC3_RECIPE_METAL_GLSL
// Metal / tech recipe builder.
// recipeA=(mode 1 brushed,2 patterned,3 rivets,4 panels,5 greeble,6 diamond,7 rusted,8 mesh,9 painted,10 corroded,11 worn; plateSize, plateWidth, jointDepth)
// recipeB=(waveAmp, streakAmp, plateHalf, bevelBias)
// recipeC=(accentBias, bumpScale, secondaryBias, jointBias)
// recipeD=(extraFreq, extraAmp, surfaceBias, styleContrast)
void proc3BuildMetal(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                     float seed, float rows, float aspect, float jw,
                     float bevel, float erosion, float erg,
                     vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int mode = int(A.x + 0.5);
    const float cells = max(1.0, rows);
    if (mode == 1) { // brushed
        float fz = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
        float streak = proc3Wave(q, vec3(3.0, 2.0, fz), seed + 11.0);
        f.sdSolid = -(streak * B.y + 0.10) + f.macro * erg * 0.4 +
                    D.y * proc3Wave1(wq, max(2.0, cells * D.x), seed + 13.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.45 + 0.45 * streak + C.z, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * streak, 0.0, 1.0);
        f.bump = max(streak, 0.0) * 0.12;
#endif
    } else if (mode == 2) { // patterned hex bosses
        float cn = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cn), 0, seed + 37.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float br = clamp(bevel, 0.01, 0.10);
        float plate = procSdRoundBox(c.local, vec3(0.5 - jw * 0.6 - br), br) * 2.0;
        float hex = procSdHexPrism(vec3(c.local.x, c.local.z, c.local.y),
                                   vec2(0.30, 0.6)) * 2.0;
        f.sdSolid = min(plate, hex - 0.02) + f.macro * erg * 0.3 +
                    D.y * proc3Wave1(wq, max(2.0, cells * D.x), seed + 39.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(smoothstep(0.04, -0.03, hex) + C.z, 0.0, 1.0);
        f.motif = f.secondaryMix;
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95, c.edge), 0.0, 1.0);
#endif
    } else if (mode == 7) { // rusted
        float plate = -0.30 + f.macro * 0.04 +
                      proc3Wave1(wq, max(2.0, cells), seed + 27.0) * B.x;
        float rc = max(2.0, cells * 1.5);
        Proc3Cell c = proc3Cell(wq, vec3(rc), 0, seed + 29.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float r = (0.20 + 0.12 * c.hash2) * B.z;
        float pit = procSdSphere(c.local, r) * 2.4;
        f.sdSolid = max(plate, -pit) + D.y * proc3Wave1(
            wq, max(2.0, cells * D.x), seed + 31.0);
        if (c.hash > 0.45)
            f.sdSolid = max(f.sdSolid,
                -procSdEllipsoid(c.local, vec3(r, r * 0.7, r)) * 2.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.35 + 0.45 * c.hash + C.z, 0.0, 1.0);
        f.jointMask = clamp(smoothstep(0.02, -0.06, pit) * C.w, 0.0, 1.0);
        f.bump = clamp(-plate * 0.3, 0.0, 1.0) * 0.20;
#endif
    } else if (mode == 6) { // diamond plate
        float cn = max(2.0, cells * 1.5);
        Proc3Cell c = proc3Cell(wq, vec3(cn), 0, seed + 25.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        vec2 r = vec2(c.local.x * 0.65 + c.local.z * 0.75,
                      -c.local.x * 0.75 + c.local.z * 0.65);
        float br = clamp(bevel * 0.8, 0.01, 0.08);
        float loz = procSdRoundBox(vec3(r.x, r.y, c.local.y),
                                   vec3(0.20 - br, 0.085 - br, 0.38),
                                   br) * 2.0;
        f.sdSolid = min(-0.32, loz) +
                    D.y * proc3Wave1(wq, max(2.0, cells * D.x), seed + 37.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(smoothstep(0.05, -0.04, loz) + C.z, 0.0, 1.0);
        f.jointMask = clamp(smoothstep(0.02, -0.05, loz) * 0.35 * C.w, 0.0, 1.0);
        f.bump = clamp(-loz, 0.0, 1.0) * 0.45;
#endif
    } else if (mode == 8) { // plastic mesh through-holes
        float cn = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cn), 0, seed + 31.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        vec2 l2 = c.local.xz;
        const float a120 = 2.0943951;
        vec2 r1 = l2;
        vec2 r2 = vec2(l2.x * cos(a120) - l2.y * sin(a120),
                       l2.x * sin(a120) + l2.y * cos(a120));
        vec2 r3 = vec2(l2.x * cos(2.0 * a120) - l2.y * sin(2.0 * a120),
                       l2.x * sin(2.0 * a120) + l2.y * cos(2.0 * a120));
        float hole = min(
            procSdRoundBox(vec3(r1.x, c.local.y, r1.y),
                           vec3(0.085, 0.5, 0.26), 0.05),
            min(procSdRoundBox(vec3(r2.x, c.local.y, r2.y),
                               vec3(0.085, 0.5, 0.26), 0.05),
                procSdRoundBox(vec3(r3.x, c.local.y, r3.y),
                               vec3(0.085, 0.5, 0.26), 0.05))) * 2.0;
        f.sdSolid = max(-0.26, -hole) +
                    D.y * proc3Wave1(wq, max(2.0, cells * D.x), seed + 33.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(1.0 - smoothstep(0.02, 0.10, -hole) +
                               0.15 * c.hash + C.z, 0.0, 1.0);
        f.jointMask = clamp(smoothstep(0.0, 0.10, -hole) * C.w, 0.0, 1.0);
#endif
    } else if (mode == 9) { // painted metal: plate + peel patches
        float pcells = max(1.0, cells);
        Proc3Cell pc = proc3Cell(wq, vec3(pcells), 0, seed + 33.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = pc.hash;
#endif
        float pbr = clamp(bevel, 0.01, 0.10);
        float pplate = procSdRoundBox(pc.local,
                          vec3(0.5 - jw * 0.7 - pbr), pbr) * 2.0;
        float peel = smoothstep(0.18, 0.46, f.macro + 0.32 * pc.hash2);
        pplate -= peel * 0.035 + D.y * proc3Wave1(
            wq, max(2.0, cells * D.x), seed + 35.0);
        f.sdSolid = pplate + f.macro * erg * 0.3;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.25 + 0.45 * pc.hash + 0.20 * peel + C.z,
                               0.0, 1.0);
        f.motif = peel;
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95, pc.edge),
                            0.0, 1.0);
        f.bump = max(0.0, peel - 0.5) * 0.25;
#endif
    } else if (mode == 10) { // corroded
        float plate = -0.28 + f.macro * 0.05 +
                      proc3Wave1(wq, max(2.0, cells), seed + 27.0) * B.x;
        float rc = max(2.0, cells * 1.6);
        Proc3Cell cc = proc3Cell(wq, vec3(rc), 0, seed + 29.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = cc.hash;
#endif
        float r = (0.18 + 0.14 * cc.hash2) * B.z;
        float pit = procSdSphere(cc.local, r) * 2.4;
        float ell = procSdEllipsoid(cc.local, vec3(r * 1.2, r * 0.7, r)) * 2.4;
        f.sdSolid = max(plate, -pit) +
                    D.y * proc3Wave1(wq, max(2.0, cells * D.x), seed + 31.0);
        if (cc.hash > 0.35) f.sdSolid = max(f.sdSolid, -ell);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.35 + 0.45 * cc.hash + C.z, 0.0, 1.0);
        f.jointMask = clamp(smoothstep(0.02, -0.06, pit) * C.w, 0.0, 1.0);
        f.bump = clamp(-plate * 0.3, 0.0, 1.0) * 0.20;
#endif
    } else if (mode == 12) {
        // LED display module grid: dark matte housing modules with thin
        // seams; live pixel emission is added by the shading overlay.
        float cc = max(2.0, floor(cells + 0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cc), 1, seed + 33.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float br = clamp(bevel * 0.4, 0.005, 0.04);
        float plate = procSdRoundBox(c.local, vec3(0.5 - jw * 0.5 - br), br) * 2.0;
        float micro = proc3Wave(q, vec3(48.0, 48.0, 44.0), seed + 35.0);
        f.sdSolid = plate + micro * 0.008 + f.macro * erg * 0.2;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.30 + 0.35 * c.hash + 0.15 * micro + C.z,
                               0.0, 1.0);
        f.jointMask = clamp((1.0 - smoothstep(jw * 0.25, jw * 0.85, c.edge)) *
                            0.55 * C.w, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * micro, 0.0, 1.0);
        f.bump = max(0.0, 0.5 - c.edge) * 0.05;
#endif
    } else if (mode == 13) {
        // Polycarbonate / acrylic roof panels: large-format sheets with
        // restrained micro-ribs and thin seams (no oval/rivet motif).
        float cc = max(1.0, floor(cells + 0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 37.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float br = clamp(bevel * 0.35, 0.004, 0.03);
        float panel = procSdRoundBox(c.local,
                          vec3(0.5 - jw * 0.45 - br), br) * 2.0;
        float rib = proc3Wave(q, vec3(4.0, 5.0, 3.0), seed + 39.0);
        float fine = proc3Wave(q, vec3(28.0, 6.0, 24.0), seed + 41.0);
        f.sdSolid = panel + (rib * 0.10 + fine * 0.02) * B.x + f.macro * erg * 0.2;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.34 + 0.32 * c.hash + 0.16 * rib + C.z,
                               0.0, 1.0);
        f.jointMask = clamp((1.0 - smoothstep(jw * 0.25, jw * 0.85, c.edge)) *
                            0.45 * C.w, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * rib, 0.0, 1.0);
        f.bump = max(0.0, rib) * 0.06;
#endif
    } else if (mode == 4 || mode == 5 || mode == 11) { // panels/greeble/worn
        float cellY = max(1.0, cells);
        float cellX = max(1.0, floor(cellY * max(aspect, 0.5) + 0.5));
        float cellZ = max(1.0, floor(cellY * 0.7 + 0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), 1, seed + 33.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float br = clamp(bevel, 0.01, 0.10);
        vec3 hb = vec3(0.5 - jw * 0.7 - br, 0.5 - jw * 0.7 - br,
                       0.5 - jw * 0.7 - br);
        float plate = procSdRoundBox(c.local, hb, br) * 2.0 +
                      f.macro * erg * 0.4;
        if (mode == 11) {
            plate += proc3Wave1(wq, max(2.0, cells * 1.4), seed + 39.0) *
                     0.03 - max(0.0, 0.5 - c.edge) * 0.05;
        }
        plate += D.y * proc3Wave1(wq, max(2.0, cells * D.x), seed + 35.0);
        if (mode == 4) { // greeble bar
            float bar = procSdRoundBox(c.local - vec3(0.0, 0.05, 0.0),
                                       vec3(0.28, 0.08, 0.34), 0.04) * 2.2;
            f.sdSolid = min(plate, bar - 0.03);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(smoothstep(0.05, -0.03, bar) + C.z,
                                   0.0, 1.0);
            f.bump = clamp(-bar, 0.0, 1.0) * 0.28;
#endif
        } else {
            f.sdSolid = plate;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.24 + 0.52 * c.hash +
                                   0.14 * f.macro + C.z, 0.0, 1.0);
            f.bump = max(0.0, c.hash2 - 0.82) * 0.4;
#endif
        }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.jointMask = clamp((1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                             c.edge)) * C.w, 0.0, 1.0);
        float panelRect = smoothstep(0.42, 0.36,
            max(abs(c.local.x), abs(c.local.y)));
        f.motif = clamp(panelRect * 0.35, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
#endif
    } else { // 3 riveted plates
        float cellY = max(1.0, cells);
        float cellX = max(1.0, floor(cellY * max(aspect, 0.5) + 0.5));
        float cellZ = max(1.0, floor(cellY * 0.7 + 0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), 1, seed + 33.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float br = clamp(bevel, 0.01, 0.10);
        vec3 hb = vec3(0.5 - jw * 0.7 - br, 0.5 - jw * 0.7 - br,
                       0.5 - jw * 0.7 - br);
        float plate = procSdRoundBox(c.local, hb, br) * 2.0 +
                      f.macro * erg * 0.4 +
                      D.y * proc3Wave1(wq, max(2.0, cells * D.x), seed + 35.0);
        vec3 rp = vec3(abs(c.local.x) - 0.30, abs(c.local.y) - 0.30,
                       abs(c.local.z) - 0.30);
        float rivet = procSdSphere(rp, 0.075 * B.z) * 2.2;
        f.sdSolid = min(plate, rivet - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(smoothstep(0.04, -0.03, rivet) + C.z, 0.0, 1.0);
        f.bump = clamp(-rivet, 0.0, 1.0) * 0.35;
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                             c.edge), 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
#endif
    }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.accentBias += C.x;
    f.bump *= C.y;
    f.secondaryMix = clamp(f.secondaryMix + C.z, 0.0, 1.0);
    if (f.jointMask < 0.0) f.jointMask = 0.0;
    f.jointMask = clamp(f.jointMask * C.w, 0.0, 1.0);
    f.materialStyle = vec4(D.z, C.w * 0.4, 0.0, D.w);
#endif
}
#endif
