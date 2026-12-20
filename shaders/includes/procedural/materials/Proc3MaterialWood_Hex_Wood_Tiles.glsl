#ifndef PROC3_MATERIAL_WOOD_HEX_WOOD_TILES_GLSL
#define PROC3_MATERIAL_WOOD_HEX_WOOD_TILES_GLSL

// Material family 8: Wood (planks, grain, knots)
// Subtype: Hex_Wood_Tiles
// Scope-included by Proc3MaterialWood.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Hex wood tiles (staggered honeycomb rows).
        float hexRows = max(1.0, rows);
        if (mod(hexRows, 2.0) > 0.5) hexRows += 1.0;
        Proc3Cell c = proc3Cell(wq, vec3(hexRows), 1, seed + 19.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float hex = procSdHexPrism(vec3(c.local.x, c.local.z, c.local.y),
                                   vec2(0.44 - jw * 0.4,
                                        0.5 - jw * 0.5)) * 2.0;
        f.sdSolid = hex + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.25 + 0.55 * c.hash +
                               0.20 * sin((c.local.x + c.local.z) * 18.0),
                               0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.9, c.edge),
                            0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * sin(c.local.z * 20.0), 0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_WOOD_HEX_WOOD_TILES_GLSL
