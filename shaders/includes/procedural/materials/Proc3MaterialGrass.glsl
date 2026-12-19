#ifndef PROC3_MATERIAL_GRASS_GLSL
#define PROC3_MATERIAL_GRASS_GLSL

// Material family 1: Grass (soil body + 3D blade capsules).
// Evaluates the family-specific structural SDF and shading masks into f.
// Included inside proc3FamilyFields() branch scope; shares the decoded
// common parameters and Proc3Fields f directly (zero call overhead).

 // ── Grass (soil body + 3D blade capsules) ──────
        float cells = max(2.0, rows);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 7.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float soil = -(proc3Wave1(wq, max(2.0, rows * 0.5), seed + 23.0) *
                           0.42 + 0.10);
        float bh = (sub == 2) ? 0.34 : (sub == 3 ? 0.68 : (sub == 1 ? 0.44 : 0.54));
        float br = (sub == 2) ? 0.036 : (sub == 1 ? 0.040 : 0.030);
        vec3 root1 = vec3((c.hash - 0.5) * 0.34, -0.48,
                          (c.hash2 - 0.5) * 0.34);
        vec3 lean1 = vec3((c.hash - 0.5) * 0.42, 0.0, (c.hash2 - 0.5) * 0.42);
        float blade1 = procSdCurvedBlade(c.local, root1, lean1,
                                         bh + 0.18 * c.hash,
                                         br + 0.015 * c.hash2, 0.22) * 2.2;
        vec3 root2 = vec3((c.hash2 - 0.5) * 0.46, -0.48,
                          (c.hash - 0.5) * 0.42);
        vec3 lean2 = vec3(0.35 * (c.hash2 - 0.5) + 0.15, 0.0,
                          0.35 * (c.hash - 0.5) - 0.10);
        float blade2 = procSdCurvedBlade(c.local, root2, lean2,
                                         bh * 0.86 + 0.14 * c.hash2,
                                         br * 0.85, 0.20) * 2.2;
        float blade = procOpSmoothUnion(blade1, blade2, 0.03) - 0.014 * erosion;
        f.sdSolid = procOpSmoothUnion(soil, blade, 0.04);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(smoothstep(0.03, -0.03, blade1 - blade2) *
                                   (0.45 + 0.55 * c.hash2) +
                               0.22 * (0.5 + 0.5 * c.local.y),
                               0.0, 1.0);
        f.jointMask = clamp(smoothstep(-0.02, 0.12, blade), 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
        f.bump = max(0.0, c.local.y) * 0.18;
#endif
        if (sub == 1) f.accentBias = 0.12;
        if (sub == 4) f.accentBias = 0.16;

#endif // PROC3_MATERIAL_GRASS_GLSL
