#ifndef PROC3_MATERIAL_BARK_GLSL
#define PROC3_MATERIAL_BARK_GLSL

// Material family 9: Bark (ridges, plates, furrows).
// Evaluates the family-specific structural SDF and shading masks into f.
// Included inside proc3FamilyFields() branch scope; shares the decoded
// common parameters and Proc3Fields f directly (zero call overhead).

 // ── Bark (ridges, plates, furrows) ─────────────
        float cols = max(2.0, rows);
        float rowsY = max(1.0, floor((sub == 4 ? rows * 0.5 : rows * 0.35) +
                                     0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cols, rowsY, cols), 0, seed + 23.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        if (sub == 2) { // smooth bark: shallow surface-shift ridges
            float ridge = proc3Wave(wq, vec3(cols, 2.0, cols), seed + 25.0);
            f.sdSolid = -(ridge * 0.20 + 0.14) + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.5 + 0.35 * ridge + 0.2 * c.hash, 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * sin(wq.x * 6.2831853 * cols * 2.0),
                             0.0, 1.0);
            f.motif = clamp(smoothstep(0.02, -0.02, abs(c.local.y) - 0.06) *
                            step(0.72, c.hash), 0.0, 1.0);
#endif
        } else if (sub == 4) { // pine plate bark: interlocked rounded plates
            float br = clamp(bevel, 0.02, 0.14);
            float hb = 0.5 - jw * 0.5 - br;
            float plate = procSdRoundBox(c.local, vec3(hb), br) * 2.0;
            f.sdSolid = plate + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.25 + 0.55 * c.hash +
                                   0.15 * f.macro, 0.0, 1.0);
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                 c.edge), 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
#endif
        } else { // vertical ridges + secondary peeling layer + furrows
            float r = 0.20 + 0.14 * c.hash;
            if (sub == 2) r *= 0.78;
            vec3 center = c.local - vec3((c.hash - 0.5) * 0.12, 0.0,
                                         (c.hash2 - 0.5) * 0.12);
            float ridge = procSdVerticalCapsule(center, 0.58, r) * 2.0;
            float inner = 1.0;
            if (sub == 3 || c.hash2 > 0.55) {
                vec3 center2 = center + vec3(0.10 * (c.hash - 0.5),
                                             0.02, 0.10 * (c.hash2 - 0.5));
                inner = procSdVerticalCapsule(center2, 0.52, r * 0.62) * 2.0;
                ridge = min(ridge, inner - 0.02);
            }
            if (sub == 2) ridge += clamp(f.macro, -1.0, 1.0) * 0.15;
            if (sub == 1) ridge -= 0.05;
            float crack = 1.0 - smoothstep(0.0, jw * 0.6 + 0.02, c.edge);
            ridge += crack * (0.10 + 0.18 * clamp(p.shapeA.w, 0.0, 1.5));
            f.sdSolid = ridge + f.macro * erg * 0.6;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(max(smoothstep(0.05, -0.03, inner - ridge),
                                       0.28 + 0.40 * c.hash +
                                       0.15 * (0.5 + 0.5 * f.macro)),
                                   0.0, 1.0);
            f.jointMask = clamp(max(crack * 0.85,
                                   smoothstep(-0.02, 0.06, f.sdSolid) * 0.5),
                                0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * sin(wq.y * 6.2831853 * rowsY * 3.0),
                             0.0, 1.0);
            f.motif = clamp(smoothstep(0.015, -0.015,
                abs(c.local.y) - 0.045) * step(0.78, c.hash), 0.0, 1.0);
#endif
        }
        if (sub == 3) f.accentBias = 0.18;
        if (sub == 5) f.accentBias = 0.05;

#endif // PROC3_MATERIAL_BARK_GLSL
