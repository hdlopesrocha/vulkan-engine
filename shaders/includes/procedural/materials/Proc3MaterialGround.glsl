#ifndef PROC3_MATERIAL_GROUND_GLSL
#define PROC3_MATERIAL_GROUND_GLSL

// Material family 0: Ground / soil / leaf litter.
// Evaluates the family-specific structural SDF and shading masks into f.
// Included inside proc3FamilyFields() branch scope; shares the decoded
// common parameters and Proc3Fields f directly (zero call overhead).

 // ── Ground / soil / leaf litter ──────────────────────
        float cells = max(2.0, rows * 0.75);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 5.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float body = proc3Wave1(wq, max(2.0, rows * 0.7), seed + 21.0);
        float soil = -(body * 0.50 + 0.08) + f.macro * erg;
        float fissure = 1.0 - smoothstep(0.0, jw * 0.45 + 0.012, c.edge);
        if (sub != 5) {
            soil += fissure * (0.06 + 0.16 * clamp(p.shapeC.z, 0.0, 1.0)) *
                    clamp(p.shapeA.w, 0.25, 1.5);
        }
        if (sub == 5) { // snow: wind crust surface shift (no embedded solids)
            float drift = proc3Wave1(wq, max(2.0, rows * 1.4), seed + 23.0);
            f.sdSolid = -(body * 0.30 + drift * 0.14 + 0.08) + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.5 + 0.5 * drift + 0.25 * c.hash, 0.0, 1.0);
            f.bump = max(0.0, drift) * 0.15;
            f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
#endif
        } else {
            vec3 off = vec3((c.hash - 0.5) * 0.22, (c.hash2 - 0.5) * 0.18,
                            (fract(c.hash * 7.3) - 0.5) * 0.22);
            float stone = 1.0;
            if (sub == 3) { // dead leaves: flattened rotated 3D leaf cards
                float ang = c.hash * 6.2831853;
                vec2 lr = vec2(cos(ang) * c.local.x - sin(ang) * c.local.y,
                               sin(ang) * c.local.x + cos(ang) * c.local.y);
                vec3 lp = vec3(lr, c.local.z) - off * vec3(0.8, 1.0, 1.0);
                stone = procSdEllipsoid(lp,
                           vec3(0.30 + 0.10 * c.hash, 0.055 + 0.03 * c.hash2,
                                0.18 + 0.08 * c.hash)) * 2.2;
                if (c.hash2 > 0.30) {
                    f.sdSolid = min(soil, stone - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = smoothstep(0.05, -0.04, stone);
                    f.bump = max(f.bump, clamp(-stone * 0.4, 0.0, 1.0) * 0.35);
#endif
                } else {
                    f.sdSolid = soil;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = clamp(0.35 + 0.35 * f.macro, 0.0, 1.0);
#endif
                }
            } else {
                vec3 pr = vec3(0.22 + 0.20 * c.hash,
                               0.75 * (0.22 + 0.20 * c.hash),
                               0.74 + 0.20 * c.hash2);
                float trigger = (sub == 4) ? 0.64 : (sub == 1 ? 0.48 : 0.38);
                if (sub == 6) trigger = 0.46;
                if (sub == 7) trigger = 0.55;
                stone = procSdEllipsoid(c.local - off, pr) * 2.2;
                if (c.hash2 > trigger) {
                    f.sdSolid = min(soil, stone - 0.03);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = smoothstep(0.05, -0.035, stone);
                    f.bump = max(f.bump, clamp(-stone * 0.4, 0.0, 1.0) * 0.30);
#endif
                } else {
                    f.sdSolid = soil;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = clamp(0.30 + 0.42 * c.hash +
                                           0.18 * f.macro, 0.0, 1.0);
#endif
                }
            }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
            f.jointMask = clamp(max(fissure * 0.75,
                                    smoothstep(-0.02, 0.05, f.sdSolid) * 0.5),
                                0.0, 1.0);
#endif
            if (sub == 3) f.accentBias = 0.10;
            if (sub == 4) f.accentBias = 0.08;
        }

#endif // PROC3_MATERIAL_GROUND_GLSL
