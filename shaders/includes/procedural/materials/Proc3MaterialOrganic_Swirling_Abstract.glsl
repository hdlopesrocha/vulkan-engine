#ifndef PROC3_MATERIAL_ORGANIC_SWIRLING_ABSTRACT_GLSL
#define PROC3_MATERIAL_ORGANIC_SWIRLING_ABSTRACT_GLSL

// Material family 12: Organic / crystal / abstract
// Subtype: Swirling_Abstract
// Scope-included by Proc3MaterialOrganic.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Periodic maze/ribbon field (gyroid-like union).
        float k = max(2.0, cells);
        vec3 g = wq * k * 6.2831853;
        float m = sin(g.x) * cos(g.y) + sin(g.y) * cos(g.z) +
                  sin(g.z) * cos(g.x);
        float band = m + 0.45 * f.macro;
        f.sdSolid = (abs(band) - 0.42) * 0.22 -
                    0.015 * clamp(p.shapeD.w, 0.0, 1.5);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.strata = clamp(0.5 + 0.5 * band, 0.0, 1.0);
        f.secondaryMix = clamp(0.45 + 0.45 * sin(g.x * 2.0 + g.z) +
                               0.15 * f.macro, 0.0, 1.0);
        f.motif = clamp(smoothstep(0.22, 0.05, abs(band)) * 0.6, 0.0, 1.0);
        f.bump = clamp(-f.sdSolid * 2.0, 0.0, 1.0) * 0.20;
#endif

#endif // PROC3_MATERIAL_ORGANIC_SWIRLING_ABSTRACT_GLSL
