#ifndef PROC3_RECIPE_SAND_GLSL
#define PROC3_RECIPE_SAND_GLSL
// Sand / sediment recipe builder.
// recipeA=(mode, rippleAmp, bodyAmp, pebbleThreshold)
// recipeB=(extraAmp, extraFreqMult, pebbleScale, grainAmp)
// recipeC=(accentBias, bumpScale, secondaryBias, jointBias)
// recipeD=(extraFreq, extraAmp, surfaceBias, styleContrast)
void proc3BuildSand(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                    float seed, float rows, float aspect, float jw,
                    float bevel, float erosion, float erg,
                    vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int mode = int(A.x + 0.5);
    const float cells = max(2.0, rows);
    float body = proc3Wave1(wq, max(2.0, rows * 0.5), seed + 29.0);
    float phase = (wq.x * rows + wq.y * rows * 0.22 +
                   wq.z * rows * 0.41 + body * 0.55) * 6.2831853;
    float ripple = sin(phase);
    float bodySd = -(ripple * A.y + body * A.z + 0.08) + f.macro * erg;
    bodySd += D.y * proc3Wave(wq,
        vec3(max(2.0, rows * D.x), max(2.0, rows * 0.3),
             max(2.0, rows * 0.5)), seed + 35.0) * D.z;
    if (mode == 0) {
        f.sdSolid = bodySd +
            B.x * proc3Wave(wq,
                vec3(max(2.0, rows * B.y), 2.0,
                     max(2.0, rows * B.y * 0.6)), seed + 37.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = clamp(0.5 + 0.5 * ripple, 0.0, 1.0);
        f.secondaryMix = clamp(0.5 + 0.42 * ripple + 0.20 * f.macro +
                               C.z, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * ripple, 0.0, 1.0);
        f.bump = max(0.0, -bodySd) * 0.12 * C.y;
#endif
    } else {
        float cc = max(2.0, cells * 1.7);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 11.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        if (c.hash2 > A.w) {
            float r = (0.15 + 0.13 * c.hash) * B.z;
            vec3 off = vec3(0.05 * (c.hash - 0.5), 0.04,
                            0.05 * (c.hash2 - 0.5));
            float peb = procSdEllipsoid(c.local - off,
                          vec3(r, r * 0.58, r * 0.85)) * 2.4;
            f.sdSolid = min(bodySd, peb - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(0.05, -0.03, peb);
            f.bump = max(clamp(-peb * 0.4, 0.0, 1.0) * 0.30, 0.0);
#endif
        } else {
            f.sdSolid = bodySd;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.5 + 0.35 * ripple +
                                   0.20 * f.macro, 0.0, 1.0);
#endif
        }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.strata = clamp(0.5 + 0.5 * ripple, 0.0, 1.0);
#endif
    }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.accentBias += C.x;
    f.bump *= C.y;
    f.secondaryMix = clamp(f.secondaryMix + C.z, 0.0, 1.0);
    f.jointMask = clamp(f.jointMask * C.w, 0.0, 1.0);
    f.materialStyle = vec4(D.z, C.w * 0.4, 0.0, D.w);
#endif
}
#endif
