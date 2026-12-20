#ifndef PROC3_MATERIAL_METAL_PATTERNED_METAL_GLSL
#define PROC3_MATERIAL_METAL_PATTERNED_METAL_GLSL

// Material family 10: Metal / tech
// Subtype: Patterned_Metal
// Scope-included by Proc3MaterialMetal.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Patterned metal: raised hexagon insets.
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

#endif // PROC3_MATERIAL_METAL_PATTERNED_METAL_GLSL
