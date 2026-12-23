#ifndef PROC3_RECIPE_ROCK_GLSL
#define PROC3_RECIPE_ROCK_GLSL
// Rock recipe builder.
// recipeA=(mode, bodyAmp, strataAmp, crackMul)
// recipeB=(chunkThreshold, chunkScale, veinStrength, erosionScale)
// recipeC=(accentBias, bumpScale, secondaryBias, jointBias)
// recipeD=(extraFreq, extraAmp, surfaceBias, styleContrast)
void proc3BuildRock(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                    float seed, float rows, float aspect, float jw,
                    float bevel, float erosion, float erg,
                    vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int mode = int(A.x + 0.5);
    float layers = sin((wq.y * max(2.0, floor(p.shapeD.x + 0.5)) +
                        f.macro * 0.35) * 6.2831853);
    float body = proc3Wave1(wq, max(2.0, rows * 0.7), seed + 27.0);
    float base = -(body * A.y + layers * A.z + 0.10) + f.macro * erg;
    float cells = max(1.5, rows * 0.55);
    Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 9.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.cellHash = c.hash;
#endif
    float crackW = jw * 0.45 + 0.02;
    float gap = 1.0 - smoothstep(0.0, crackW, c.edge);
    base += gap * (0.16 + 0.26 * clamp(p.shapeA.w, 0.0, 1.5)) *
            max(A.w, 0.0);
    if (mode >= 4) { // weathered / eroded: smooth wave modulation
        float sw = proc3Wave1(wq, max(2.0, rows * D.x), seed + 31.0);
        base += sw * D.y * (B.w - 0.5);
    }
    if (mode == 1 || B.z > 0.01) { // marble veins
        float phase = (wq.x * cells * 1.20 + wq.y * 0.42 +
                       wq.z * cells * 0.80 + f.macro * 0.95) * 6.2831853;
        float vein = abs(sin(phase));
        float line = smoothstep(0.24, 0.02, vein);
        base += (line * 0.10 - vein * 0.035) * max(B.z, 0.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.motif = max(f.motif, clamp(line * B.z, 0.0, 1.0));
#endif
    }
    base += D.y * proc3Wave(wq,
        vec3(max(2.0, rows * D.x), max(2.0, rows * 0.6),
             max(2.0, rows * D.x)), seed + 33.0) * D.z;
    const float threshold = (mode == 2) ? 0.12 : clamp(B.x, 0.0, 0.95);
    if (c.hash2 > threshold) {
        bool pebble = mode == 2;
        float r = pebble ? (0.15 + 0.12 * c.hash) : (0.24 + 0.18 * c.hash);
        vec3 off = vec3(0.08 * (c.hash - 0.5), 0.10 * (c.hash2 - 0.5),
                        0.08 * (fract(c.hash * 5.3) - 0.5));
        float chunk = ((!pebble && c.hash > 0.76)
            ? procSdRoundBox(c.local - off, vec3(r * 0.62),
                             max(0.03, r * 0.22))
            : procSdEllipsoid(c.local - off,
                              vec3(r, r * 0.78, r * 0.90))) *
            (pebble ? B.y * 0.5 : B.y * 0.5 + 1.0);
        f.sdSolid = min(base, chunk - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = smoothstep(0.05, -0.03, chunk);
        f.bump = max(clamp(-chunk * 0.4, 0.0, 1.0) * 0.24, 0.0);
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
                            gap * (0.55 + 0.35 * p.shapeA.w) * C.w), 0.0, 1.0);
    f.accentBias += C.x;
    f.bump *= C.y;
    f.secondaryMix = clamp(f.secondaryMix + C.z, 0.0, 1.0);
    f.materialStyle = vec4(D.z, C.w * 0.4, mode == 1 ? 0.05 : 0.0, D.w);
#endif
}
#endif
