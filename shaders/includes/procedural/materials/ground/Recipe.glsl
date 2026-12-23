#ifndef PROC3_RECIPE_GROUND_GLSL
#define PROC3_RECIPE_GROUND_GLSL

// Ground / soil / snow / ice / organic-debris / root recipe builder.
// recipeA=(mode, bodyAmp, fissureAmp, stoneTrigger)
// recipeB=(stoneScale, extraAmp1, extraFreq1, extraAmp2)
// recipeC=(extraFreq2, crackMul, accentBias, bumpScale)
// recipeD=(secondaryBias, jointBias, surfaceBias, styleContrast)
void proc3BuildGround(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                      float seed, float rows, float aspect, float jw,
                      float bevel, float erosion, float erg,
                      vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int mode = int(A.x + 0.5);
    const float cells = max(2.0, rows * 0.75);
    const float macroF = max(2.0, floor(p.extraA.x * 1.5 + 0.5));
    const float detailF = max(2.0, floor(p.shapeB.x + 0.5));
    const float grainF = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
    Proc3Cell c = proc3Cell(wq, vec3(cells), 0, seed + 5.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.cellHash = c.hash;
#endif
    const float body = proc3Wave1(wq, max(2.0, rows * 0.7), seed + 21.0);
    float soil = -(body * A.y + 0.08) + f.macro * erg;
    const float fissure = 1.0 - smoothstep(0.0, jw * 0.45 + 0.012, c.edge);
    if (mode == 0) {
        soil += fissure * A.z * C.y + f.macro * erg * 0.35;
        soil += B.y * proc3Wave1(wq, max(2.0, rows * B.z), seed + 25.0);
        soil += B.w * proc3Wave1(wq, max(2.0, rows * C.x), seed + 27.0);
        const float trigger = clamp(A.w, 0.0, 1.0);
        vec3 off = vec3((c.hash - 0.5) * 0.22, (c.hash2 - 0.5) * 0.18,
                        (fract(c.hash * 7.3) - 0.5) * 0.22);
        vec3 pr = vec3(0.22 + 0.20 * c.hash,
                       0.75 * (0.22 + 0.20 * c.hash),
                       0.74 + 0.20 * c.hash2) * B.x;
        float stone = procSdEllipsoid(c.local - off, pr) * 2.2;
        if (c.hash2 > trigger) {
            f.sdSolid = min(soil, stone - 0.03);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(0.05, -0.035, stone);
            f.bump = max(clamp(-stone * 0.4, 0.0, 1.0) * 0.30, 0.0);
#endif
        } else {
            f.sdSolid = soil;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.30 + 0.42 * c.hash +
                                   0.18 * f.macro, 0.0, 1.0);
            f.bump = max(0.0, -soil) * 0.12;
#endif
        }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
        f.jointMask = clamp(max(fissure * 0.75,
                                smoothstep(-0.02, 0.05, f.sdSolid) * 0.5),
                            0.0, 1.0);
#endif
    } else if (mode == 1) {
        // Snow drift crust.
        float drift = proc3Wave1(wq, max(2.0, rows * 1.4), seed + 23.0);
        float extra = proc3Wave(wq,
            vec3(max(2.0, rows * B.z), max(2.0, rows * 0.5),
                 max(2.0, rows * C.x)), seed + 29.0);
        f.sdSolid = -(body * A.y + drift * B.y + extra * B.w + 0.08) +
                    f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.5 + 0.5 * drift + 0.25 * c.hash, 0.0, 1.0);
        f.bump = max(0.0, drift) * 0.15;
        f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
#endif
    } else if (mode == 2) {
        // Leaf litter: flattened leaf cards over soil.
        vec3 off = vec3((c.hash - 0.5) * 0.22, (c.hash2 - 0.5) * 0.18,
                        (fract(c.hash * 7.3) - 0.5) * 0.22);
        float ang = c.hash * 6.2831853;
        vec2 lr = vec2(cos(ang) * c.local.x - sin(ang) * c.local.y,
                       sin(ang) * c.local.x + cos(ang) * c.local.y);
        vec3 lp = vec3(lr, c.local.z) - off * vec3(0.8, 1.0, 1.0);
        float card = procSdEllipsoid(lp,
            vec3((0.30 + 0.10 * c.hash) * B.x,
                 (0.055 + 0.03 * c.hash2) * B.x,
                 (0.18 + 0.08 * c.hash) * B.x)) * 2.2;
        f.sdSolid = (c.hash2 > A.w) ? min(soil, card - 0.02) : soil;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = (c.hash2 > A.w)
            ? smoothstep(0.05, -0.04, card)
            : clamp(0.35 + 0.35 * f.macro, 0.0, 1.0);
        f.bump = max(clamp(-card * 0.4, 0.0, 1.0) * 0.35, 0.0);
        f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
        f.jointMask = clamp(fissure * 0.75, 0.0, 1.0);
#endif
    } else if (mode == 3) {
        // Organic debris: leaf cards + protruding twigs.
        vec3 off = vec3((c.hash - 0.5) * 0.20, (c.hash2 - 0.5) * 0.16,
                        (fract(c.hash * 7.3) - 0.5) * 0.20);
        float ang = c.hash * 6.2831853;
        vec2 lr = vec2(cos(ang) * c.local.x - sin(ang) * c.local.y,
                       sin(ang) * c.local.x + cos(ang) * c.local.y);
        vec3 lp = vec3(lr, c.local.z) - off;
        float card = procSdEllipsoid(lp,
            vec3(0.30 + 0.09 * c.hash, 0.045 + 0.025 * c.hash2,
                 0.16 + 0.08 * c.hash)) * 2.2;
        vec3 ta = vec3(-0.36 * (c.hash - 0.5), 0.07 * (c.hash2 - 0.5), -0.24);
        vec3 tb = vec3(0.36 * (c.hash2 - 0.5), 0.05, 0.26);
        float twig = procSdCapsule(c.local, ta, tb,
                                   0.022 + 0.016 * c.hash) * 2.2;
        float debris = (c.hash2 > 0.34) ? card : twig;
        f.sdSolid = procOpSmoothUnion(soil, debris - 0.02, 0.025);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = (c.hash2 > 0.34)
            ? smoothstep(0.05, -0.04, card)
            : clamp(0.35 + 0.35 * c.hash, 0.0, 1.0);
        f.bump = max(clamp(-min(card, twig) * 0.4, 0.0, 1.0) * 0.30, 0.0);
        f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
        f.jointMask = clamp(fissure * 0.60, 0.0, 1.0);
#endif
    } else if (mode == 4) {
        // Roots: smooth-unioned capsule root network.
        soil += proc3Wave1(wq, max(2.0, rows * 1.3), seed + 25.0) * 0.10;
        vec3 ra = vec3(-0.42, -0.30 + 0.22 * (c.hash - 0.5),
                       -0.25 + 0.40 * (c.hash2 - 0.5));
        vec3 rb = vec3(0.10 + 0.20 * (c.hash - 0.5), 0.12,
                       0.25 + 0.10 * (c.hash2 - 0.5));
        float root = procSdCapsule(c.local, ra, rb,
                                   0.055 + 0.050 * c.hash) * 2.2;
        vec3 rc = vec3(0.05, -0.48, 0.10);
        vec3 rd = vec3(0.32 * (c.hash2 - 0.5), 0.34,
                       -0.30 * (c.hash - 0.5));
        float branch = procSdCapsule(c.local, rc, rd,
                                     0.035 + 0.030 * c.hash2) * 2.2;
        float roots = procOpSmoothUnion(root, branch, 0.03);
        f.sdSolid = procOpSmoothUnion(soil, roots - 0.02, 0.04);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = smoothstep(0.05, -0.03, roots);
        f.bump = max(clamp(-roots * 0.4, 0.0, 1.0) * 0.32, 0.0);
        f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
        f.jointMask = clamp(fissure * 0.65, 0.0, 1.0);
#endif
    } else {
        // Ice (mode 5) and frozen ice (mode 6): continuous analytic field.
        float drift = proc3Wave1(wq, max(2.0, rows * 0.8), seed + 23.0);
        float fine = proc3Wave(wq,
            vec3(max(2.0, rows * 0.5), max(2.0, rows * 0.25),
                 max(2.0, rows * 0.4)), seed + 25.0);
        float fracture = proc3Wave(wq,
            vec3(max(2.0, rows * 1.2), max(2.0, rows * 0.5),
                 max(2.0, rows * 1.1)), seed + 27.0);
        float cracks = smoothstep(0.12, 0.015, abs(fracture));
        float ice = -(drift * A.y + fine * 0.10 + 0.10) +
                    cracks * A.z + f.macro * erg * 0.3;
        if (mode == 6) {
            float bub = proc3Wave(q,
                vec3(max(2.0, rows * 1.6), max(2.0, rows * 0.8),
                     max(2.0, rows * 1.4)), seed + 29.0);
            float cavities = smoothstep(0.42, 0.65, bub);
            ice = max(ice, cavities * 0.10 - 0.02);
        }
        f.sdSolid = ice;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.5 + 0.35 * drift + 0.15 * fine, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * fine, 0.0, 1.0);
        f.jointMask = clamp(cracks * 0.7, 0.0, 1.0);
        f.bump = max(0.0, drift) * 0.12;
#endif
    }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.accentBias += C.z;
    f.bump *= C.w;
    f.secondaryMix = clamp(f.secondaryMix + D.x, 0.0, 1.0);
    f.jointMask = clamp(f.jointMask * clamp(D.y, 0.0, 1.5) +
                        f.gapEstimate * 0.15 * D.y, 0.0, 1.0);
    f.materialStyle = vec4(D.z, D.y * 0.5, mode >= 5 ? 0.12 : 0.0, D.w);
#endif
}
#endif
