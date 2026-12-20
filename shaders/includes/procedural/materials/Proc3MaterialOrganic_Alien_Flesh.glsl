#ifndef PROC3_MATERIAL_ORGANIC_ALIEN_FLESH_GLSL
#define PROC3_MATERIAL_ORGANIC_ALIEN_FLESH_GLSL

// Material family 12: Organic / crystal / abstract
// Subtype: Alien_Flesh
// Scope-included by Proc3MaterialOrganic.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Flesh: smooth wet blobs + inner cells.
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 49.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float r = 0.44 + 0.10 * c.hash;
        float blob = procSdEllipsoid(c.local, vec3(r, r * 0.85, r)) * 2.0;
        f.sdSolid = blob + f.macro * 0.10;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        float veins = proc3Wave1(wq, max(2.0, cells * 2.0), seed + 51.0);
        f.secondaryMix = clamp(0.35 + 0.45 * veins + 0.2 * c.hash,
                               0.0, 1.0);
        f.motif = clamp(smoothstep(0.24, 0.10, abs(veins)) * 0.55, 0.0, 1.0);
        f.jointMask = clamp(smoothstep(-0.02, 0.06, blob) * 0.6, 0.0, 1.0);
        f.bump = max(veins, 0.0) * 0.15;
#endif

#endif // PROC3_MATERIAL_ORGANIC_ALIEN_FLESH_GLSL
