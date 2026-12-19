#ifndef PROC3_MATERIAL_METAL_GLSL
#define PROC3_MATERIAL_METAL_GLSL

// Material family 10: Metal / tech.
// Evaluates the family-specific structural SDF and shading masks into f.
// Included inside proc3FamilyFields() branch scope; shares the decoded
// common parameters and Proc3Fields f directly (zero call overhead).

 // ── Metal / tech ──────────────────────────────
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

#endif // PROC3_MATERIAL_METAL_GLSL
