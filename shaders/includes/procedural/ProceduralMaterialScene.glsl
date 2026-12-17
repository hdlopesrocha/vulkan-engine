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
Proc3Sample procGraphSampleToProc3Convert(const ProcGraphSample s) {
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

Proc3Sample procGraphSampleToProc3Lod(const ProceduralSdfGraphGpu g,
                                      const ProceduralTextureParamsGpu p,
                                      vec3 q, float qPixel) {
    const ProcGraphSample s = procGraphEvaluateStudioLod(g, p, q, qPixel);
    if (s.validity <= 0.5f)
        return procEvaluateMaterial3DLod(p, q, qPixel);
    return procGraphSampleToProc3Convert(s);
}

Proc3Sample procGraphSampleToProc3(const ProceduralSdfGraphGpu g,
                                   const ProceduralTextureParamsGpu p,
                                   vec3 q) {
    return procGraphSampleToProc3Lod(g, p, q, 0.0);
}

// Shading sample of one procedural entry: graph studio sample when a graph is
// present and allowed, legacy 3D profile evaluator otherwise. The studio
// evaluation and legacy fallback each have one static call site; the previous
// wrapper duplicated the fallback evaluator in both branches.
Proc3Sample procEntrySampleLod(bool allowGraph, bool useEntryGraphs,
                               int graphIndex,
                               const ProceduralTextureParamsGpu p, vec3 q,
                               float qPixel) {
    if (allowGraph) {
        ProceduralSdfGraphGpu g;
        if (useEntryGraphs) g = proceduralLab.entryGraphs[graphIndex];
        else g = proceduralLab.definitionGraphs[graphIndex];
        if (g.header.x > 0u && g.header.w != PROC_GRAPH_NO_INPUT) {
            const ProcGraphSample s = procGraphEvaluateStudioLod(g, p, q, qPixel);
            if (s.validity > 0.5f) return procGraphSampleToProc3Convert(s);
        }
    }
    return procEvaluateMaterial3DLod(p, q, qPixel);
}

// Sample + raw normalized geometry relief (clamp(-sd * 1.65, -1, 1)) of
// one procedural entry from a single graph/legacy evaluation. Used by the
// material mixer to obtain both the shading sample and the bump height
// without duplicating the procedural evaluator.
Proc3Sample procEntrySampleAndGeoRelief(
        bool allowGraph, bool useEntryGraphs, int graphIndex,
        const ProceduralTextureParamsGpu p, vec3 q, float qPixel,
        out float geoRelief) {
    geoRelief = 0.0;
    if (allowGraph) {
        ProceduralSdfGraphGpu g;
        if (useEntryGraphs) g = proceduralLab.entryGraphs[graphIndex];
        else g = proceduralLab.definitionGraphs[graphIndex];
        if (g.header.x > 0u && g.header.w != PROC_GRAPH_NO_INPUT) {
            const ProcGraphSample s = procGraphEvaluateStudioLod(g, p, q, qPixel);
            if (s.validity > 0.5f) {
                geoRelief = clamp(-s.sd * 1.65, -1.0, 1.0);
                return procGraphSampleToProc3Convert(s);
            }
        }
    }
    const Proc3Fields f = proc3FamilyFields(p, q);
    const Proc3Sample r = proc3EvaluateFieldsLod(p, f, q, qPixel);
    geoRelief = clamp(-min(f.sdSolid, f.sdAccent) * 1.65, -1.0, 1.0);
    return r;
}

// Raw geometry/height pair for one procedural entry. Graph evaluation and the
// legacy family evaluator each have one static call site; graph geometry uses
// the graph field even without an output node, while the height matches the
// original studio sample/legacy fallback contract.
void procEntryRaw(bool allowGraph, bool useEntryGraphs, int graphIndex,
                  const ProceduralTextureParamsGpu p, vec3 q, float qPixel,
                  out float sd, out float height) {
    bool hasGraph = false;
    bool graphValid = false;
    ProcGraphValue gv;
    if (allowGraph) {
        ProceduralSdfGraphGpu g;
        if (useEntryGraphs) g = proceduralLab.entryGraphs[graphIndex];
        else g = proceduralLab.definitionGraphs[graphIndex];
        hasGraph = g.header.x > 0u;
        graphValid = hasGraph && g.header.w != PROC_GRAPH_NO_INPUT;
        if (hasGraph) gv = procGraphEvaluateValueLod(g, p, q, qPixel);
    }
    if (!hasGraph || !graphValid) {
        Proc3Fields f = proc3FamilyFields(p, q);
        const float fsd = min(f.sdSolid, f.sdAccent);
        const float fh = clamp(0.5 + 0.5 * proc3ReliefOfFields(p, f),
                               0.0, 1.0);
        if (!hasGraph) {
            sd = fsd;
            height = fh;
        } else {
            sd = gv.sd;
            height = fh;
        }
    } else {
        sd = gv.sd;
        height = clamp(gv.height, 0.0, 1.0);
    }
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

// Signed tile-space field of one procedural entry: graph SDF when a graph is
// present and allowed, legacy 3D family field otherwise. Both evaluators share
// this single static call site so inlining does not duplicate them per branch.
float procEntryGeometrySd(bool allowGraph, bool useEntryGraphs, int graphIndex,
                          const ProceduralTextureParamsGpu p, vec3 q) {
    if (allowGraph) {
        ProceduralSdfGraphGpu g;
        if (useEntryGraphs) g = proceduralLab.entryGraphs[graphIndex];
        else g = proceduralLab.definitionGraphs[graphIndex];
        if (g.header.x > 0u)
            return procGraphEvaluateGeometrySdf(g, p, q);
    }
    return proc3FamilySd(p, q);
}

void procProceduralBrushGeometry(int material, ProceduralTextureParamsGpu pp,
                                 vec3 p, vec2 uvS, float contributionScale,
                                 float matBand, bool shift,
                                 bool allowNonLabGraph,
                                 out float shiftWorld, out float rawSd) {
    const bool lab = proc3IsLabBrush(material);
    const int count = lab ? procLabActiveCount() : 1;
    ProcLabWeights lw;
    if (lab) lw = procLabComputeWeights(p);
    const float globalScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
    const float wsNonLab = proc3WorldScale(uvS, contributionScale);
    const int base = clamp(brushBaseIndex(material), 0, 112);
    shiftWorld = 0.0;
    rawSd = 0.0;
    for (int i = 0; i < count; ++i) {
        float w = 1.0;
        float relief = matBand;
        bool allowGraph = false;
        bool useEntryGraphs = false;
        int graphIndex = base;
        ProceduralTextureParamsGpu params = pp;
        vec3 q = p * wsNonLab;
        if (lab) {
            const ProceduralLabEntryGpu e = proceduralLab.entries[i];
            w = lw.w[i];
            relief = procLabEntryReliefMeters(e.params);
            if (w <= 1.0e-6 || relief <= 1.0e-6) continue;
            allowGraph = true;
            useEntryGraphs = true;
            graphIndex = i;
            params = e.params;
            const float ws = procLabEntryWorldScale(
                uvS, contributionScale * globalScale * e.coverage.y);
            q = lw.coord * ws;
        } else if (allowNonLabGraph) {
            allowGraph = true;
        }
        const float sd = procEntryGeometrySd(allowGraph, useEntryGraphs,
                                             graphIndex, params, q);
        if (lab) {
            shiftWorld += w * clamp(-sd * 1.65, -1.0, 1.0) * relief;
        } else {
            rawSd = sd;
            if (shift)
                shiftWorld = clamp(-sd * 1.65, -1.0, 1.0) * matBand;
        }
    }
}

// World-space signed displacement (metres) of the composed Lab 3D SDF relief:
// weighted sum of each active entry's actual graph/legacy shift field at its
// own tile coordinate and mapping scale. Routes through the shared
// procProceduralBrushGeometry() loop so shading/preview code does not inline a
// second copy of the geometry interpreter.
float procLabGeometryDisplacementMeters(vec3 worldPos, vec2 uvScale,
                                        float contributionScale) {
    if (procLabActiveCount() <= 0) return 0.0;
    const int labBrush = brushMakeProcedural(BRUSH_LAB_BASE);
    float shiftWorld;
    float rawSd;
    procProceduralBrushGeometry(labBrush, proc3BrushParams(labBrush), worldPos,
                                uvScale, contributionScale,
                                procLabGeometryReliefMeters(), true, false,
                                shiftWorld, rawSd);
    return shiftWorld;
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
    const bool lab = proc3IsLabBrush(brush);
    ProceduralTextureParamsGpu p = proc3BrushParams(brush);
    float reliefM = lab ? procLabGeometryReliefMeters() : proc3ReliefMeters(p);
    if (!lab && !(reliefM > 1.0e-6)) return 0.0;
    float shiftWorld;
    float rawSd;
    procProceduralBrushGeometry(brush, p, worldPos, uvScale, contributionScale,
                                reliefM, true, true, shiftWorld, rawSd);
    return shiftWorld;
}

// Normalized 0..1 height (slice/debug helper).
// Combined shading sample + normalized 0..1 geometry height of one procedural
// contribution. Both derive from the same per-entry evaluation (graph sample or
// legacy 3D fields), so the material mixer runs the procedural evaluator once
// instead of separately for shading and bump dominance.
Proc3Sample proc3EvaluateBrushSampleAndHeightLod(
        int brush, vec3 worldPos, vec2 uvScale, float contributionScale,
        float pixelWorld, out float geoHeight) {
    geoHeight = 0.5;
    if (!proc3BrushEnabled(brush)) return Proc3Sample(0.5, 0.0, vec3(0.0), 0.5,
                                                      0.0, 1.0, 0.0, 0.0, 0.0,
                                                      0.0, 0.0, 0.0);
    const bool lab = proc3IsLabBrush(brush);
    Proc3Sample res;
    res.height = 0.0;
    res.relief = 0.0;
    res.albedo = vec3(0.0);
    res.roughness = 0.0;
    res.metallic = 0.0;
    res.ao = 0.0;
    res.primaryWeight = 0.0;
    res.secondaryWeight = 0.0;
    res.jointWeight = 0.0;
    res.accentWeight = 0.0;
    res.water = 0.0;
    res.wet = 0.0;
    ProcLabWeights lw;
    int count = 1;
    float mappingScale = 1.0;
    ProceduralTextureParamsGpu p = proc3BrushParams(brush);
    float wsNonLab = proc3WorldScale(uvScale, contributionScale);
    int base = clamp(brushBaseIndex(brush), 0, 112);
    float geoShift = 0.0;
    if (lab) {
        lw = procLabComputeWeights(worldPos);
        count = procLabActiveCount();
        mappingScale = proceduralLab.mapping.x > 0.5
            ? max(abs(proceduralLab.mapping.y), 1.0e-6) : 1.0;
        res.albedo += proceduralLab.background.rgb * lw.background;
        res.roughness += clamp(proceduralLab.backgroundResponse.x, 0.02, 1.0) *
                         lw.background;
        res.metallic += clamp(proceduralLab.backgroundResponse.y, 0.0, 1.0) *
                        lw.background;
        res.ao += lw.background;
        res.height += 0.5 * lw.background;
    }
    const float globalScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
    for (int i = 0; i < count; ++i) {
        float w = 1.0;
        bool useEntryGraphs = false;
        int graphIndex = base;
        ProceduralTextureParamsGpu params = p;
        vec3 q = worldPos * wsNonLab;
        float qPixel = max(pixelWorld, 0.0) * wsNonLab;
        float relief = 0.0;
        if (lab) {
            w = lw.w[i];
            if (w <= 1.0e-6) continue;
            ProceduralLabEntryGpu e = proceduralLab.entries[i];
            relief = procLabEntryReliefMeters(e.params);
            float ws = procLabEntryWorldScale(
                uvScale, contributionScale * globalScale * e.coverage.y);
            params = e.params;
            q = lw.coord * ws;
            qPixel = max(pixelWorld, 0.0) * mappingScale * ws;
            useEntryGraphs = true;
            graphIndex = i;
        }
        float geoRelief = 0.0;
        Proc3Sample ps = procEntrySampleAndGeoRelief(
            true, useEntryGraphs, graphIndex, params, q, qPixel, geoRelief);
        if (!lab) {
            geoHeight = clamp(ps.height, 0.0, 1.0);
            return ps;
        }
        res.albedo += ps.albedo * w;
        res.roughness += ps.roughness * w;
        res.metallic += ps.metallic * w;
        res.ao += ps.ao * w;
        res.water += ps.water * w;
        res.wet += ps.wet * w;
        res.relief += ps.relief * w;
        res.height += ps.height * w;
        res.primaryWeight += ps.primaryWeight * w;
        res.secondaryWeight += ps.secondaryWeight * w;
        res.jointWeight += ps.jointWeight * w;
        res.accentWeight += ps.accentWeight * w;
        if (relief > 1.0e-6)
            geoShift += w * geoRelief * relief;
    }
    res.albedo = clamp(res.albedo, 0.0, 1.0);
    res.roughness = clamp(res.roughness, 0.02, 1.0);
    res.metallic = clamp(res.metallic, 0.0, 1.0);
    res.ao = clamp(res.ao, 0.0, 1.0);
    res.water = clamp(res.water, 0.0, 1.0);
    res.wet = clamp(res.wet, 0.0, 1.0);
    res.relief = clamp(res.relief, -1.0, 1.0);
    res.height = clamp(res.height, 0.0, 1.0);
    const float reliefTotal = procLabGeometryReliefMeters();
    geoHeight = (reliefTotal > 1.0e-6)
        ? clamp(0.5 + 0.5 * (geoShift / reliefTotal), 0.0, 1.0)
        : 0.5;
    return res;
}
Proc3Sample proc3EvaluateBrushSample(int brush, vec3 worldPos, vec2 uvScale,
                                     float contributionScale) {
    float geoHeight;
    return proc3EvaluateBrushSampleAndHeightLod(
        brush, worldPos, uvScale, contributionScale, 0.0, geoHeight);
}
#endif

#endif // PROCEDURAL_MATERIAL_SCENE_GLSL
