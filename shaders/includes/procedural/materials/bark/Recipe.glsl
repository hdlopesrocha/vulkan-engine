#ifndef PROC3_RECIPE_BARK_GLSL
#define PROC3_RECIPE_BARK_GLSL
// Bark / roots recipe builder.
// recipeA=(mode 0 capsule ridges/1 smooth/2 pine plates, ridgeRadius, ridgeTaper, halfHeight)
// recipeB=(smoothPhase, forceInner, ridgeMask, innerThreshold)
// recipeC=(accentBias, bumpScale, secondaryBias, jointBias)
// recipeD=(extraAmp, extraFreq, surfaceBias, styleContrast)
#include "../../../botanical/BotanicalBark.glsl"
void proc3BuildBark(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                    float seed, float rows, float aspect, float jw,
                    float bevel, float erosion, float erg,
                    vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int mode = int(A.x + 0.5);
    const float cols = max(2.0, rows);
    const float rowsY = max(1.0, floor(rows * (mode == 2 ? 0.5 : 0.35) + 0.5));
    Proc3Cell c = proc3Cell(wq, vec3(cols, rowsY, cols), 0, seed + 23.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.cellHash = c.hash;
#endif
    if (mode == 1) {
        float ridge = proc3Wave(wq, vec3(cols, 2.0, cols), seed + 25.0);
        ridge += D.y * proc3Wave1(wq, max(2.0, rows * D.x), seed + 27.0);
        f.sdSolid = -(ridge * 0.20 + 0.14) + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.5 + 0.35 * ridge + 0.2 * c.hash, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * sin(wq.x * 6.2831853 * cols * 2.0),
                         0.0, 1.0);
        f.motif = clamp(smoothstep(0.02, -0.02, abs(c.local.y) - 0.06) *
                        step(0.72, c.hash), 0.0, 1.0);
        f.jointMask = clamp(smoothstep(-0.02, 0.06, f.sdSolid) * 0.5, 0.0, 1.0);
#endif
    } else {
        float r = (A.y + A.z * c.hash);
        vec3 center = c.local - vec3((c.hash - 0.5) * 0.12, 0.0,
                                     (c.hash2 - 0.5) * 0.12);
        float ridge = procSdVerticalCapsule(center, A.w, r) * 2.0;
        float inner = 1.0;
        if (B.y > 0.5 || c.hash2 > B.w) {
            vec3 center2 = center + vec3(0.10 * (c.hash - 0.5), 0.02,
                                         0.10 * (c.hash2 - 0.5));
            inner = procSdVerticalCapsule(center2, A.w * 0.9,
                                          r * 0.62) * 2.0;
            ridge = min(ridge, inner - 0.02);
        }
        if (mode == 2) ridge -= 0.05;
        float crack = 1.0 - smoothstep(0.0, jw * 0.6 + 0.02, c.edge);
        ridge += crack * (0.10 + 0.18 * clamp(p.shapeA.w, 0.0, 1.5));
        ridge += D.y * proc3Wave1(wq, max(2.0, rows * D.x), seed + 27.0);
        f.sdSolid = ridge + f.macro * erg * 0.6;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(max(smoothstep(0.05, -0.03, inner - ridge),
                                   0.28 + 0.40 * c.hash +
                                   0.15 * (0.5 + 0.5 * f.macro)), 0.0, 1.0);
        f.jointMask = clamp(max(crack * 0.85,
                                smoothstep(-0.02, 0.06, f.sdSolid) * 0.5),
                            0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * sin(wq.y * 6.2831853 * rowsY * 3.0),
                         0.0, 1.0);
        f.motif = clamp(smoothstep(0.015, -0.015,
            abs(c.local.y) - 0.045) * step(0.78, c.hash), 0.0, 1.0);
        f.bump = clamp(crack * 0.25, 0.0, 1.0);
#endif
    }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.accentBias += C.x;
    f.bump *= C.y;
    f.secondaryMix = clamp(f.secondaryMix + C.z, 0.0, 1.0);
    f.jointMask = clamp(f.jointMask * C.w, 0.0, 1.0);
    f.materialStyle = vec4(D.z, C.w * 0.4, 0.0, D.w);
#endif
    // Species-aware correction (cork plates, holm fissures, olive twist,
    // pine layered plates, strawberry peeling) reusing the recipe tuple.
    botanicalBarkSpecies(p, q, wq, seed, f);
}
#endif
