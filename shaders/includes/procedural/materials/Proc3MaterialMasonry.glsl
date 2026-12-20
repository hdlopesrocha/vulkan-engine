#ifndef PROC3_MATERIAL_MASONRY_GLSL
#define PROC3_MATERIAL_MASONRY_GLSL

// Material family Masonry dispatcher. Shared setup lives here; each subtype
// recipe lives in its own Proc3MaterialMasonry_<Subtype>.glsl file and is
// scope-included into this branch (zero call/context overhead).
// ── Masonry (blocks + mortar + pattern) ────────
        if (sub == 8) {
#include "Proc3MaterialMasonry_Portuguese_Wave_Paving.glsl"
        } else {
            float cellY = max(2.0, rows);
            float cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
            // Bricks are square in plan: world X and Z cell counts match.
            float cellZ = cellX;
            int bond = 1;
            if (sub == 4 || sub == 5 || sub == 6) {
                cellX = max(2.0, rows); cellY = max(2.0, rows);
                cellZ = max(2.0, rows); bond = 0;
            } else if (sub == 1 || sub == 2) {
                // Herringbone / basket-weave: square cells with paired bricks
                // alternating orientation per 2x2 block (interlocking lattice).
                cellX = max(2.0, rows); cellY = max(2.0, rows);
                cellZ = max(2.0, rows); bond = 0;
                if (mod(cellX, 2.0) > 0.5) cellX += 1.0;
                if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
                if (mod(cellZ, 2.0) > 0.5) cellZ += 1.0;
            } else if (sub == 3) {
                bond = 0;
            } else if (sub == 10) {
                cellY = max(2.0, rows);
            }
            if (cellY > 0.5) {
                if (bond == 1 && mod(cellY, 2.0) > 0.5) cellY += 1.0;
                if (bond == 2 && mod(cellY, 3.0) > 0.5)
                    cellY += 3.0 - mod(cellY, 3.0);
                Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), bond,
                                        seed + 17.0);
                #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.cellHash = c.hash;
                #endif
                vec3 local = c.local;
                if (sub == 4 || sub == 5 || sub == 6) {
#include "Proc3MaterialMasonry_Rubble_Stone.glsl"
                } else if (sub == 10) {
#include "Proc3MaterialMasonry_Hex_Concrete_Pavers.glsl"
                } else {
                    bool herringbone = (sub == 1 || sub == 2);
                    float br = clamp(bevel * (0.78 + 0.34 * c.hash),
                                     0.008, 0.11);
                    // Square X/Z brick footprint: equal half extents on both
                    // in-plane axes (Y keeps the stacked brick height).
                    vec3 hb = vec3(0.5 - jw * 0.55 - br,
                                   0.5 - jw * 0.55 - br,
                                   0.5 - jw * 0.55 - br);
                    vec3 l = local;
                    if (herringbone) {
                        float block = mod(floor(c.cell.x * 0.5) +
                                          floor(c.cell.z * 0.5), 2.0);
                        if (block > 0.5) l.xz = l.zx;
                        hb = vec3(0.47 - jw * 0.55 - br,
                                  0.5 - jw * 0.55 - br,
                                  0.47 - jw * 0.55 - br);
                    }
                    vec3 shifted;
                    float brick = proc3ImperfectBlock(l, hb, br, c.hash, c.hash2,
                                                      jw, erosion, shifted);
                    brick += max(proc3Wave1(q, max(2.0, rows * 0.6), seed + 37.0),
                                 0.0) * erosion * 0.10;
                    f.sdSolid = brick;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                    f.secondaryMix = clamp(0.30 + 0.55 * c.hash +
                                           0.12 * f.macro, 0.0, 1.0);
                    f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                         c.edge), 0.0, 1.0);
                    f.bump = max(0.0, c.hash2 - 0.72) * 0.8;
#endif
                }
            }
        }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        if (f.jointMask < 0.0)
            f.jointMask = clamp(smoothstep(-0.02, 0.06, f.sdSolid), 0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_MASONRY_GLSL
