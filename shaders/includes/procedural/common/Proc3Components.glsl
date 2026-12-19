#ifndef PROC3_COMPONENTS_GLSL
#define PROC3_COMPONENTS_GLSL

#include "Proc3Math.glsl"

// Accent component: 3D wave threshold calibrated by the accent percentage and
// biased toward crevices. Returns both a binary-ish mask and a normalized
// signed field so the accent blobs participate in the geometric relief.
struct Proc3Accent {
    float mask;
    float sd;
};

Proc3Accent proc3BuildAccent(const ProceduralTextureParamsGpu p, vec3 q,
                             float sdSolid, float seed, float bias) {
    vec4 pct = proc3NormalizedPct(p);
    float target = clamp(pct.w * (0.45 + 0.9 * clamp(p.colorD.a, 0.0, 1.5)),
                         0.0, 1.0);
    float freq = max(2.0, floor(clamp(p.extraA.x * 2.0 + 2.0, 2.0, 8.0) + 0.5));
    float n = proc3Wave1(q, freq, seed + 91.0);
    // Wide crevice mask: the geometric accent SDF must remain Lipschitz; the
    // narrow shading joint mask below still controls colour bleed. The slope
    // of smoothstep(-0.12,0.23, .) is bounded by 1.5/0.35 = 4.286.
    float creviceMask = smoothstep(-0.12, 0.23, sdSolid);
    float creviceBias = (0.12 + 0.55 * clamp(p.shapeC.w, 0.0, 1.0) + bias) *
                        creviceMask;
    float threshold = 0.58 - 1.25 * sqrt(target);
    float val = n + creviceBias - threshold;
    Proc3Accent a;
    a.mask = 0.0;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    // The coverage mask is a shading-only output; the geometry-only field
    // still needs the signed height `sd` (and its zero set) from `val`.
    a.mask = clamp(smoothstep(-0.015, 0.075, val) *
                       smoothstep(0.0, 0.012, pct.w),
                   0.0, 1.0);
#endif
    a.sd = -val * 0.30;
    return a;
}

// Water component: wet profiles fill recessed joints/cracks and shallow
// depressions with a reflective water film. Geometry-only variants need the
// water SDF (negative in water) for real puddle CSG; the mask/film outputs are
// shading-only.
struct Proc3Water {
    float sd;
    float mask;
    float film;
};

Proc3Water proc3BuildWater(const ProceduralTextureParamsGpu p, vec3 q,
                           float sdSolid, float gapMask, float seed) {
    Proc3Water w;
    w.sd = 1.0;
    w.mask = 0.0;
    w.film = 0.0;
    float wet = clamp(p.surfaceA.w, 0.0, 1.0);
    if (wet <= 0.04) return w;
    int fam = int(p.header.y + 0.5);
    // Natural porous/ground materials hold standing puddles; glazed/metal/
    // crystal/organic surfaces only keep a thin wet film/sheen (no puddles).
    float porous = (fam <= 5 || fam == 8 || fam == 9) ? 1.0 : 0.0;
    float basin = proc3Wave1(q, max(2.0, floor(p.extraA.x + 0.5)), seed + 71.0) *
                      0.55 +
                  proc3Wave(q, vec3(3.0, 2.0, 2.0), seed + 73.0) * 0.45;
    float recess = clamp(0.55 + 0.55 * gapMask +
                             0.25 * smoothstep(-0.06, 0.10, sdSolid),
                         0.0, 1.0);
    float threshold = 0.66 - 0.60 * wet;
    float pool = smoothstep(threshold, threshold + 0.16,
                            basin * 0.72 + recess * 0.46 - 0.10);
    w.mask = clamp(pool * smoothstep(0.34, 0.80, wet) * porous, 0.0, 1.0);
    w.film = clamp(smoothstep(0.04, 0.55, wet) * (0.52 + 0.48 * recess),
                   0.0, 1.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    w.mask *= smoothstep(0.0, 0.08, 0.5 + 0.5 * basin);
#endif
    // Shallow filled gaps: sdSolid is negative inside solids and positive in
    // joints/gaps, so sdSolid - depth < 0 fills joints up to `depth`; the max
    // gate keeps water local to puddle basins (positive = no water).
    float depth = 0.045 + 0.11 * wet;
    w.sd = max(sdSolid - depth, 0.26 - w.mask * 0.64);
    return w;
}

#endif // PROC3_COMPONENTS_GLSL
