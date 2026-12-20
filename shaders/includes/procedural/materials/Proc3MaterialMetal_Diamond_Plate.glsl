#ifndef PROC3_MATERIAL_METAL_DIAMOND_PLATE_GLSL
#define PROC3_MATERIAL_METAL_DIAMOND_PLATE_GLSL

// Material family 10: Metal / tech
// Subtype: Diamond_Plate
// Scope-included by Proc3MaterialMetal.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Diamond tread plate.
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

#endif // PROC3_MATERIAL_METAL_DIAMOND_PLATE_GLSL
