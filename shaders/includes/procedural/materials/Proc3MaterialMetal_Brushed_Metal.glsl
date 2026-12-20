#ifndef PROC3_MATERIAL_METAL_BRUSHED_METAL_GLSL
#define PROC3_MATERIAL_METAL_BRUSHED_METAL_GLSL

// Material family 10: Metal / tech
// Subtype: Brushed_Metal
// Scope-included by Proc3MaterialMetal.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Brushed streaks.
        float fz = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
        float streak = proc3Wave(q, vec3(3.0, 2.0, fz), seed + 11.0);
        f.sdSolid = -(streak * 0.16 + 0.10) + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.45 + 0.45 * streak, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * streak, 0.0, 1.0);
        f.bump = max(streak, 0.0) * 0.12;
#endif

#endif // PROC3_MATERIAL_METAL_BRUSHED_METAL_GLSL
