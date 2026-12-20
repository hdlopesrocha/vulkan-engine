#ifndef PROC3_MATERIAL_ORGANIC_MARBLE_VEIN_GLSL
#define PROC3_MATERIAL_ORGANIC_MARBLE_VEIN_GLSL

// Material family 12: Organic / crystal / abstract
// Subtype: Marble_Vein
// Scope-included by Proc3MaterialOrganic.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Marble vein slab.
        float vein = sin((wq.x * cells * 1.5 + wq.y * aspect * 2.0 +
                          wq.z * 0.7 + f.macro * 1.2) * 6.2831853);
        f.sdSolid = -(vein * 0.12 + f.macro * 0.08) + 0.04;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.motif = clamp(smoothstep(0.30, 0.06, abs(vein)), 0.0, 1.0);
        f.secondaryMix = clamp(0.5 + 0.35 * vein, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * vein, 0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_ORGANIC_MARBLE_VEIN_GLSL
