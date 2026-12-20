#ifndef PROC3_MATERIAL_GROUND_SNOW_GLSL
#define PROC3_MATERIAL_GROUND_SNOW_GLSL

// Material family 0: Ground / soil / leaf litter
// Subtype: Snow
// Scope-included by Proc3MaterialGround.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Snow: wind crust surface shift (no embedded solids).
        float drift = proc3Wave1(wq, max(2.0, rows * 1.4), seed + 23.0);
        f.sdSolid = -(body * 0.30 + drift * 0.14 + 0.08) + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.5 + 0.5 * drift + 0.25 * c.hash, 0.0, 1.0);
        f.bump = max(0.0, drift) * 0.15;
        f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_GROUND_SNOW_GLSL
