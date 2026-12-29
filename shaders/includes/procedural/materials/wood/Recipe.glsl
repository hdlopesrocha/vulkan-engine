#ifndef PROC3_RECIPE_WOOD_GLSL
#define PROC3_RECIPE_WOOD_GLSL
// Wood / roots recipe builder.
// recipeA=(mode 0 planks/1 raw grain/2 hex tiles/3 roots, bodyAmp, aspectBias, verticalFlag)
// recipeB=(fiberAmp, knotThreshold, knotScale, extraBias)
// recipeC=(accentBias, bumpScale, secondaryBias, jointBias)
// recipeD=(extraAmp, extraFreq, surfaceBias, styleContrast)
#include "../../../botanical/BotanicalWood.glsl"
void proc3BuildWood(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                    float seed, float rows, float aspect, float jw,
                    float bevel, float erosion, float erg,
                    vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int mode = int(A.x + 0.5);
    if (mode == 1) { // raw continuous grain
        float cellY = max(1.0, rows);
        float cellX = max(1.0, floor(cellY * max(aspect, 0.02) + 0.5));
        float cellZ = max(1.0, floor(cellY * 0.5 + 0.5));
        vec3 ff = vec3(max(2.0, cellX), max(2.0, cellY * 0.5),
                       max(2.0, cellZ));
        float fiber = proc3Wave(q, ff, seed + 23.0);
        float ring = sin((q.x * p.extraA.y + f.macro * 0.8 +
                          fiber * 0.5) * 6.2831853);
        f.sdSolid = -(ring * 0.22 + fiber * 0.28 + 0.08) +
                    D.x * proc3Wave1(wq, max(2.0, rows * D.y), seed + 29.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        Proc3Cell c = proc3Cell(wq, vec3(max(2.0, rows * 0.5)), 0, seed + 21.0);
        f.cellHash = c.hash;
        f.strata = clamp(0.5 + 0.5 * ring, 0.0, 1.0);
        f.secondaryMix = clamp(0.35 + 0.45 * (0.5 + 0.5 * ring) +
                               0.20 * fiber, 0.0, 1.0);
        f.bump = 0.0;
        if (c.hash2 > B.y) {
            float knot = procSdTorus(vec3(c.local.x, c.local.z, c.local.y),
                                     vec2(0.22, 0.06)) * 2.2;
            f.bump = max(f.bump, clamp(-knot, 0.0, 1.0) * 0.25);
        }
#endif
    } else if (mode == 3) { // weathered roots
        float cellY = max(1.0, rows);
        float cellX = max(1.0, floor(cellY * max(aspect, 0.02) + 0.5));
        float cellZ = max(1.0, floor(cellY * 0.5 + 0.5));
        vec3 ff = vec3(max(2.0, cellX), max(2.0, cellY * 0.5),
                       max(2.0, cellZ));
        float twist = proc3Wave(wq, ff, seed + 23.0);
        float root = proc3Wave1(wq, max(2.0, rows * 1.4), seed + 25.0);
        float ring = sin((q.x * p.extraA.y + twist * 1.5 +
                          f.macro * 0.7) * 6.2831853);
        f.sdSolid = -(ring * 0.16 + root * D.x + twist * 0.12 + 0.08);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = clamp(0.5 + 0.5 * root, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * ring, 0.0, 1.0);
        f.secondaryMix = clamp(0.35 + 0.40 * (0.5 + 0.5 * root) +
                               0.20 * twist, 0.0, 1.0);
        f.bump = max(0.0, root) * 0.15;
#endif
    } else if (mode == 2) { // hex tiles
        float cc = max(2.0, floor(rows * 0.55 + 0.5));
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 21.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        float hex = procSdHexPrism(vec3(c.local.x, c.local.z, c.local.y),
                                   vec2(0.44 - jw * 0.4, 0.5 - jw * 0.5)) * 2.0;
        float grain = proc3Wave1(wq, max(2.0, rows * B.w), seed + 29.0);
        f.sdSolid = hex + grain * B.x + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.35 + 0.45 * c.hash + 0.15 * grain, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.25, jw * 0.6, c.edge), 0.0, 1.0);
#endif
    } else {
        float cellY = max(1.0, rows);
        float cellX = max(1.0, floor(cellY * max(aspect, 0.02) + 0.5));
        float cellZ = max(1.0, floor(cellY * 0.5 + 0.5));
        if (A.w > 0.5) { float t = cellX; cellX = cellY; cellY = t; }
        Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), 0, seed + 19.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
#endif
        vec3 local = c.local;
        float br = clamp(bevel, 0.01, 0.10);
        vec3 hb = vec3(0.5 - jw * 0.7 - br, 0.5 - jw * 0.55 - br,
                       0.5 - jw * 0.75 - br);
        float plank = procSdRoundBox(local, hb, br) * 2.0;
        vec3 ff = vec3(max(2.0, floor(p.extraA.y * 0.5 + 0.5)),
                       max(2.0, floor(cellY * 0.5)),
                       max(2.0, floor(cellZ)));
        float fiber = proc3Wave(vec3(local.x * 2.0, c.cell.y, c.cell.z),
                                vec3(2.0, ff.y, ff.z), seed + 29.0);
        plank += fiber * B.x;
        plank += D.x * proc3Wave1(wq, max(2.0, rows * D.y), seed + 31.0);
        float knot = 1.0;
        if (c.hash2 > B.y) {
            float r = (0.10 + 0.07 * c.hash) * B.z;
            vec3 off = vec3(0.14 * (c.hash - 0.5), 0.0, 0.10);
            knot = procSdEllipsoid(local - off, vec3(r * 1.5, r, r)) * 2.2;
            plank = min(plank, knot - 0.02);
        }
        f.sdSolid = plank + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.24 + 0.46 * c.hash +
                               0.18 * fiber + 0.12 * f.macro, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * fiber, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95, c.edge), 0.0, 1.0);
        if (c.hash2 > B.y)
            f.bump = max(f.bump, clamp(-knot, 0.0, 1.0) * 0.22);
#endif
    }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.accentBias += C.x;
    f.bump *= C.y;
    f.secondaryMix = clamp(f.secondaryMix + C.z, 0.0, 1.0);
    if (f.jointMask < 0.0) f.jointMask = 0.0;
    f.jointMask = clamp(f.jointMask * C.w, 0.0, 1.0);
    f.materialStyle = vec4(D.z, C.w * 0.4, 0.0, D.w);
#endif
    botanicalWoodSpecies(p, q, wq, seed, f);
}
#endif
