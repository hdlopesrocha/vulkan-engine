#ifndef PROC3_RECIPE_MUD_GLSL
#define PROC3_RECIPE_MUD_GLSL
// Mud recipe builder.
// recipeA=(mode 0 smooth/1 plate, bodyAmp, detAmp, crackedFlag)
// recipeB=(crackDepth, extraAmp, extraFreq, stoneThreshold)
// recipeC=(accentBias, bumpScale, secondaryBias, jointBias)
// recipeD=(extraFreq2, extraAmp2, surfaceBias, styleContrast)
void proc3BuildMud(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                   float seed, float rows, float aspect, float jw,
                   float bevel, float erosion, float erg,
                   vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int mode = int(A.x + 0.5);
    const float cells = max(2.0, rows);
    if (mode == 0) {
        float body = proc3Wave1(wq, max(2.0, rows * 0.6), seed + 31.0);
        float det = proc3Wave1(wq, max(2.0, rows * 1.6), seed + 33.0);
        float h = -(body * A.y + det * A.z + 0.10) + f.macro * erg;
        h += B.y * proc3Wave1(wq, max(2.0, rows * B.z), seed + 39.0);
        h += D.y * proc3Wave1(wq, max(2.0, rows * D.x), seed + 41.0);
        if (A.w > 0.5) {
            Proc3Cell cc = proc3Cell(wq, vec3(max(2.0, cells * 0.8)),
                                     0, seed + 35.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = cc.hash;
#endif
            float crack = 1.0 - smoothstep(0.0, jw * 0.35 + 0.012, cc.edge);
            h += crack * (0.07 + 0.16 * clamp(p.shapeC.z, 0.0, 1.0)) * B.x;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.jointMask = clamp(crack * 0.85 * C.w, 0.0, 1.0);
            f.bump = max(0.0, det) * 0.12;
#endif
        } else {
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = clamp(0.5 + 0.5 * det, 0.0, 1.0);
            f.bump = max(0.0, body) * 0.10;
            f.jointMask = clamp(smoothstep(0.0, 0.10, abs(h)) * 0.2, 0.0, 1.0);
#endif
        }
        f.sdSolid = h;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.5 + 0.5 * proc3Wave1(
            wq, max(2.0, rows * 1.1), seed + 37.0) + C.z, 0.0, 1.0);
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
        hb = max(0.18, hb - 0.10 * (1.0 - A.y));
        float plate = procSdRoundBox(c.local, vec3(hb), br) * 2.0 +
                      body * 0.12 + f.macro * erg;
        plate += B.y * proc3Wave1(wq, max(2.0, cells * B.z), seed + 43.0);
        plate += D.y * proc3Wave1(wq, max(2.0, cells * D.x), seed + 45.0);
        if (c.hash2 > clamp(B.w, 0.0, 0.95)) {
            float r = (0.18 + 0.14 * c.hash) * B.x;
            vec3 off = vec3(0.06 * (c.hash - 0.5), 0.05,
                            0.05 * (c.hash2 - 0.5));
            float stone = procSdEllipsoid(c.local - off,
                              vec3(r, r * 0.70, r)) * 2.2;
            f.sdSolid = min(plate, stone - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(0.05, -0.03, stone);
            f.bump = max(clamp(-stone * 0.4, 0.0, 1.0) * 0.28, 0.0);
#endif
        } else {
            f.sdSolid = plate;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.35 + 0.45 * c.hash +
                                   0.15 * f.macro, 0.0, 1.0);
#endif
        }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.jointMask = clamp(smoothstep(hb * 2.0 - 0.10, hb * 2.0, c.edge) *
                            C.w, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
#endif
    }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.accentBias += C.x;
    f.bump *= C.y;
    f.secondaryMix = clamp(f.secondaryMix + C.z, 0.0, 1.0);
    f.materialStyle = vec4(D.z, C.w * 0.4, 0.0, D.w);
#endif
}
#endif
