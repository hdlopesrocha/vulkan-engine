#ifndef PROC3_MATERIAL_COATING_PAVEMENT_STONE_GLSL
#define PROC3_MATERIAL_COATING_PAVEMENT_STONE_GLSL

// Material family 11: Coating / plaster / floor
// Subtype: Pavement_Stone
// Scope-included by Proc3MaterialCoating.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Pavement stones.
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

#endif // PROC3_MATERIAL_COATING_PAVEMENT_STONE_GLSL
