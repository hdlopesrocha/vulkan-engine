#ifndef PROC3_MATERIAL_GRAVEL_GLSL
#define PROC3_MATERIAL_GRAVEL_GLSL

// Material family Gravel dispatcher. Shared setup lives here; each subtype
// recipe lives in its own Proc3MaterialGravel_<Subtype>.glsl file and is
// scope-included into this branch (zero call/context overhead).
// ── Gravel: repeated pebble field + filler union
        float cells = max(2.0, rows);
        vec3 cnt = vec3(cells * max(1.0, aspect * 0.7), cells, cells);
        float angular = clamp(p.shapeD.y, 0.0, 1.0);
        vec4 gravelParams = vec4(0.38, 0.86, 0.68, 0.82);
        if (sub == 0) {
#include "Proc3MaterialGravel_Rounded_Pebbles.glsl"
        } else if (sub == 1) {
#include "Proc3MaterialGravel_Angular_Gravel.glsl"
        } else if (sub == 2) {
#include "Proc3MaterialGravel_Wet_Pebbles.glsl"
        } else if (sub == 3) {
#include "Proc3MaterialGravel_Mixed_Cobble.glsl"
        } else if (sub == 4) {
#include "Proc3MaterialGravel_Fine_Gravel.glsl"
        }
        float pebRadius = gravelParams.x;
        vec3 flatten = gravelParams.yzw;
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
