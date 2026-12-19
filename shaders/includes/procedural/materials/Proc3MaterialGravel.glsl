#ifndef PROC3_MATERIAL_GRAVEL_GLSL
#define PROC3_MATERIAL_GRAVEL_GLSL

// Material family 5: Gravel (repeated pebble field + filler union).
// Evaluates the family-specific structural SDF and shading masks into f.
// Included inside proc3FamilyFields() branch scope; shares the decoded
// common parameters and Proc3Fields f directly (zero call overhead).

 // ── Gravel: repeated pebble field + filler union
        float cells = max(2.0, rows);
        vec3 cnt = vec3(cells * max(1.0, aspect * 0.7), cells, cells);
        float angular = clamp(p.shapeD.y, 0.0, 1.0);
        float pebRadius = (sub == 2 || sub == 4) ? 0.29 : 0.38;
        vec3 flatten = (sub == 1)
            ? vec3(0.78, 0.55, 0.82)
            : vec3(0.86, 0.68, 0.82);
        // Universal bounded-neighbour repeated pebble SDF (3x3x3 candidate
        // search, deterministic wrapped hashes, world-anchored periodic).
        ProcPebbleField pf = procRepeatedPebble3(
            wq, cnt, pebRadius, 0.28, 0.24, flatten, angular, 0.22,
            seed + 15.0, int(p.qualityParams.w + 0.5));
        float pebA = pf.sd * 2.2;
        Proc3Cell c2 = proc3Cell(wq + vec3(0.37, 0.61, 0.19),
                                 cnt * 1.35, 0, seed + 17.0);
        // Secondary pebbles on a denser complementary lattice: a real union of
        // two different pebble SDFs with their own colours/materials.
        vec3 cb = (vec3(c2.hash, c2.hash2, fract(c2.hash * 5.1 + c2.hash2)) -
                   0.5) * 0.22;
        float rB = 0.18 + 0.09 * c2.hash2;
        float pebB = procSdEllipsoid(c2.local - cb,
                        vec3(rB, rB * 0.70, rB * 0.86)) * 2.2;
        f.sdSolid = procOpSmoothUnion(pebA, pebB, 0.025) + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = smoothstep(0.05, -0.03, pebB - pebA);
        if (pebB > pebA) f.secondaryMix *= 0.55;
        f.cellHash = (pebB < pebA) ? c2.hash : pf.hash;
        f.bump = max(clamp(-f.sdSolid * 0.35, 0.0, 1.0) * 0.30, 0.0);
        f.strata = clamp(0.5 + 0.5 * c2.hash, 0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_GRAVEL_GLSL
