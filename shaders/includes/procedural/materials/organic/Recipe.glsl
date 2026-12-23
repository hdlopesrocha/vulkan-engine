#ifndef PROC3_RECIPE_ORGANIC_GLSL
#define PROC3_RECIPE_ORGANIC_GLSL
// Organic / crystal / abstract recipe builder.
// recipeA=(mode 0 swirl,1 cellular,2 flesh,3 lava,4 crystal,5 marble,6 plaid,7 rings; bodyAmp, detailAmp, extra)
// recipeB=(r0, r1, density, phaseBias)
// recipeC=(accentBias, bumpScale, secondaryBias, jointBias)
// recipeD=(extraAmp, extraFreq, surfaceBias, styleContrast)
void proc3BuildOrganic(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                       float seed, float rows, float aspect, float jw,
                       float bevel, float erosion, float erg,
                       vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int mode = int(A.x + 0.5);
    const float cells = max(1.0, rows);
    const float k = max(2.0, cells);
    const float extra = D.x * proc3Wave1(wq, max(2.0, cells * D.y),
                                         seed + 63.0);
    if (mode == 0) { // swirl gyroid
        vec3 g = wq * k * 6.2831853;
        float m = sin(g.x) * cos(g.y) + sin(g.y) * cos(g.z) +
                  sin(g.z) * cos(g.x);
        float band = m + 0.45 * f.macro;
        f.sdSolid = (abs(band) - A.y) * 0.22 - A.z * 0.015 + extra;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.strata = clamp(0.5 + 0.5 * band, 0.0, 1.0);
        f.secondaryMix = clamp(0.45 + 0.45 * sin(g.x * 2.0 + g.z) +
                               0.15 * f.macro, 0.0, 1.0);
        f.motif = clamp(smoothstep(0.22, 0.05, abs(band)) * 0.6, 0.0, 1.0);
        f.bump = clamp(-f.sdSolid * 2.0, 0.0, 1.0) * 0.20;
#endif
    } else if (mode == 1) { // cellular blobs with carved pits
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 49.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float r = A.y + A.z * c.hash;
        float blob = procSdEllipsoid(c.local, vec3(r, r * 0.86, r)) * 2.0;
        float core = procSdEllipsoid(c.local, vec3(r * 0.52, r * 0.45,
                                                   r * 0.52)) * 2.2;
        f.sdSolid = max(blob, -core) + f.macro * 0.10 + extra;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = smoothstep(-0.04, 0.02, core);
        f.motif = smoothstep(0.49, 0.51, c.hash);
        f.jointMask = clamp(max(smoothstep(-0.02, 0.06, blob) * 0.7,
                                smoothstep(0.02, -0.04, core) * 0.5), 0.0, 1.0);
        f.bump = clamp(-blob * 0.3, 0.0, 1.0) * 0.2;
#endif
    } else if (mode == 2) { // flesh blobs + veins
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 49.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float r = A.y + A.z * c.hash;
        float blob = procSdEllipsoid(c.local, vec3(r, r * 0.85, r)) * 2.0;
        f.sdSolid = blob + f.macro * 0.10 + extra;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        float veins = proc3Wave1(wq, max(2.0, cells * 2.0), seed + 51.0);
        f.secondaryMix = clamp(0.35 + 0.45 * veins + 0.2 * c.hash, 0.0, 1.0);
        f.motif = clamp(smoothstep(0.24, 0.10, abs(veins)) * 0.55, 0.0, 1.0);
        f.jointMask = clamp(smoothstep(-0.02, 0.06, blob) * 0.6, 0.0, 1.0);
        f.bump = max(veins, 0.0) * 0.15;
#endif
    } else if (mode == 3) { // lava crust plates
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 51.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float br = clamp(bevel + 0.02, 0.01, 0.12);
        float plate = procSdRoundBox(c.local,
                                     vec3(0.5 - jw * 0.55 - br), br) * 2.0;
        plate += f.macro * 0.10 +
                 proc3Wave1(wq, cc * 1.5, seed + 53.0) * 0.05 + extra;
        f.sdSolid = plate;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.3 + 0.45 * c.hash + 0.15 * f.macro, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95, c.edge),
                            0.0, 1.0);
        f.motif = clamp(smoothstep(0.10, 0.02, abs(plate)) * 0.35, 0.0, 1.0);
        f.bump = clamp(-plate * 0.3, 0.0, 1.0) * 0.25;
