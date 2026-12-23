#ifndef PROC3_RECIPE_TILE_GLSL
#define PROC3_RECIPE_TILE_GLSL
// Tile / ceramic recipe builder.
// recipeA=(shapeKind 0 block/1 hex/2 barrel/3 octagon, motifKind, motifScale, motifBump)
// recipeB=(bodyAmp, detailAmp, extraAmp, bevelBias)
// recipeC=(accentBias, bumpScale, secondaryBias, jointBias)
// recipeD=(extraAmp2, extraFreq, surfaceBias, styleContrast)
void proc3BuildTile(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq,
                    float seed, float rows, float aspect, float jw,
                    float bevel, float erosion, float erg,
                    vec4 A, vec4 B, vec4 C, vec4 D, inout Proc3Fields f) {
    const int shapeKind = int(A.x + 0.5);
    const int motifKind = int(A.y + 0.5);
    float cellY = max(1.0, rows);
    float cellX = max(1.0, floor(cellY * max(aspect, 0.5) + 0.5));
    float cellZ = max(1.0, floor(cellY * 0.5 + 0.5));
    int bond = 1;
    if (shapeKind == 1 || motifKind == 1 || motifKind == 2) {
        cellX = cellY; cellZ = cellY; bond = 0;
    }
    if (shapeKind == 2) {
        cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
        if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
    }
    if (motifKind == 2) bond = 0;
    if (bond == 1 && mod(cellY, 2.0) > 0.5) cellY += 1.0;
    Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), bond, seed + 19.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.cellHash = c.hash;
#endif
    vec3 local = c.local;
    float br = clamp(bevel + B.w, 0.01, 0.14);
    float shape;
    if (shapeKind == 1) {
        shape = procSdHexPrism(vec3(local.x, local.z, local.y),
                               vec2(0.44 - jw * 0.4, 0.5 - jw * 0.5)) * 2.0;
    } else if (shapeKind == 2) {
        float radius = 0.46 - jw * 0.3;
        float radial = sqrt(local.x * local.x + local.z * local.z * 0.65);
        shape = max(radial - radius, abs(local.y) - (0.5 - jw * 0.4)) * 2.0;
    } else if (shapeKind == 3) {
        float slab = procSdRoundBox(local, vec3(0.5 - jw * 0.5 - br), br) * 2.0;
        float diamond = (abs(local.x) + abs(local.z) -
                         (0.96 - jw * 0.9 + br)) * 0.70710678 * 2.0;
        shape = max(slab, diamond);
    } else {
        float brCell = clamp(br * (0.78 + 0.34 * c.hash), 0.008, 0.12);
        vec3 hb = vec3(0.5 - jw * 0.55 - brCell,
                       0.5 - jw * 0.45 - brCell,
                       0.5 - jw * 0.55 - brCell);
        vec3 shifted;
        shape = proc3ImperfectBlock(local, hb, brCell, c.hash, c.hash2,
                                    jw, erosion, shifted);
        local = shifted;
    }
    shape += f.macro * erg * 0.7;
    shape += B.z * proc3Wave1(wq, max(2.0, rows * D.y), seed + 31.0);
    shape += D.x * proc3Wave(wq,
        vec3(max(2.0, rows * 1.1), max(2.0, rows * 0.8),
             max(2.0, rows * 0.9)), seed + 33.0) * D.z;
    float motif = 0.0;
    if (motifKind == 1) {
        vec2 t = local.xz;
        float r = length(t);
        vec2 pA = vec2(0.12, 0.0);
        vec2 pB = vec2(0.0, 0.12);
        float petalDist = min(min(length(t - pA), length(t + pA)),
                              min(length(t - pB), length(t + pB))) - 0.075;
        float petals = smoothstep(0.025, -0.02, petalDist);
        float ring = smoothstep(0.028, -0.02, abs(r - 0.30) - 0.022);
        float diamond = smoothstep(0.025, -0.02, abs(t.x) + abs(t.y) - 0.16);
        float corners = smoothstep(0.03, -0.02,
            length(abs(t) - vec2(0.30)) - 0.11);
        motif = clamp(max(max(petals, ring), max(diamond, corners)), 0.0, 1.0);
    } else if (motifKind == 2) {
        vec2 t = local.xz;
        float sq = smoothstep(0.025, -0.02,
            max(abs(t.x), abs(t.y)) - 0.29);
        float pick = step(0.46, c.hash2);
        motif = clamp(sq * pick, 0.0, 1.0);
    }
    f.sdSolid = shape - motif * A.z * clamp(p.shapeD.w, 0.0, 1.5);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.motif = motif;
    f.secondaryMix = clamp(0.25 + 0.45 * c.hash + 0.25 * motif, 0.0, 1.0);
    f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95, c.edge), 0.0, 1.0);
    if (A.w > 0.5)
        f.bump = max(f.bump, clamp(-shape * 0.35, 0.0, 1.0) * 0.12);
    f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
    f.accentBias += C.x;
    f.bump = f.bump * C.y;
    f.secondaryMix = clamp(f.secondaryMix + C.z, 0.0, 1.0);
    f.jointMask = clamp(f.jointMask * C.w, 0.0, 1.0);
    f.materialStyle = vec4(D.z, C.w * 0.4, 0.0, D.w);
#endif
}
#endif
