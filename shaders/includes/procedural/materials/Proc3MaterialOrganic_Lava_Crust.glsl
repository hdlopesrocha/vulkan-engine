#ifndef PROC3_MATERIAL_ORGANIC_LAVA_CRUST_GLSL
#define PROC3_MATERIAL_ORGANIC_LAVA_CRUST_GLSL

// Material family 12: Organic / crystal / abstract
// Subtype: Lava_Crust
// Scope-included by Proc3MaterialOrganic.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Lava crust plates + glowing fissures.
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 51.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float br = clamp(bevel + 0.02, 0.01, 0.12);
        float plate = procSdRoundBox(c.local,
                                     vec3(0.5 - jw * 0.55 - br), br) * 2.0;
        plate += f.macro * 0.10 +
                 proc3Wave1(wq, cc * 1.5, seed + 53.0) * 0.05;
        f.sdSolid = plate;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.3 + 0.45 * c.hash + 0.15 * f.macro,
                               0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                             c.edge), 0.0, 1.0);
        f.motif = clamp(smoothstep(0.02, 0.10, -plate) * 0.0 +
                        smoothstep(0.10, 0.02, abs(plate)) * 0.35,
                        0.0, 1.0);
        f.bump = clamp(-plate * 0.3, 0.0, 1.0) * 0.25;
#endif
        f.accentBias = 0.38;

#endif // PROC3_MATERIAL_ORGANIC_LAVA_CRUST_GLSL
