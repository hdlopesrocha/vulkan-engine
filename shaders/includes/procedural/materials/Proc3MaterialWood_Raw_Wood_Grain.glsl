#ifndef PROC3_MATERIAL_WOOD_RAW_WOOD_GRAIN_GLSL
#define PROC3_MATERIAL_WOOD_RAW_WOOD_GRAIN_GLSL

// Material family 8: Wood (planks, grain, knots)
// Subtype: Raw_Wood_Grain
// Scope-included by Proc3MaterialWood.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Raw continuous 3D grain (vertical rings along x).
        vec3 ff = vec3(max(2.0, cellX), max(2.0, cellY * 0.5),
                       max(2.0, cellZ));
        float fiber = proc3Wave(q, ff, seed + 23.0);
        float ring = sin((q.x * p.extraA.y + f.macro * 0.8 +
                          fiber * 0.5) * 6.2831853);
        f.sdSolid = -(ring * 0.22 + fiber * 0.28 + 0.08);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        Proc3Cell c = proc3Cell(wq, vec3(max(2.0, rows * 0.5)), 0,
                                seed + 21.0);
        f.cellHash = c.hash;
        f.strata = clamp(0.5 + 0.5 * ring, 0.0, 1.0);
        f.secondaryMix = clamp(0.35 + 0.45 * (0.5 + 0.5 * ring) +
                               0.20 * fiber, 0.0, 1.0);
        f.bump = 0.0;
        if (c.hash2 > 0.78) {
            float knot = procSdTorus(vec3(c.local.x, c.local.z,
                                          c.local.y),
                                     vec2(0.22, 0.06)) * 2.2;
            f.bump = max(f.bump, clamp(-knot, 0.0, 1.0) * 0.25);
        }
#endif

#endif // PROC3_MATERIAL_WOOD_RAW_WOOD_GRAIN_GLSL
