#ifndef PROC3_MATERIAL_BARK_GLSL
#define PROC3_MATERIAL_BARK_GLSL

// Material family Bark dispatcher. Shared setup lives here; each subtype
// recipe lives in its own Proc3MaterialBark_<Subtype>.glsl file and is
// scope-included into this branch (zero call/context overhead).
// ── Bark (ridges, plates, furrows) ─────────────
        float cols = max(2.0, rows);
        float rowsY = max(1.0, floor((sub == 4 ? rows * 0.5 : rows * 0.35) +
                                     0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cols, rowsY, cols), 0, seed + 23.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        vec4 barkParams = vec4(0.0, 0.0, 0.0, 0.0);
        if (sub == 2) {
#include "Proc3MaterialBark_Smooth_Bark.glsl"
        } else if (sub == 4) {
#include "Proc3MaterialBark_Pine_Plate_Bark.glsl"
        } else {
            bool forceInner = barkParams.x > 0.5;
            bool ridged = barkParams.y > 0.5;
            if (sub == 0) {
#include "Proc3MaterialBark_Furrowed_Bark.glsl"
            } else if (sub == 1) {
#include "Proc3MaterialBark_Ridged_Bark.glsl"
            } else if (sub == 3) {
#include "Proc3MaterialBark_Peeling_Bark.glsl"
            } else if (sub == 5) {
#include "Proc3MaterialBark_Cork_Bark.glsl"
            } else if (sub == 6) {
#include "Proc3MaterialBark_Grey_Weathered_Bark.glsl"
            }
            // Vertical ridges + secondary peeling layer + furrows.
            float r = 0.20 + 0.14 * c.hash;
            vec3 center = c.local - vec3((c.hash - 0.5) * 0.12, 0.0,
                                         (c.hash2 - 0.5) * 0.12);
            float ridge = procSdVerticalCapsule(center, 0.58, r) * 2.0;
            float inner = 1.0;
            if (forceInner || c.hash2 > 0.55) {
                vec3 center2 = center + vec3(0.10 * (c.hash - 0.5),
                                             0.02, 0.10 * (c.hash2 - 0.5));
                inner = procSdVerticalCapsule(center2, 0.52, r * 0.62) * 2.0;
                ridge = min(ridge, inner - 0.02);
            }
            if (ridged) ridge -= 0.05;
            float crack = 1.0 - smoothstep(0.0, jw * 0.6 + 0.02, c.edge);
            ridge += crack * (0.10 + 0.18 * clamp(p.shapeA.w, 0.0, 1.5));
            f.sdSolid = ridge + f.macro * erg * 0.6;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(max(smoothstep(0.05, -0.03, inner - ridge),
                                       0.28 + 0.40 * c.hash +
                                       0.15 * (0.5 + 0.5 * f.macro)),
                                   0.0, 1.0);
            f.jointMask = clamp(max(crack * 0.85,
                                   smoothstep(-0.02, 0.06, f.sdSolid) * 0.5),
                                0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * sin(wq.y * 6.2831853 * rowsY * 3.0),
                             0.0, 1.0);
            f.motif = clamp(smoothstep(0.015, -0.015,
                abs(c.local.y) - 0.045) * step(0.78, c.hash), 0.0, 1.0);
#endif
        }
        f.accentBias = barkParams.z;

#endif // PROC3_MATERIAL_BARK_GLSL
