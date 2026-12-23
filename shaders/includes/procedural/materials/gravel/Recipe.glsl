#ifndef PROC3_RECIPE_GRAVEL_GLSL
#define PROC3_RECIPE_GRAVEL_GLSL
// Gravel recipe builder.
// recipeA=(pebbleRadius, flattenX, flattenY, flattenZ)
// recipeB=(angularity, pebRadiusB, pebFlatten, pebScale)
// recipeC=(accentBias, bumpScale, secondaryBias, jointBias)
// recipeD=(extraFreq, extraAmp, surfaceBias, styleContrast)
void proc3BuildGravel(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                      float seed, float rows, float aspect, float jw,
                      float bevel, float erosion, float erg,
                      vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    float cells = max(2.0, rows);
    vec3 cnt = vec3(cells * max(1.0, aspect * 0.7), cells, cells);
    float angular = clamp(B.x, 0.0, 1.0);
    ProcPebbleField pf = procRepeatedPebble3(
        wq, cnt, A.x, 0.28, 0.24, A.yzw, angular, 0.22,
        seed + 15.0, int(p.qualityParams.w + 0.5));
    float pebA = pf.sd * B.w;
    pebA += D.y * proc3Wave1(wq, max(2.0, cells * D.x), seed + 19.0);
    Proc3Cell c2 = proc3Cell(wq + vec3(0.37, 0.61, 0.19),
                             cnt * 1.35, 0, seed + 17.0);
    vec3 cb = (vec3(c2.hash, c2.hash2, fract(c2.hash * 5.1 + c2.hash2)) -
               0.5) * 0.22;
    float rB = (0.18 + 0.09 * c2.hash2) * B.y;
    float pebB = procSdEllipsoid(c2.local - cb,
                    vec3(rB, rB * B.z, rB * 0.86)) * 2.2;
    f.sdSolid = procOpSmoothUnion(pebA, pebB, 0.025) + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.secondaryMix = clamp(smoothstep(0.05, -0.03, pebB - pebA) * 0.55 +
                           C.z, 0.0, 1.0);
    f.cellHash = (pebB < pebA) ? c2.hash : pf.hash;
    f.bump = max(clamp(-f.sdSolid * 0.35, 0.0, 1.0) * 0.30 * C.y, 0.0);
    f.strata = clamp(0.5 + 0.5 * c2.hash, 0.0, 1.0);
    f.accentBias += C.x;
    f.jointMask = clamp(smoothstep(0.02, 0.14, f.sdSolid) * C.w, 0.0, 1.0);
    f.materialStyle = vec4(D.z, C.w * 0.4, 0.0, D.w);
#endif
}
#endif
