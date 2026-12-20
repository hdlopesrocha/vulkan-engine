#ifndef PROC3_MATERIAL_GROUND_GLSL
#define PROC3_MATERIAL_GROUND_GLSL

// Material family Ground dispatcher. Shared setup lives here; each subtype
// recipe lives in its own Proc3MaterialGround_<Subtype>.glsl file and is
// scope-included into this branch (zero call/context overhead).
// ── Ground / soil / leaf litter ──────────────────────
        float cells = max(2.0, rows * 0.75);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 5.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float body = proc3Wave1(wq, max(2.0, rows * 0.7), seed + 21.0);
        float soil = -(body * 0.50 + 0.08) + f.macro * erg;
        float fissure = 1.0 - smoothstep(0.0, jw * 0.45 + 0.012, c.edge);
        if (sub != 5) {
            soil += fissure * (0.06 + 0.16 * clamp(p.shapeC.z, 0.0, 1.0)) *
                    clamp(p.shapeA.w, 0.25, 1.5);
        }
        if (sub == 5) {
#include "Proc3MaterialGround_Snow.glsl"
        } else if (sub == 3) {
#include "Proc3MaterialGround_Leaf_Litter.glsl"
        } else {
#include "Proc3MaterialGround_Soil.glsl"
#include "Proc3MaterialGround_Dirt.glsl"
#include "Proc3MaterialGround_Forest_Floor.glsl"
#include "Proc3MaterialGround_Wet_Ground.glsl"
#include "Proc3MaterialGround_Mossy_Ground.glsl"
#include "Proc3MaterialGround_Peat.glsl"
            float trigger = (sub == 4) ? PROC3_GROUND_WET_GROUND_TRIGGER
                : ((sub == 1) ? PROC3_GROUND_DIRT_TRIGGER
                : PROC3_GROUND_SOIL_TRIGGER);
            if (sub == 6) trigger = PROC3_GROUND_MOSSY_GROUND_TRIGGER;
            if (sub == 7) trigger = PROC3_GROUND_PEAT_TRIGGER;
            vec3 off = vec3((c.hash - 0.5) * 0.22, (c.hash2 - 0.5) * 0.18,
                            (fract(c.hash * 7.3) - 0.5) * 0.22);
            vec3 pr = vec3(0.22 + 0.20 * c.hash,
                           0.75 * (0.22 + 0.20 * c.hash),
                           0.74 + 0.20 * c.hash2);
            float stone = procSdEllipsoid(c.local - off, pr) * 2.2;
            if (c.hash2 > trigger) {
                f.sdSolid = min(soil, stone - 0.03);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = smoothstep(0.05, -0.035, stone);
                f.bump = max(f.bump, clamp(-stone * 0.4, 0.0, 1.0) * 0.30);
#endif
            } else {
                f.sdSolid = soil;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.30 + 0.42 * c.hash +
                                       0.18 * f.macro, 0.0, 1.0);
#endif
            }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
            f.jointMask = clamp(max(fissure * 0.75,
                                    smoothstep(-0.02, 0.05, f.sdSolid) * 0.5),
                                0.0, 1.0);
#endif
            if (sub == 4) f.accentBias = PROC3_GROUND_WET_GROUND_ACCENT_BIAS;
        }

#endif // PROC3_MATERIAL_GROUND_GLSL
