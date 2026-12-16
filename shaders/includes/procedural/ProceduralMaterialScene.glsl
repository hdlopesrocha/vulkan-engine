#ifndef PROCEDURAL_MATERIAL_SCENE_GLSL
#define PROCEDURAL_MATERIAL_SCENE_GLSL

// Scene-side bridge between brush indices, the scene-wide procedural profile
// table (set 0 binding 45) and the pure 3D SDF evaluator. Included by the
// octree displacement field, the solid shading path and the raster
// displacement helpers. Requires SceneBindings.glsl (BrushIndex helpers,
// `ubo`, `proceduralMaterialParams[]`).

#include "ProceduralMaterial3D.glsl"

ProceduralTextureParamsGpu proc3BrushParams(int brush) {
    int base = brushBaseIndex(brush);
    int last = max(int(proceduralMaterialParams.length()) - 1, 0);
    return proceduralMaterialParams[clamp(base, 0, last)];
}

bool proc3BrushEnabled(int brush) {
    if (!brushIsProcedural(brush) || brushBaseIndex(brush) < 0) return false;
    ProceduralTextureParamsGpu p = proc3BrushParams(brush);
    return p.componentB.w > 0.5;
}

// World-space tile frequency for a procedural contribution. The 2D loaded
// texture path uses per-vertex UV scales; the 3D evaluator keeps the same
// world tiling density but uses an isotropic 3D coordinate so it is seamless
// on every surface orientation (and independent of UV charts).
float proc3WorldScale(vec2 uvScale, float contributionScale) {
    float s = 0.5 * (abs(uvScale.x) + abs(uvScale.y));
    return max(s, 1.0e-6) * max(contributionScale, 1.0e-4);
}

vec3 proc3TileCoord(vec3 worldPos, vec2 uvScale, float contributionScale) {
    return worldPos * proc3WorldScale(uvScale, contributionScale);
}

float proc3ReliefMeters(const ProceduralTextureParamsGpu p) {
    return clamp(p.componentB.y, 0.0, 8.0) *
           clamp(p.shapeD.w, 0.0, 2.0) *
           clamp(p.shapeB.w, 0.0, 2.0);
}

// Signed world-space displacement in metres from the 3D SDF material field.
// Scalar relief helper: shading/scalar variants only, not the geometry-only
// march variants.
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
float proc3DisplacementMeters(int brush, vec3 worldPos, vec2 uvScale,
                              float contributionScale) {
    if (!proc3BrushEnabled(brush)) return 0.0;
    ProceduralTextureParamsGpu p = proc3BrushParams(brush);
    float reliefM = proc3ReliefMeters(p);
    if (!(reliefM > 1.0e-6)) return 0.0;
    float ws = proc3WorldScale(uvScale, contributionScale);
    vec3 q = worldPos * ws;
    float tileWorld = 1.0 / max(ws, 1.0e-6);
    return procMaterial3DShiftWorld(p, q, tileWorld, reliefM);
}

// Normalized 0..1 height (slice/debug helper).
float proc3NormalizedHeight(int brush, vec3 worldPos, vec2 uvScale,
                            float contributionScale) {
    if (!proc3BrushEnabled(brush)) return 0.5;
    ProceduralTextureParamsGpu p = proc3BrushParams(brush);
    vec3 q = proc3TileCoord(worldPos, uvScale, contributionScale);
    return procMaterial3DHeight(p, q);
}
#endif

#endif // PROCEDURAL_MATERIAL_SCENE_GLSL
