#ifndef PROC3_MATERIAL_ROCK_GLSL
#define PROC3_MATERIAL_ROCK_GLSL

// Material family Rock dispatcher. Shared setup lives here; each subtype
// recipe lives in its own Proc3MaterialRock_<Subtype>.glsl file and is
// scope-included into this branch (zero call/context overhead).
// ── Rock (strata body + chunks + fractures) ────
        float layers = sin((wq.y * max(2.0, floor(p.shapeD.x + 0.5)) +
                            f.macro * 0.35) * 6.2831853);
        float body = proc3Wave1(wq, max(2.0, rows * 0.7), seed + 27.0);
        float base = -(body * 0.55 + layers * 0.12 + 0.10) + f.macro * erg;
        float cells = max(1.5, rows * 0.55);
        Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 9.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float crackW = jw * 0.45 + 0.02;
        float gap = 1.0 - smoothstep(0.0, crackW, c.edge);
        base += gap * (0.16 + 0.26 * clamp(p.shapeA.w, 0.0, 1.5));
#include "Proc3MaterialRock_Stratified_Rock.glsl"
#include "Proc3MaterialRock_Granite.glsl"
#include "Proc3MaterialRock_Basalt_Columns.glsl"
#include "Proc3MaterialRock_Layered_Sandstone.glsl"
#include "Proc3MaterialRock_Slate.glsl"
#include "Proc3MaterialRock_Pitted_Limestone.glsl"
#include "Proc3MaterialRock_Canyon_Strata.glsl"
#include "Proc3MaterialRock_Mossy_Rock.glsl"
#include "Proc3MaterialRock_Wet_Rock.glsl"
#include "Proc3MaterialRock_Chipped_Boulder.glsl"
        if (c.hash2 > 0.42) { // embedded mineral chunk / chipped boulder
            float r = 0.24 + 0.18 * c.hash;
            vec3 off = vec3(0.08 * (c.hash - 0.5), 0.10 * (c.hash2 - 0.5),
                            0.08 * (fract(c.hash * 5.3) - 0.5));
            float chunk = (c.hash > 0.76
                ? procSdRoundBox(c.local - off, vec3(r * 0.62),
                                 max(0.03, r * 0.22))
                : procSdEllipsoid(c.local - off,
                                  vec3(r, r * 0.78, r * 0.90))) * 2.0;
            f.sdSolid = min(base, chunk - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(0.05, -0.03, chunk);
            f.bump = max(f.bump, clamp(-chunk * 0.4, 0.0, 1.0) * 0.24);
#endif
        } else {
            f.sdSolid = base;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.45 + 0.35 * (0.5 + 0.5 * layers) +
                                   0.15 * c.hash, 0.0, 1.0);
#endif
        }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.strata = clamp(0.5 + 0.5 * layers, 0.0, 1.0);
        f.jointMask = clamp(max(smoothstep(-0.02, 0.05, f.sdSolid) * 0.6,
                                gap * (0.55 + 0.35 * p.shapeA.w)), 0.0, 1.0);
#endif
        if (sub == 7) f.accentBias = PROC3_ROCK_MOSSY_ROCK_ACCENT_BIAS;
        if (sub == 8) f.accentBias = PROC3_ROCK_WET_ROCK_ACCENT_BIAS;

#endif // PROC3_MATERIAL_ROCK_GLSL
