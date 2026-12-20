#ifndef PROC3_MATERIAL_ORGANIC_CELLULAR_ABSTRACT_GLSL
#define PROC3_MATERIAL_ORGANIC_CELLULAR_ABSTRACT_GLSL

// Material family 12: Organic / crystal / abstract
// Subtype: Cellular_Abstract
// Scope-included by Proc3MaterialOrganic.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Cellular blobs (union of rounded cells).
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 49.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float r = 0.43 + 0.10 * c.hash;
        float blob = procSdEllipsoid(c.local, vec3(r, r * 0.86, r)) * 2.0;
        // Carved central pit: cell wall/blob minus inner core solid. The
        // wall is the secondary material, the pit floor the primary.
        float core = procSdEllipsoid(c.local, vec3(r * 0.52, r * 0.45,
                                                   r * 0.52)) * 2.2;
        f.sdSolid = max(blob, -core) + f.macro * 0.10;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = smoothstep(-0.04, 0.02, core);
        f.motif = smoothstep(0.49, 0.51, c.hash);
        f.jointMask = clamp(max(smoothstep(-0.02, 0.06, blob) * 0.7,
                                smoothstep(0.02, -0.04, core) * 0.5),
                            0.0, 1.0);
        f.bump = clamp(-blob * 0.3, 0.0, 1.0) * 0.2;
#endif

#endif // PROC3_MATERIAL_ORGANIC_CELLULAR_ABSTRACT_GLSL
