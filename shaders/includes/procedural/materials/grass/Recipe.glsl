#ifndef PROC3_RECIPE_GRASS_GLSL
#define PROC3_RECIPE_GRASS_GLSL
// Grass recipe builder.
// recipeA=(mode, bladeHeight, bladeRadius, bladeLean)
// recipeB=(soilAmp, bladeScale, secondaryBias, jointBias)
// recipeC=(accentBias, bumpScale, surfaceBias, styleContrast)
// recipeD=(extraFreq, extraAmp, rootRadius, rootScale)
void proc3BuildGrass(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                     float seed, float rows, float aspect, float jw,
                     float bevel, float erosion, float erg,
                     vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int mode = int(A.x + 0.5);
    const float cells = max(2.0, rows);
    Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 7.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.cellHash = c.hash;
#endif
    float soil = -(proc3Wave1(wq, max(2.0, rows * 0.5), seed + 23.0) *
                   B.x + 0.10) + f.macro * erg * 0.3;
    soil += D.y * proc3Wave1(wq, max(2.0, rows * D.x), seed + 25.0);
    float bh = A.y;
    float br = A.z;
    float lean = A.w;
    vec3 root1 = vec3((c.hash - 0.5) * 0.34, -0.48,
                      (c.hash2 - 0.5) * 0.34);
    vec3 lean1 = vec3((c.hash - 0.5) * lean, 0.0,
                      (c.hash2 - 0.5) * lean);
    float blade1 = procSdCurvedBlade(c.local, root1, lean1,
                                     bh + 0.18 * c.hash,
                                     br + 0.015 * c.hash2, 0.22) * B.y;
    vec3 root2 = vec3((c.hash2 - 0.5) * 0.46, -0.48,
                      (c.hash - 0.5) * 0.42);
    vec3 lean2 = vec3(0.15 + 0.35 * (c.hash2 - 0.5), 0.0,
                      -0.10 + 0.35 * (c.hash - 0.5));
    float blade2 = procSdCurvedBlade(c.local, root2, lean2,
                                     bh * 0.86 + 0.14 * c.hash2,
                                     br * 0.85, 0.20) * B.y;
    float blade = procOpSmoothUnion(blade1, blade2, 0.03) -
                  0.014 * erosion;
    float tuft = procOpSmoothUnion(soil, blade, 0.04);
    if (mode == 2) {
        vec3 ra = vec3(-0.40, -0.34, 0.10 * (c.hash - 0.5));
        vec3 rb = vec3(0.24 * (c.hash - 0.5), 0.10, 0.30);
        float root = procSdCapsule(c.local, ra, rb,
                                   (0.045 + 0.035 * c.hash) * (0.5 + 5.0 * D.z)) * D.w;
        tuft = procOpSmoothUnion(tuft, root - 0.02, 0.03);
    }
    f.sdSolid = tuft;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.secondaryMix = clamp(smoothstep(0.03, -0.03, blade1 - blade2) *
                           (0.45 + 0.55 * c.hash2) +
                           0.22 * (0.5 + 0.5 * c.local.y) + B.z, 0.0, 1.0);
    f.jointMask = clamp(smoothstep(-0.02, 0.12, blade) * B.w, 0.0, 1.0);
    f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
    f.bump = max(0.0, c.local.y) * 0.18 * C.y;
    f.accentBias += C.x;
    f.materialStyle = vec4(C.z, B.w * 0.4, mode == 1 ? 0.05 : 0.0, C.w);
#endif
}
#endif
