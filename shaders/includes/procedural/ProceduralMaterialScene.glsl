#ifndef PROCEDURAL_MATERIAL_SCENE_GLSL
#define PROCEDURAL_MATERIAL_SCENE_GLSL

// Scene-side bridge between brush indices, the scene-wide procedural profile
// table (set 0 binding 45), the Procedural Texture Lab composition table (set
// 0 binding 46) and the pure 3D SDF evaluator. Included by the octree
// displacement field, the solid shading path and the raster displacement
// helpers. Requires SceneBindings.glsl (BrushIndex helpers, `ubo`,
// `proceduralMaterialParams[]`, `proceduralLab`).

#include "ProceduralMaterial3D.glsl"
#include "ProceduralSdfGraph.glsl"

// Structural graph field helpers shared by base procedural brushes and the
// studio composition. The graph SDF is scaled to the same conservative
// normalized relief range as procMaterial3DShiftWorld(); legacy evaluators
// remain the fallback when a graph record is empty/disabled.
float procGraphShiftWorld(const ProceduralSdfGraphGpu g,
                          const ProceduralTextureParamsGpu p, vec3 q,
                          float reliefMeters) {
    if (g.header.x == 0u)
        return procMaterial3DShiftWorld(p, q, 1.0, reliefMeters);
    const float sd = procGraphEvaluateSdf(g, p, q);
    return clamp(-sd * 1.65, -1.0, 1.0) * reliefMeters;
}

float procGraphShiftLipschitzWorld(const ProceduralSdfGraphGpu g,
                                   const ProceduralTextureParamsGpu p,
                                   float tileWorld, float reliefMeters) {
    const float legacy =
        procMaterial3DShiftLipschitzWorld(p, tileWorld, reliefMeters);
    if (g.header.x == 0u) return legacy;
    // Conservative allowance for graph domain repetition + multi-scale noise
    // derivatives; the graph field is normalized by the same clamp as legacy.
    return max(legacy * 2.0f, 1.0e-4f);
}

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
Proc3Sample procGraphSampleToProc3Lod(const ProceduralSdfGraphGpu g,
                                      const ProceduralTextureParamsGpu p,
                                      vec3 q, float qPixel) {
    const ProcGraphSample s = procGraphEvaluateStudioLod(g, p, q, qPixel);
    if (s.validity <= 0.5f)
        return procEvaluateMaterial3DLod(p, q, qPixel);
    Proc3Sample r;
    r.height = clamp(s.height, 0.0f, 1.0f);
    r.relief = clamp(-s.sd * 1.65f, -1.0f, 1.0f);
    r.albedo = clamp(s.albedo, 0.0f, 1.0f);
    r.roughness = clamp(s.roughness, 0.02f, 1.0f);
    r.metallic = clamp(s.metallic, 0.0f, 1.0f);
    r.ao = clamp(s.ao, 0.0f, 1.0f);
    r.primaryWeight = s.primaryWeight;
    r.secondaryWeight = s.secondaryWeight;
    r.jointWeight = s.jointWeight;
    r.accentWeight = s.accentWeight;
    r.water = clamp(s.water, 0.0f, 1.0f);
    r.wet = clamp(s.wet, 0.0f, 1.0f);
    return r;
}

Proc3Sample procGraphSampleToProc3(const ProceduralSdfGraphGpu g,
                                   const ProceduralTextureParamsGpu p,
                                   vec3 q) {
    return procGraphSampleToProc3Lod(g, p, q, 0.0);
}
#endif

#include "ProceduralTextureLab.glsl"

bool proc3IsLabBrush(int brush) {
    return brushIsLab(brush);
}

ProceduralTextureParamsGpu proc3BrushParams(int brush) {
    if (proc3IsLabBrush(brush)) {
        // Lab geometry evaluates the full active composition via
        // procLabGeometry* helpers. Callers that need one concrete profile
        // for scalar metadata (e.g. wavelength cells) inspect the first
        // active entry record; the table is zeroed when count is 0.
        return proceduralLab.entries[0].params;
    }
    int base = brushBaseIndex(brush);
    int last = max(int(proceduralMaterialParams.length()) - 1, 0);
    return proceduralMaterialParams[clamp(base, 0, last)];
}

