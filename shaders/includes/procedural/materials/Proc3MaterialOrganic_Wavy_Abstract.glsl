#ifndef PROC3_MATERIAL_ORGANIC_WAVY_ABSTRACT_GLSL
#define PROC3_MATERIAL_ORGANIC_WAVY_ABSTRACT_GLSL

// Material family 12: Organic / crystal / abstract
// Subtype: Wavy_Abstract
// Scope-included by Proc3MaterialOrganic.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Wavy labyrinth / Turing maze surface shift.
        float k = max(2.0, cells);
        vec3 g = wq * k * 6.2831853;
        float maze = sin(g.x) * cos(g.y) + sin(g.y) * cos(g.z) +
                     sin(g.z) * cos(g.x);
        float wave = maze + 0.55 * f.macro;
        f.sdSolid = (0.5 - smoothstep(-0.25, 0.55, wave)) * 0.30 - 0.12;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.strata = clamp(0.5 + 0.5 * wave, 0.0, 1.0);
        f.secondaryMix = clamp(0.45 + 0.42 * wave + 0.16 * f.macro,
                               0.0, 1.0);
        f.motif = clamp(smoothstep(0.15, 0.45, wave) *
                        smoothstep(-0.2, 0.2, sin(g.y * 2.0 + g.x * 3.0)),
                        0.0, 1.0);
        f.jointMask = clamp(smoothstep(0.0, 0.20, -wave) * 0.65, 0.0, 1.0);
        f.bump = clamp(0.5 + 0.5 * wave, 0.0, 1.0) * 0.10;
#endif

#endif // PROC3_MATERIAL_ORGANIC_WAVY_ABSTRACT_GLSL
