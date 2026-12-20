#ifndef PROC3_MATERIAL_WOOD_GLSL
#define PROC3_MATERIAL_WOOD_GLSL

// Material family Wood dispatcher. Shared setup lives here; each subtype
// recipe lives in its own Proc3MaterialWood_<Subtype>.glsl file and is
// scope-included into this branch (zero call/context overhead).
// ── Wood (planks, grain, knots) ────────────────
        float cellY = max(1.0, rows);
        float cellX = max(1.0, floor(cellY * max(aspect, 0.02) + 0.5));
        float cellZ = max(1.0, floor(cellY * 0.5 + 0.5));
        if (sub == 7) {
#include "Proc3MaterialWood_Raw_Wood_Grain.glsl"
        } else if (sub == 8) {
#include "Proc3MaterialWood_Hex_Wood_Tiles.glsl"
        } else {
            bool verticalPlanks = false;
            if (sub == 0) {
#include "Proc3MaterialWood_Horizontal_Planks.glsl"
            } else if (sub == 1) {
#include "Proc3MaterialWood_Vertical_Planks.glsl"
            } else if (sub == 2) {
#include "Proc3MaterialWood_Parquet.glsl"
            } else if (sub == 3) {
#include "Proc3MaterialWood_Weathered_Wood.glsl"
            } else if (sub == 4) {
#include "Proc3MaterialWood_Polished_Wood.glsl"
            } else if (sub == 5) {
#include "Proc3MaterialWood_Rough_Timber.glsl"
            } else if (sub == 6) {
#include "Proc3MaterialWood_Wood_Shingles.glsl"
            }
            if (verticalPlanks) { float t = cellX; cellX = cellY; cellY = t; }
            Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), 0,
                                    seed + 19.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            vec3 local = c.local;
            float br = clamp(bevel, 0.01, 0.10);
            vec3 hb = vec3(0.5 - jw * 0.7 - br,
                           0.5 - jw * 0.55 - br,
                           0.5 - jw * 0.75 - br);
            float plank = procSdRoundBox(local, hb, br) * 2.0;
            vec3 ff = vec3(max(2.0, floor(p.extraA.y * 0.5 + 0.5)),
                           max(2.0, floor(cellY * 0.5)),
                           max(2.0, floor(cellZ)));
            float fiber = proc3Wave(vec3(local.x * 2.0, c.cell.y, c.cell.z),
                                    vec3(2.0, ff.y, ff.z), seed + 29.0);
            plank += fiber * 0.035;
            float knot = 1.0;
            if (c.hash2 > 0.80) { // real knot boss unioned into the board
                float r = 0.10 + 0.07 * c.hash;
                vec3 off = vec3(0.14 * (c.hash - 0.5), 0.0, 0.10);
                knot = procSdEllipsoid(local - off, vec3(r * 1.5, r, r)) * 2.2;
                plank = min(plank, knot - 0.02);
            }
            f.sdSolid = plank + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.24 + 0.46 * c.hash +
                                   0.18 * fiber + 0.12 * f.macro, 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * fiber, 0.0, 1.0);
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                 c.edge), 0.0, 1.0);
            if (c.hash2 > 0.80)
                f.bump = max(f.bump, clamp(-knot, 0.0, 1.0) * 0.22);
#endif
        }

#endif // PROC3_MATERIAL_WOOD_GLSL