bool proc3BrushEnabled(int brush) {
    if (proc3IsLabBrush(brush)) {
        return procLabActiveCount() > 0;
    }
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

float proc3BrushReliefMeters(int brush) {
    if (proc3IsLabBrush(brush)) return procLabGeometryReliefMeters();
    if (!brushIsProcedural(brush) || brushBaseIndex(brush) < 0) return 0.0;
    return proc3ReliefMeters(proc3BrushParams(brush));
}

float proc3BrushShiftLipschitzWorld(int brush, vec2 uvScale,
                                    float contributionScale) {
    if (proc3IsLabBrush(brush))
        return procLabGeometryLipschitzWorld(uvScale, contributionScale);
    ProceduralTextureParamsGpu p = proc3BrushParams(brush);
    float ws = proc3WorldScale(uvScale, contributionScale);
    float tileWorld = 1.0 / max(ws, 1.0e-6);
    const int base = clamp(brushBaseIndex(brush), 0, 112);
    const ProceduralSdfGraphGpu g = proceduralLab.definitionGraphs[base];
    return procGraphShiftLipschitzWorld(g, p, tileWorld, proc3ReliefMeters(p));
}

bool proc3BrushIsSurfaceShift(int brush) {
    if (proc3IsLabBrush(brush)) return true;
    const int base = clamp(brushBaseIndex(brush), 0, 112);
    if (proceduralLab.definitionGraphs[base].header.x > 0u) return true;
    return proc3SurfaceShift(proc3BrushParams(brush));
}

float proc3BrushCellBoundaryDistance(int brush, vec3 worldPos, vec3 worldDir,
                                     vec2 uvScale) {
    if (proc3IsLabBrush(brush))
        return procLabGeometryCellBoundaryDistance(worldPos, worldDir, uvScale, 1.0);
    ProceduralTextureParamsGpu p = proc3BrushParams(brush);
    float ws = proc3WorldScale(uvScale, 1.0);
    return proc3CellBoundaryDistance(p, worldPos * ws, worldDir * ws);
}

// Signed world-space displacement in metres from the 3D SDF material field.
// Scalar relief helper: shading/scalar variants only, not the geometry-only
// march variants.
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
float proc3DisplacementMeters(int brush, vec3 worldPos, vec2 uvScale,
                              float contributionScale) {
    if (!proc3BrushEnabled(brush)) return 0.0;
    if (proc3IsLabBrush(brush))
        return procLabGeometryDisplacementMeters(worldPos, uvScale, contributionScale);
    ProceduralTextureParamsGpu p = proc3BrushParams(brush);
    float reliefM = proc3ReliefMeters(p);
    if (!(reliefM > 1.0e-6)) return 0.0;
    float ws = proc3WorldScale(uvScale, contributionScale);
    vec3 q = worldPos * ws;
    const int base = clamp(brushBaseIndex(brush), 0, 112);
    const ProceduralSdfGraphGpu g = proceduralLab.definitionGraphs[base];
    if (g.header.x > 0u) return procGraphShiftWorld(g, p, q, reliefM);
    float tileWorld = 1.0 / max(ws, 1.0e-6);
    return procMaterial3DShiftWorld(p, q, tileWorld, reliefM);
}

// Normalized 0..1 height (slice/debug helper).
float proc3NormalizedHeight(int brush, vec3 worldPos, vec2 uvScale,
                            float contributionScale) {
    if (!proc3BrushEnabled(brush)) return 0.5;
    if (proc3IsLabBrush(brush)) {
        float relief = procLabGeometryReliefMeters();
        if (!(relief > 1.0e-6)) return 0.5;
        float h = procLabGeometryDisplacementMeters(worldPos, uvScale, contributionScale);
        return clamp(0.5 + 0.5 * (h / relief), 0.0, 1.0);
    }
    ProceduralTextureParamsGpu p = proc3BrushParams(brush);
    vec3 q = proc3TileCoord(worldPos, uvScale, contributionScale);
    const int base = clamp(brushBaseIndex(brush), 0, 112);
    const ProceduralSdfGraphGpu g = proceduralLab.definitionGraphs[base];
    if (g.header.x > 0u)
        return procGraphSampleToProc3(g, p, q).height;
    return procMaterial3DHeight(p, q);
}

// Full shading sample for one procedural contribution. Normal procedural
// brushes keep the single-profile evaluator; the reserved lab brush evaluates
// the active composition (all 3D material properties blended, never a flat
// colour mix).
Proc3Sample proc3EvaluateBrushSampleLod(int brush, vec3 worldPos,
                                        vec2 uvScale, float contributionScale,
                                        float pixelWorld) {
    if (proc3IsLabBrush(brush)) {
        return procEvaluateLabSampleLod(brush, worldPos, uvScale,
                                        contributionScale, pixelWorld);
    }
    ProceduralTextureParamsGpu p = proc3BrushParams(brush);
    float ws = proc3WorldScale(uvScale, contributionScale);
    vec3 q = worldPos * ws;
    float qPixel = max(pixelWorld, 0.0) * ws;
    const int base = clamp(brushBaseIndex(brush), 0, 112);
    const ProceduralSdfGraphGpu g = proceduralLab.definitionGraphs[base];
    if (g.header.x > 0u)
        return procGraphSampleToProc3Lod(g, p, q, qPixel);
    return procEvaluateMaterial3DLod(p, q, qPixel);
}

Proc3Sample proc3EvaluateBrushSample(int brush, vec3 worldPos, vec2 uvScale,
                                     float contributionScale) {
    return proc3EvaluateBrushSampleLod(brush, worldPos, uvScale,
                                       contributionScale, 0.0);
}
#endif

#endif // PROCEDURAL_MATERIAL_SCENE_GLSL
