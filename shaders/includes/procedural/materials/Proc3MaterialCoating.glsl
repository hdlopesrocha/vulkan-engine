#ifndef PROC3_MATERIAL_COATING_GLSL
#define PROC3_MATERIAL_COATING_GLSL

// Material family 11: Coating / plaster / floor.
// Evaluates the family-specific structural SDF and shading masks into f.
// Included inside proc3FamilyFields() branch scope; shares the decoded
// common parameters and Proc3Fields f directly (zero call overhead).

 // ── Coating / plaster / floor ──────────────────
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

#endif // PROC3_MATERIAL_COATING_GLSL
