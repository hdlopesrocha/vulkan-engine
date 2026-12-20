#ifndef PROC3_MATERIAL_ORGANIC_CONCENTRIC_RINGS_GLSL
#define PROC3_MATERIAL_ORGANIC_CONCENTRIC_RINGS_GLSL

// Material family 12: Organic / crystal / abstract
// Subtype: Concentric_Rings
// Scope-included by Proc3MaterialOrganic.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Concentric rings (torus cross-sections).
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 59.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float rad = length(c.local * vec3(1.0, 0.85, 1.0));
        float ringFreq = max(2.0, floor(p.shapeD.x + 0.5));
        // Multiscale nested terrace rings around each jittered center.
        float stepPhase = fract(rad * ringFreq + c.hash * 0.5);
        float ringSd = (abs(stepPhase - 0.5) - (0.18 + jw * 0.5)) *
                       (0.55 / ringFreq);
        float coreMask = 1.0 - smoothstep(0.02, 0.10, rad);
        f.sdSolid = max(ringSd + 0.06, -coreMask * 0.22) * 2.2;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = smoothstep(0.012, -0.004,
                                    stepPhase - 0.5);
        f.motif = smoothstep(0.03, 0.0, abs(stepPhase - 0.5));
        f.jointMask = clamp(smoothstep(0.015, 0.0, stepPhase) * 0.5 +
                            coreMask * 0.3, 0.0, 1.0);
        f.strata = stepPhase;
#endif

#endif // PROC3_MATERIAL_ORGANIC_CONCENTRIC_RINGS_GLSL
