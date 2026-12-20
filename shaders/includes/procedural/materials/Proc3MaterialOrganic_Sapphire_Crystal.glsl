#ifndef PROC3_MATERIAL_ORGANIC_SAPPHIRE_CRYSTAL_GLSL
#define PROC3_MATERIAL_ORGANIC_SAPPHIRE_CRYSTAL_GLSL

// Material family 12: Organic / crystal / abstract
// Subtype: Sapphire_Crystal
// Scope-included by Proc3MaterialOrganic.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Crystal shards (facet plane intersection).
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 55.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        vec3 local = c.local;
        // Universal crystal primitive: regular prism intersected with
        // tilted facet planes and a diagonal cleavage plane.
        float shard = procSdCrystal(local, 0.43 + 0.06 * c.hash,
                                    0.43 + 0.05 * c.hash2,
                                    5 + int(floor(c.hash * 3.0)),
                                    0.18, c.hash * 7.0) * 2.2;
        vec3 d = abs(local) * vec3(1.0, 1.15, 0.85);
        float diag = (d.x + d.y + d.z) * 0.57735027 -
                     (0.36 + 0.08 * c.hash2);
        f.sdSolid = shard + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.3 + 0.45 * (0.5 + 0.5 * diag * 4.0) +
                               0.2 * c.hash, 0.0, 1.0);
        f.motif = clamp(smoothstep(0.03, -0.01, abs(diag)) * 0.6 +
                        smoothstep(0.04, -0.01, abs(shard)) * 0.4,
                        0.0, 1.0);
        f.jointMask = clamp(smoothstep(0.0, 0.08, shard) * 0.5, 0.0, 1.0);
        f.bump = clamp(-shard * 0.3, 0.0, 1.0) * 0.2;
#endif

#endif // PROC3_MATERIAL_ORGANIC_SAPPHIRE_CRYSTAL_GLSL
