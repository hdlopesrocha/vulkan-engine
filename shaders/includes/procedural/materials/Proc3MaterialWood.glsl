#ifndef PROC3_MATERIAL_WOOD_GLSL
#define PROC3_MATERIAL_WOOD_GLSL

// Material family 8: Wood (planks, grain, knots).
// Evaluates the family-specific structural SDF and shading masks into f.
// Included inside proc3FamilyFields() branch scope; shares the decoded
// common parameters and Proc3Fields f directly (zero call overhead).

 // ── Wood (planks, grain, knots) ────────────────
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

#endif // PROC3_MATERIAL_WOOD_GLSL
