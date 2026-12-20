#ifndef PROC3_MATERIAL_MUD_GLSL
#define PROC3_MATERIAL_MUD_GLSL

// Material family Mud dispatcher. Shared setup lives here; each subtype
// recipe lives in its own Proc3MaterialMud_<Subtype>.glsl file and is
// scope-included into this branch (zero call/context overhead).
// ── Mud (plates/stones + water-filled cracks) ─
        float cells = max(2.0, rows);
        vec4 mudParams = vec4(0.0, 0.0, 0.0, 0.0);
        if (sub == 0) {
#include "Proc3MaterialMud_Wet_Smooth_Mud.glsl"
        } else if (sub == 1) {
#include "Proc3MaterialMud_Dry_Cracked_Mud.glsl"
        } else if (sub == 2) {
#include "Proc3MaterialMud_Rocky_Mud.glsl"
        } else if (sub == 3) {
#include "Proc3MaterialMud_Clay.glsl"
        } else if (sub == 4) {
#include "Proc3MaterialMud_Slurry.glsl"
        }
        bool smoothMud = mudParams.x > 0.5;
        bool crackedMud = mudParams.y > 0.5;
        bool rockyMud = mudParams.z > 0.5;
        if (smoothMud) {
            float body = proc3Wave1(wq, max(2.0, rows * 0.6), seed + 31.0);
            float det = proc3Wave1(wq, max(2.0, rows * 1.6), seed + 33.0);
            float h = -(body * 0.42 + det * 0.14 + 0.10) + f.macro * erg;
            if (crackedMud) {
                Proc3Cell cc = proc3Cell(wq, vec3(max(2.0, cells * 0.8)),
                                         0, seed + 35.0);
                #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.cellHash = cc.hash;
                #endif
                float crack = 1.0 - smoothstep(0.0, jw * 0.35 + 0.012,
                                               cc.edge);
                h += crack * (0.07 + 0.16 * clamp(p.shapeC.z, 0.0, 1.0));
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.jointMask = clamp(crack * 0.85, 0.0, 1.0);
                f.bump = max(0.0, det) * 0.12;
#endif
            } else {
                #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.cellHash = clamp(0.5 + 0.5 * det, 0.0, 1.0);
                #endif
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.bump = max(0.0, body) * 0.10;
#endif
            }
            f.sdSolid = h;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.5 + 0.5 * proc3Wave1(
                wq, max(2.0, rows * 1.1), seed + 37.0), 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * det, 0.0, 1.0);
#endif
        } else {
            Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 13.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float body = proc3Wave1(wq, max(2.0, cells * 0.6), seed + 31.0);
            float br = clamp(bevel + jw * 0.35, 0.01, 0.16);
            float hb = 0.5 - jw * 0.65 - br;
            float plate = procSdRoundBox(c.local, vec3(hb), br) * 2.0 +
                          body * 0.12 + f.macro * erg;
            if (rockyMud) {
                float r = 0.18 + 0.14 * c.hash;
                vec3 off = vec3(0.06 * (c.hash - 0.5), 0.05,
                                0.05 * (c.hash2 - 0.5));
                float stone = procSdEllipsoid(c.local - off,
                                  vec3(r, r * 0.70, r)) * 2.2;
                if (c.hash2 > 0.45) {
                    f.sdSolid = min(plate, stone - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = smoothstep(0.05, -0.03, stone);
                    f.bump = max(f.bump, clamp(-stone * 0.4, 0.0, 1.0) * 0.28);
#endif
                } else {
                    f.sdSolid = plate;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = clamp(0.35 + 0.45 * c.hash, 0.0, 1.0);
#endif
                }
            } else {
                f.sdSolid = plate;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.35 + 0.45 * c.hash +
                                       0.15 * f.macro, 0.0, 1.0);
#endif
            }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.jointMask = clamp(smoothstep(hb * 2.0 - 0.10, hb * 2.0, c.edge),
                                0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
#endif
        }
        f.accentBias = mudParams.w;

#endif // PROC3_MATERIAL_MUD_GLSL