#endif
    } else if (mode == 4) { // crystal shards
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 55.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        vec3 local = c.local;
        float shard = procSdCrystal(local, A.y + A.z * c.hash,
                                    A.y + A.z * c.hash2,
                                    5 + int(floor(c.hash * 3.0)),
                                    0.18, c.hash * 7.0) * 2.2;
        vec3 d = abs(local) * vec3(1.0, 1.15, 0.85);
        float diag = (d.x + d.y + d.z) * 0.57735027 -
                     (A.y - 0.06 + 0.08 * c.hash2);
        f.sdSolid = shard + f.macro * erg * 0.4 + extra;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.3 + 0.45 * (0.5 + 0.5 * diag * 4.0) +
                               0.2 * c.hash, 0.0, 1.0);
        f.motif = clamp(smoothstep(0.03, -0.01, abs(diag)) * 0.6 +
                        smoothstep(0.04, -0.01, abs(shard)) * 0.4, 0.0, 1.0);
        f.jointMask = clamp(smoothstep(0.0, 0.08, shard) * 0.5, 0.0, 1.0);
        f.bump = clamp(-shard * 0.3, 0.0, 1.0) * 0.2;
#endif
    } else if (mode == 5) { // marble vein slab
        float vein = sin((wq.x * cells * 1.5 + wq.y * aspect * 2.0 +
                          wq.z * 0.7 + f.macro * 1.2) * 6.2831853);
        f.sdSolid = -(vein * A.y + f.macro * 0.08) + 0.04 + extra;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.motif = clamp(smoothstep(0.30, 0.06, abs(vein)), 0.0, 1.0);
        f.secondaryMix = clamp(0.5 + 0.35 * vein, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * vein, 0.0, 1.0);
#endif
    } else if (mode == 6) { // plaid woven bars
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 57.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        vec3 local = c.local;
        const float kk = 0.70710678;
        vec2 rot = vec2(local.x * kk - local.z * kk,
                        local.x * kk + local.z * kk);
        local.xz = rot;
        float barX = procSdRoundBox(local,
            vec3(0.5 - jw * 0.4, 0.16, 0.16), 0.05);
        float barY = procSdRoundBox(local,
            vec3(0.16, 0.5 - jw * 0.4, 0.16), 0.05);
        float barZ = procSdRoundBox(local,
            vec3(0.16, 0.16, 0.5 - jw * 0.4), 0.05);
        float woven = min(barX, min(barY, barZ));
        float rf = max(2.0, floor(p.shapeD.x + 0.5));
        float diamond = abs(local.x) + abs(local.z);
        float steps = abs(fract(diamond * rf) - 0.5);
        woven += (steps - 0.25) * 0.10 * clamp(p.shapeD.w, 0.0, 1.5) +
                 extra;
        f.sdSolid = woven * 2.2;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        float pick = step(0.5, fract((c.local.x + c.local.y) * cc));
        f.motif = clamp(pick * 0.65 + smoothstep(0.18, 0.02, steps) * 0.35,
                        0.0, 1.0);
        f.secondaryMix = clamp(0.35 + 0.45 * pick + 0.18 * c.hash, 0.0, 1.0);
        f.jointMask = clamp(max(smoothstep(0.02, 0.12, woven) * 0.7,
                                smoothstep(0.35, 0.5, steps) * 0.4), 0.0, 1.0);
#endif
    } else { // concentric rings
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 59.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float rad = length(c.local * vec3(1.0, 0.85, 1.0));
        float ringFreq = max(2.0, floor(p.shapeD.x + 0.5));
        float stepPhase = fract(rad * ringFreq + c.hash * 0.5);
        float ringSd = (abs(stepPhase - 0.5) - (0.18 + jw * 0.5)) *
                       (0.55 / ringFreq);
        float coreMask = 1.0 - smoothstep(0.02, 0.10, rad);
        f.sdSolid = max(ringSd + 0.06, -coreMask * 0.22) * 2.2 + extra;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = smoothstep(0.012, -0.004, stepPhase - 0.5);
        f.motif = smoothstep(0.03, 0.0, abs(stepPhase - 0.5));
        f.jointMask = clamp(smoothstep(0.015, 0.0, stepPhase) * 0.5 +
                            coreMask * 0.3, 0.0, 1.0);
        f.strata = stepPhase;
#endif
    }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.accentBias += C.x;
    f.bump *= C.y;
    if (f.secondaryMix < 0.0) f.secondaryMix = 0.0;
    f.secondaryMix = clamp(f.secondaryMix + C.z, 0.0, 1.0);
    if (f.jointMask < 0.0) f.jointMask = 0.0;
    f.jointMask = clamp(f.jointMask * C.w, 0.0, 1.0);
    f.materialStyle = vec4(D.z, C.w * 0.4, mode == 3 ? 0.15 : 0.0, D.w);
#endif
}
#endif
