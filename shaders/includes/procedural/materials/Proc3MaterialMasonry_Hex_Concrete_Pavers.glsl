#ifndef PROC3_MATERIAL_MASONRY_HEX_CONCRETE_PAVERS_GLSL
#define PROC3_MATERIAL_MASONRY_HEX_CONCRETE_PAVERS_GLSL

// Material family 6: Masonry (blocks + mortar + pattern)
// Subtype: Hex_Concrete_Pavers
// Scope-included by Proc3MaterialMasonry.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Hex concrete pavers.
        float rr = 0.46 - jw * 0.5;
        float hex = procSdHexPrism(vec3(local.x, local.z, local.y),
                                   vec2(rr, 0.5 - jw * 0.55)) * 2.0;
        f.sdSolid = hex + f.macro * erg;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.25 + 0.55 * c.hash, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(rr - 0.08, rr, c.edge),
                            0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_MASONRY_HEX_CONCRETE_PAVERS_GLSL
