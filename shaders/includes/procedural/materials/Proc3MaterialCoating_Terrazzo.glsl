#ifndef PROC3_MATERIAL_COATING_TERRAZZO_GLSL
#define PROC3_MATERIAL_COATING_TERRAZZO_GLSL

// Material family 11: Coating / plaster / floor
// Subtype: Terrazzo
// Scope-included by Proc3MaterialCoating.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Terrazzo: slab + coloured chip union.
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

#endif // PROC3_MATERIAL_COATING_TERRAZZO_GLSL
