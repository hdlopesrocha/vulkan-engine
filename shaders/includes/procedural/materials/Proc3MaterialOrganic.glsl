#ifndef PROC3_MATERIAL_ORGANIC_GLSL
#define PROC3_MATERIAL_ORGANIC_GLSL

// Material family Organic dispatcher. Shared setup lives here; each subtype
// recipe lives in its own Proc3MaterialOrganic_<Subtype>.glsl file and is
// scope-included into this branch (zero call/context overhead).
// ── Organic / crystal / abstract ──────────────────────────
        float cells = max(1.0, rows);
        if (sub == 0) {
#include "Proc3MaterialOrganic_Swirling_Abstract.glsl"
        } else if (sub == 1) {
#include "Proc3MaterialOrganic_Cellular_Abstract.glsl"
        } else if (sub == 2) {
#include "Proc3MaterialOrganic_Wavy_Abstract.glsl"
        } else if (sub == 3) {
#include "Proc3MaterialOrganic_Alien_Flesh.glsl"
        } else if (sub == 4) {
#include "Proc3MaterialOrganic_Lava_Crust.glsl"
        } else if (sub == 5 || sub == 6) {
#include "Proc3MaterialOrganic_Crystal_Metal.glsl"
        } else if (sub == 7) {
#include "Proc3MaterialOrganic_Marble_Vein.glsl"
        } else if (sub == 8) {
#include "Proc3MaterialOrganic_Plaid_Abstract.glsl"
        } else if (sub == 9) {
#include "Proc3MaterialOrganic_Concentric_Rings.glsl"
        } else {
            // Cellular/wavy fallback.
            float cc = max(2.0, cells);
            Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 61.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            float r = 0.36 + 0.12 * c.hash;
            float blob = procSdEllipsoid(c.local, vec3(r, r * 0.85, r)) * 2.2;
            f.sdSolid = blob + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.35 + 0.45 * c.hash, 0.0, 1.0);
#endif
        }

#endif // PROC3_MATERIAL_ORGANIC_GLSL
