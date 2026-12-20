#ifndef PROC3_MATERIAL_BARK_SMOOTH_BARK_GLSL
#define PROC3_MATERIAL_BARK_SMOOTH_BARK_GLSL

// Material family 9: Bark (ridges, plates, furrows)
// Subtype: Smooth_Bark
// Scope-included by Proc3MaterialBark.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Smooth bark: shallow surface-shift ridges.
        float ridge = proc3Wave(wq, vec3(cols, 2.0, cols), seed + 25.0);
        f.sdSolid = -(ridge * 0.20 + 0.14) + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.5 + 0.35 * ridge + 0.2 * c.hash, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * sin(wq.x * 6.2831853 * cols * 2.0),
                         0.0, 1.0);
        f.motif = clamp(smoothstep(0.02, -0.02, abs(c.local.y) - 0.06) *
                        step(0.72, c.hash), 0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_BARK_SMOOTH_BARK_GLSL
