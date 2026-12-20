#ifndef PROC3_MATERIAL_METAL_RUSTED_STEEL_GLSL
#define PROC3_MATERIAL_METAL_RUSTED_STEEL_GLSL

// Material family 10: Metal / tech
// Subtype: Rusted_Steel
// Scope-included by Proc3MaterialMetal.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Rusted steel with corrosion pits.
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

#endif // PROC3_MATERIAL_METAL_RUSTED_STEEL_GLSL
