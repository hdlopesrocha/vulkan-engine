#ifndef PROC3_MATERIAL_MUD_GLSL
#define PROC3_MATERIAL_MUD_GLSL

// Material family 4: Mud (plates/stones + water-filled cracks).
// Evaluates the family-specific structural SDF and shading masks into f.
// Included inside proc3FamilyFields() branch scope; shares the decoded
// common parameters and Proc3Fields f directly (zero call overhead).

 // ── Mud (plates/stones + water-filled cracks) ─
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

#endif // PROC3_MATERIAL_MUD_GLSL
