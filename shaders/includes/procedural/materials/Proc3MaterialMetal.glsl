#ifndef PROC3_MATERIAL_METAL_GLSL
#define PROC3_MATERIAL_METAL_GLSL

// Material family Metal dispatcher. Shared setup lives here; each subtype
// recipe lives in its own Proc3MaterialMetal_<Subtype>.glsl file and is
// scope-included into this branch (zero call/context overhead).
// ── Metal / tech ──────────────────────────────
        float cells = max(1.0, rows);
        if (sub == 0) {
#include "Proc3MaterialMetal_Brushed_Metal.glsl"
        } else if (sub == 8) {
#include "Proc3MaterialMetal_Diamond_Plate.glsl"
        } else if (sub == 9) {
#include "Proc3MaterialMetal_Rusted_Steel.glsl"
        } else if (sub == 10) {
#include "Proc3MaterialMetal_Plastic_Mesh.glsl"
        } else if (sub == 1) {
#include "Proc3MaterialMetal_Patterned_Metal.glsl"
        } else {
            // Riveted plates / panels / greeble / armor.
            int plateKind = 0;
            if (sub == 2) {
#include "Proc3MaterialMetal_Riveted_Plates.glsl"
            } else if (sub == 3) {
#include "Proc3MaterialMetal_Metal_Panels.glsl"
            } else if (sub == 4) {
#include "Proc3MaterialMetal_Greeble_Tech.glsl"
            } else if (sub == 5) {
#include "Proc3MaterialMetal_Sci_Fi_Armor.glsl"
            } else if (sub == 6) {
#include "Proc3MaterialMetal_Sci_Fi_Floor.glsl"
            } else if (sub == 7) {
#include "Proc3MaterialMetal_Sci_Fi_Wall.glsl"
            }
            float cellY = max(1.0, cells);
            float cellX = max(1.0, floor(cellY * max(aspect, 0.5) + 0.5));
            float cellZ = max(1.0, floor(cellY * 0.7 + 0.5));
            Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), 1,
                                    seed + 33.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float br = clamp(bevel, 0.01, 0.10);
            vec3 hb = vec3(0.5 - jw * 0.7 - br,
                           0.5 - jw * 0.7 - br,
                           0.5 - jw * 0.7 - br);
            float plate = procSdRoundBox(c.local, hb, br) * 2.0 +
                          f.macro * erg * 0.4;
            float extra = 1.0;
            if (plateKind == 1) { // corner rivets as true 3D spheres
                vec3 rp = vec3(abs(c.local.x) - 0.30,
                               abs(c.local.y) - 0.30,
                               abs(c.local.z) - 0.30);
                extra = procSdSphere(rp, 0.075) * 2.2;
                f.sdSolid = min(plate, extra - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = smoothstep(0.04, -0.03, extra);
                f.bump = clamp(-extra, 0.0, 1.0) * 0.35;
#endif
            } else if (plateKind == 2) {
                float bar = procSdRoundBox(c.local - vec3(0.0, 0.05, 0.0),
                                           vec3(0.28, 0.08, 0.34),
                                           0.04) * 2.2;
                f.sdSolid = min(plate, bar - 0.03);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = smoothstep(0.05, -0.03, bar);
                f.bump = clamp(-bar, 0.0, 1.0) * 0.28;
#endif
            } else {
                f.sdSolid = plate;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.24 + 0.52 * c.hash +
                                       0.14 * f.macro, 0.0, 1.0);
                f.bump = max(0.0, c.hash2 - 0.82) * 0.4;
#endif
            }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                 c.edge), 0.0, 1.0);
            float panelRect = smoothstep(0.42, 0.36,
                max(abs(c.local.x), abs(c.local.y)));
            f.motif = clamp(panelRect * 0.35, 0.0, 1.0);
            f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
#endif
        }

#endif // PROC3_MATERIAL_METAL_GLSL
