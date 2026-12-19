#ifndef PROC3_MATERIAL_SAND_GLSL
#define PROC3_MATERIAL_SAND_GLSL

// Material family 3: Sand (ripples + coarse grains).
// Evaluates the family-specific structural SDF and shading masks into f.
// Included inside proc3FamilyFields() branch scope; shares the decoded
// common parameters and Proc3Fields f directly (zero call overhead).

 // ── Sand (ripples + coarse grains) ─────────────
        float cells = max(2.0, rows);
        float body = proc3Wave1(wq, max(2.0, rows * 0.5), seed + 29.0);
        float phase = (wq.x * rows + wq.y * rows * 0.22 +
                       wq.z * rows * 0.41 + body * 0.55) * 6.2831853;
        float ripple = sin(phase);
        float bodySd = -(ripple * 0.26 + body * 0.22 + 0.08) +
                       f.macro * erg;
        if (sub == 0 || sub == 1 || sub == 3) {
            f.sdSolid = bodySd;
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = clamp(0.5 + 0.5 * ripple, 0.0, 1.0);
            #endif
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.5 + 0.42 * ripple + 0.20 * f.macro,
                                   0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * ripple, 0.0, 1.0);
            f.bump = max(0.0, -bodySd) * 0.12;
#endif
        } else {
            Proc3Cell c = proc3Cell(wq, vec3(cells * 1.7), 0, seed + 11.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            if (sub == 2 || sub == 4 || c.hash2 > 0.78) {
                float r = 0.15 + 0.13 * c.hash;
                vec3 off = vec3(0.05 * (c.hash - 0.5), 0.04,
                                0.05 * (c.hash2 - 0.5));
                float peb = procSdEllipsoid(c.local - off,
                              vec3(r, r * 0.58, r * 0.85)) * 2.4;
                f.sdSolid = min(bodySd, peb - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = smoothstep(0.05, -0.03, peb);
                f.bump = max(f.bump, clamp(-peb * 0.4, 0.0, 1.0) * 0.30);
#endif
            } else {
                f.sdSolid = bodySd;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.5 + 0.35 * ripple +
                                       0.20 * f.macro, 0.0, 1.0);
#endif
            }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.strata = clamp(0.5 + 0.5 * ripple, 0.0, 1.0);
#endif
        }

#endif // PROC3_MATERIAL_SAND_GLSL
