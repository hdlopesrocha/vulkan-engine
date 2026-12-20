#ifndef PROC3_MATERIAL_COATING_GLSL
#define PROC3_MATERIAL_COATING_GLSL

// Material family Coating dispatcher. Shared setup lives here; each subtype
// recipe lives in its own Proc3MaterialCoating_<Subtype>.glsl file and is
// scope-included into this branch (zero call/context overhead).
// ── Coating / plaster / floor ──────────────────
        float cells = max(1.0, rows);
        if (sub == 3) {
#include "Proc3MaterialCoating_Asphalt.glsl"
        } else if (sub == 4) {
#include "Proc3MaterialCoating_Linoleum.glsl"
        } else if (sub == 5) {
#include "Proc3MaterialCoating_Terrazzo.glsl"
        } else if (sub == 7) {
#include "Proc3MaterialCoating_Pavement_Stone.glsl"
        } else {
            vec4 plasterFlags = vec4(0.0, 0.0, 0.0, 0.0);
            if (sub == 0) {
#include "Proc3MaterialCoating_Smooth_Plaster.glsl"
            } else if (sub == 1) {
#include "Proc3MaterialCoating_Rough_Stucco.glsl"
            } else if (sub == 2) {
#include "Proc3MaterialCoating_Cracked_Plaster.glsl"
            } else if (sub == 6) {
#include "Proc3MaterialCoating_Painted_Concrete.glsl"
            } else if (sub == 8) {
#include "Proc3MaterialCoating_Concrete.glsl"
            }
            bool crackedPlaster = plasterFlags.x > 0.5;
            bool peelingPaint = plasterFlags.y > 0.5;
            bool smoothPlaster = plasterFlags.z > 0.5;
            bool concretePores = plasterFlags.w > 0.5;
            float body = proc3Wave1(wq, max(2.0, cells * 0.7), seed + 41.0);
            float det = proc3Wave1(wq, max(2.0, cells * 1.7), seed + 43.0);
            float h = -(body * 0.42 + det * 0.16 + 0.10);
            float joints = 0.0;
            if (crackedPlaster) {
                float cc = max(2.0, cells);
                Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 45.0);
                #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.cellHash = c.hash;
                #endif
                float crack = 1.0 - smoothstep(0.0, jw * 0.9 + 0.025,
                                               c.edge);
                float crackScale = clamp(p.shapeC.z * 2.0, 0.0, 1.5);
                h += crack * (0.16 + 0.22 * clamp(p.shapeA.w, 0.0, 1.5)) *
                     crackScale;
                joints = crack * 0.85 * clamp(crackScale, 0.0, 1.0);
                if (peelingPaint) { // peeling paint patches: secondary layer
                    float peel = smoothstep(0.15, 0.42, f.macro +
                                            0.35 * det);
                    h -= peel * 0.035;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.motif = clamp(peel, 0.0, 1.0);
                    f.secondaryMix = clamp(peel, 0.0, 1.0);
#endif
                }
            } else {
                #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.cellHash = clamp(0.5 + 0.5 * det, 0.0, 1.0);
                if (smoothPlaster) { // smooth painted plaster: peel/undercoat patches
                    float peel = smoothstep(0.18, 0.46, f.macro + 0.35 * det);
                    f.secondaryMix = clamp(peel, 0.0, 1.0);
                    f.motif = clamp(peel, 0.0, 1.0);
                }
                #endif
            }
            if (concretePores) { // concrete pores
                float pc = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
                Proc3Cell c = proc3Cell(q, vec3(pc), 0, seed + 47.0);
                #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.cellHash = c.hash;
                #endif
                float pore = procSdSphere(c.local,
                                          0.16 + 0.10 * c.hash) * 2.4;
                h = max(h, -pore);
                joints = max(joints, smoothstep(0.02, -0.04, pore) * 0.5);
            }
            f.sdSolid = h + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            if (!peelingPaint) {
                f.secondaryMix = clamp(0.35 + 0.40 * det + 0.20 * f.macro,
                                       0.0, 1.0);
            }
            f.jointMask = clamp(joints, 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * det, 0.0, 1.0);
            f.bump = max(0.0, det) * 0.12;
#endif
        }

#endif // PROC3_MATERIAL_COATING_GLSL
