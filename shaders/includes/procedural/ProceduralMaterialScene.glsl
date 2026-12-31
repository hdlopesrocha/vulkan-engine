#ifndef PROCEDURAL_MATERIAL_SCENE_GLSL
#define PROCEDURAL_MATERIAL_SCENE_GLSL

// Scene-side bridge between brush indices, the scene-wide procedural profile
// table (set 0 binding 45), the Procedural Texture Lab composition table (set
// 0 binding 46) and the pure 3D SDF evaluator. Included by the octree
// displacement field, the solid shading path and the raster displacement
// helpers. Requires SceneBindings.glsl (BrushIndex helpers, `ubo`,
// `proceduralMaterialParams[]`, `proceduralLab`).

#include "ProceduralSdfGraph.glsl"
#ifndef OCTREE_NO_LEGACY_PROCEDURAL
#include "ProceduralMaterial3D.glsl"
#else
#include "common/Proc3Types.glsl"
#include "common/Proc3Math.glsl"
#include "common/Proc3Lattice.glsl"
#endif

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
Proc3Sample proc3NeutralSample() {
    return Proc3Sample(0.5, 0.0, vec3(0.5), 0.7, 0.0, 1.0,
                       1.0, 0.0, 0.0, 0.0, 0.0, 0.0, vec3(0.0));
}
#endif

float proc3TableReliefMeters(int base) {
    const vec4 componentB = proceduralMaterialParams[base].componentB;
    const vec4 shapeD = proceduralMaterialParams[base].shapeD;
    const vec4 shapeB = proceduralMaterialParams[base].shapeB;
    return clamp(componentB.y, 0.0, 8.0) *
           clamp(shapeD.w, 0.0, 2.0) *
           clamp(shapeB.w, 0.0, 2.0);
}

// Structural graph field helpers shared by base procedural brushes and the
// studio composition. The graph SDF is scaled to the same conservative
// normalized relief range as procMaterial3DShiftWorld(); legacy evaluators
// remain the fallback when a graph record is empty/disabled.
float procGraphShiftWorld(bool useEntryGraphs, int graphIndex, uint paramsSeed,
                          vec3 q, float reliefMeters) {
    bool hasGraph;
    hasGraph = procGraphIndexValid(useEntryGraphs, graphIndex) &&
               (useEntryGraphs
                    ? proceduralLab.entryGraphs[graphIndex].header.x > 0u
                    : proceduralLab.definitionGraphs[graphIndex].header.x > 0u);
    if (!hasGraph) {
#ifdef OCTREE_NO_LEGACY_PROCEDURAL
        return 0.0;
#else
        ProceduralTextureParamsGpu p;
        if (useEntryGraphs) {
            p = proceduralLab.entries[graphIndex].params;
        } else {
            int last = max(int(proceduralMaterialParams.length()) - 1, 0);
            p = proceduralMaterialParams[clamp(graphIndex, 0, last)];
        }
        return procMaterial3DShiftWorld(p, q, 1.0, reliefMeters);
#endif
    }
    const float sd = procGraphEvaluateSdf(useEntryGraphs, graphIndex,
                                          paramsSeed, q);
    return clamp(-sd * 1.65, -1.0, 1.0) * reliefMeters;
}

float procGraphShiftLipschitzWorld(bool hasGraph, float Lq, float tileWorld,
                                   float reliefMeters) {
    const float legacy = 1.65 * abs(reliefMeters) * max(Lq, 1.0e-4) /
                         max(tileWorld, 1.0e-6);
    if (!hasGraph) return legacy;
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
    r.emissive = vec3(0.0f);
    return r;
}

Proc3Sample procGraphSampleToProc3Lod(bool useEntryGraphs, int graphIndex,
                                      uint paramsSeed, vec3 q, float qPixel) {
    const ProcGraphSample s = procGraphEvaluateStudioLod(
        useEntryGraphs, graphIndex, paramsSeed, q, qPixel);
    if (s.validity <= 0.5f) {
#ifdef OCTREE_NO_LEGACY_PROCEDURAL
        return proc3NeutralSample();
#else
        ProceduralTextureParamsGpu p;
        if (useEntryGraphs) {
            p = proceduralLab.entries[graphIndex].params;
        } else {
            int last = max(int(proceduralMaterialParams.length()) - 1, 0);
            p = proceduralMaterialParams[clamp(graphIndex, 0, last)];
        }
        return procEvaluateMaterial3DLod(p, q, qPixel);
#endif
    }
    return procGraphSampleToProc3Convert(s);
}

Proc3Sample procGraphSampleToProc3(bool useEntryGraphs, int graphIndex,
                                   uint paramsSeed, vec3 q) {
    return procGraphSampleToProc3Lod(useEntryGraphs, graphIndex, paramsSeed,
                                     q, 0.0);
}

// Load one procedural profile record for graph-sample refinement/legacy fallback.
ProceduralTextureParamsGpu proc3LoadEntryProfile(bool useEntryGraphs,
                                                 int graphIndex) {
    ProceduralTextureParamsGpu p;
    if (useEntryGraphs) {
        int li = clamp(graphIndex, 0, 7);
        p = proceduralLab.entries[li].params;
    } else {
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        p = proceduralMaterialParams[clamp(graphIndex, 0, last)];
    }
    return p;
}

// Shading sample of one procedural entry: graph studio sample when a graph is
// present and allowed, legacy 3D profile evaluator otherwise.
Proc3Sample procEntrySampleLodAt(bool allowGraph, bool useEntryGraphs,
                                 int graphIndex, uint paramsSeed, vec3 q,
                                 float qPixel, vec3 worldPos,
                                 vec3 worldNormal, uvec4 surfaceRuntime) {
    if (allowGraph) {
        bool hasGraph;
        hasGraph = procGraphIndexValid(useEntryGraphs, graphIndex) &&
                   (useEntryGraphs
                        ? proceduralLab.entryGraphs[graphIndex].header.x > 0u
                        : proceduralLab.definitionGraphs[graphIndex].header.x > 0u);
        if (hasGraph) {
            const ProcGraphSample s = procGraphEvaluateStudioLod(
                useEntryGraphs, graphIndex, paramsSeed, q, qPixel);
            if (s.validity > 0.5f) {
                ProceduralTextureParamsGpu p =
                    proc3LoadEntryProfile(useEntryGraphs, graphIndex);
                Proc3Sample r = procGraphSampleToProc3Convert(s);
                return proc3ApplyProfileAppearanceScene(
                    p, r, q, qPixel, worldPos, worldNormal, surfaceRuntime);
            }
        }
    }
#ifdef OCTREE_NO_LEGACY_PROCEDURAL
    return proc3NeutralSample();
#else
    ProceduralTextureParamsGpu p =
        proc3LoadEntryProfile(useEntryGraphs, graphIndex);
    return procEvaluateMaterial3DLodScene(p, q, qPixel, worldPos,
                                          worldNormal, surfaceRuntime);
#endif
}

Proc3Sample procEntrySampleLod(bool allowGraph, bool useEntryGraphs,
                               int graphIndex, uint paramsSeed, vec3 q,
                               float qPixel) {
    return procEntrySampleLodAt(allowGraph, useEntryGraphs, graphIndex,
                                paramsSeed, q, qPixel, vec3(0.0),
                                vec3(0.0, 1.0, 0.0), uvec4(2u, 0u, 0u, 0u));
}

// Sample + raw normalized geometry relief (clamp(-sd * 1.65, -1, 1)) of
// one procedural entry from a single graph/legacy evaluation. Used by the
// material mixer to obtain both the shading sample and the bump height
// without duplicating the procedural evaluator.
Proc3Sample procEntrySampleAndGeoReliefAt(
        bool allowGraph, bool useEntryGraphs, int graphIndex,
        uint paramsSeed, vec3 q, float qPixel, vec3 worldPos,
        vec3 worldNormal, uvec4 surfaceRuntime, out float geoRelief) {
    geoRelief = 0.0;
    if (allowGraph) {
        bool hasGraph;
        hasGraph = procGraphIndexValid(useEntryGraphs, graphIndex) &&
                   (useEntryGraphs
                        ? proceduralLab.entryGraphs[graphIndex].header.x > 0u
                        : proceduralLab.definitionGraphs[graphIndex].header.x > 0u);
        if (hasGraph) {
            const ProcGraphSample s = procGraphEvaluateStudioLod(
                useEntryGraphs, graphIndex, paramsSeed, q, qPixel);
            if (s.validity > 0.5f) {
                ProceduralTextureParamsGpu p =
                    proc3LoadEntryProfile(useEntryGraphs, graphIndex);
                geoRelief = clamp(-s.sd * 1.65, -1.0, 1.0);
                Proc3Sample r = procGraphSampleToProc3Convert(s);
                return proc3ApplyProfileAppearanceScene(
                    p, r, q, qPixel, worldPos, worldNormal, surfaceRuntime);
            }
        }
    }
#ifdef OCTREE_NO_LEGACY_PROCEDURAL
    return proc3NeutralSample();
#else
    ProceduralTextureParamsGpu p =
        proc3LoadEntryProfile(useEntryGraphs, graphIndex);
    const Proc3Fields f = proc3FamilyFields(p, q);
    const Proc3Sample r = proc3EvaluateFieldsLodScene(
        p, f, q, qPixel, worldPos, worldNormal, surfaceRuntime);
    geoRelief = clamp(-min(f.sdSolid, f.sdAccent) * 1.65, -1.0, 1.0);
    return r;
#endif
}

Proc3Sample procEntrySampleAndGeoRelief(
        bool allowGraph, bool useEntryGraphs, int graphIndex,
        uint paramsSeed, vec3 q, float qPixel, out float geoRelief) {
    return procEntrySampleAndGeoReliefAt(
        allowGraph, useEntryGraphs, graphIndex, paramsSeed, q, qPixel,
        vec3(0.0), vec3(0.0, 1.0, 0.0), uvec4(2u, 0u, 0u, 0u), geoRelief);
}

// Raw geometry/height pair for one procedural entry. Graph evaluation and the
// legacy family evaluator each have one static call site; graph geometry uses
// the graph field even without an output node, while the height matches the
// original studio sample/legacy fallback contract.
void procEntryRaw(bool allowGraph, bool useEntryGraphs, int graphIndex,
                  uint paramsSeed, vec3 q, float qPixel,
                  out float sd, out float height) {
    uint graphCount = 0u;
    uint graphOut = PROC_GRAPH_NO_INPUT;
    if (allowGraph && procGraphIndexValid(useEntryGraphs, graphIndex)) {
        if (useEntryGraphs) {
            graphCount = proceduralLab.entryGraphs[graphIndex].header.x;
            graphOut = proceduralLab.entryGraphs[graphIndex].header.w;
        } else {
            graphCount = proceduralLab.definitionGraphs[graphIndex].header.x;
            graphOut = proceduralLab.definitionGraphs[graphIndex].header.w;
        }
    }
    const bool hasGraph = allowGraph && graphCount > 0u;
    const bool graphValid = hasGraph && graphOut != PROC_GRAPH_NO_INPUT;
    ProcGraphValue gv;
    if (hasGraph) {
        gv = procGraphEvaluateValueLod(useEntryGraphs, graphIndex, paramsSeed,
                                       q, qPixel);
    }
    if (!graphValid) {
#ifndef OCTREE_NO_LEGACY_PROCEDURAL
        ProceduralTextureParamsGpu p;
        if (useEntryGraphs) {
            p = proceduralLab.entries[graphIndex].params;
        } else {
            int last = max(int(proceduralMaterialParams.length()) - 1, 0);
            p = proceduralMaterialParams[clamp(graphIndex, 0, last)];
        }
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
#else
        sd = hasGraph ? gv.sd : 1.0;
        height = hasGraph ? clamp(gv.height, 0.0, 1.0) : 0.5;
#endif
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
    int last = max(int(proceduralMaterialParams.length()) - 1, 0);
    int base = clamp(brushBaseIndex(brush), 0, last);
    return proceduralMaterialParams[base].componentB.w > 0.5;
}

// True when the live Graph-backed evaluator can serve this brush. Under
// OCTREE_NO_LEGACY_PROCEDURAL (base procedural octree shading modules) legacy
// Proc3 profiles without a definition graph must fall back to the generated
// procedural cache layer instead of returning a neutral sample. The flat
// OCTREE_NO_PROCEDURAL_SDF path never calls this helper.
bool proc3BrushHasGraph(int brush) {
    if (proc3IsLabBrush(brush)) return true;
    if (!brushIsProcedural(brush) || brushBaseIndex(brush) < 0) return false;
    const int base = brushBaseIndex(brush);
    return procGraphIndexValid(false, base) &&
           proceduralLab.definitionGraphs[base].header.x > 0u;
}

bool proc3BrushLiveSampleEnabled(int brush) {
#ifdef OCTREE_NO_LEGACY_PROCEDURAL
    return proc3BrushHasGraph(brush);
#else
    return true;
#endif
}

// World-space tile frequency for a procedural contribution. The 2D loaded
// texture path uses per-vertex UV scales; the 3D evaluator keeps the same
// world tiling density but uses an isotropic 3D coordinate so it is seamless
// on every surface orientation (and independent of UV charts).
float proc3WorldScale(vec2 uvScale, float contributionScale) {
    // Physical coordinate scale from the per-material UV density. Equal
    // scales are unchanged; under anisotropic/non-uniform painter scales the
    // area-preserving geometric mean keeps world feature size continuous
    // instead of compressing one projection axis. A near-zero component falls
    // back to the arithmetic mean so legacy angular/zero-scale records retain
    // their historical finite scale.
    const float sx = abs(uvScale.x);
    const float sy = abs(uvScale.y);
    const float s = (sx > 1.0e-6 && sy > 1.0e-6)
        ? sqrt(sx * sy) : 0.5 * (sx + sy);
    return max(s, 1.0e-6) * max(contributionScale, 1.0e-4);
}

vec3 proc3TileCoord(vec3 worldPos, vec2 uvScale, float contributionScale) {
    return worldPos * proc3WorldScale(uvScale, contributionScale);
}

// Profile-aware continuous 3D coordinate helpers (lipParams.z signed
// frequency + cellOffset local frame). Base ws remains the legacy UV-density
// world frequency; world masks/scales multiply by the profile frequency.
float proc3ProfileWorldScale(const ProceduralTextureParamsGpu p, vec2 uvScale,
                             float contributionScale) {
    return proc3CoordinateWorldScaleField(
        p.lipParams.z, proc3WorldScale(uvScale, contributionScale));
}
vec3 proc3ProfileTileCoord(const ProceduralTextureParamsGpu p,
                           vec3 worldPos, vec2 uvScale,
                           float contributionScale) {
    return proc3CoordinateTransform(
        p, worldPos, proc3WorldScale(uvScale, contributionScale));
}

// Conservative effective displacement bounds of a profile for the existing
// scalar-shift (SurfaceShift/Lab) or CSG-detail geometry paths.
float proc3ProfileSurfaceShiftMaxAbs(const ProceduralTextureParamsGpu p,
                                     float reliefMeters) {
    return proc3ShiftMaxAbs(p, reliefMeters);
}
float proc3ProfileCsgDetailMaxAbs(const ProceduralTextureParamsGpu p,
                                  float reliefMeters) {
    return abs(reliefMeters) + proc3DetailMaxAbs(p, reliefMeters);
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
                          uint paramsSeed, vec3 q) {
    if (allowGraph) {
        bool hasGraph;
        hasGraph = procGraphIndexValid(useEntryGraphs, graphIndex) &&
                   (useEntryGraphs
                        ? proceduralLab.entryGraphs[graphIndex].header.x > 0u
                        : proceduralLab.definitionGraphs[graphIndex].header.x > 0u);
        if (hasGraph)
            return procGraphEvaluateGeometrySdf(useEntryGraphs, graphIndex,
                                                paramsSeed, q);
    }
#ifdef OCTREE_NO_LEGACY_PROCEDURAL
    return 1.0;
#else
    ProceduralTextureParamsGpu p;
    if (useEntryGraphs) {
        p = proceduralLab.entries[graphIndex].params;
    } else {
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        p = proceduralMaterialParams[clamp(graphIndex, 0, last)];
    }
    return proc3FamilySd(p, q);
#endif
}

void procProceduralBrushGeometry(int material, uint ppSeed,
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
    const int lastBase = max(int(proceduralMaterialParams.length()) - 1, 0);
    const int base = clamp(brushBaseIndex(material), 0, lastBase);
    const float baseCoordZ = proceduralMaterialParams[base].lipParams.z;
    const vec3 baseCoordOrigin = proceduralMaterialParams[base].cellOffset.xyz;
    const float baseCoordYaw = proceduralMaterialParams[base].cellOffset.w;
    const vec3 qNonLab = proc3CoordinateTransformFields(
        baseCoordZ, baseCoordOrigin, baseCoordYaw, p, wsNonLab);
    const uint baseSeed = proceduralMaterialParams[base].header.w;
    shiftWorld = 0.0;
    rawSd = 0.0;
    for (int i = 0; i < count; ++i) {
        float w = 1.0;
        float relief = matBand;
        bool allowGraph = false;
        bool useEntryGraphs = false;
        int graphIndex = base;
        uint paramsSeed = (ppSeed != 0u) ? ppSeed : baseSeed;
        vec3 q = qNonLab;
        float geoBlendW = w;
        if (lab) {
            w = lw.w[i];
            relief = procLabEntryReliefMeters(i);
            if (w <= 1.0e-6 || relief <= 1.0e-6) continue;
            allowGraph = true;
            useEntryGraphs = true;
            graphIndex = i;
            const ProceduralTextureParamsGpu ep = proceduralLab.entries[i].params;
            paramsSeed = ep.header.w;
            const float ws = procLabEntryWorldScale(
                uvS, contributionScale * globalScale *
                         proceduralLab.entries[i].coverage.y);
            q = proc3CoordinateTransform(ep, lw.coord, ws);
            // Blend influence couples geometry to the material mix weights:
            // 0 keeps linear weights, 1 sharpens dominance of the active
            // material without increasing the conservative displacement bound.
            const float infl = proc3DisplacementInfluence(ep);
            geoBlendW = (infl > 1.0e-4)
                ? pow(clamp(w, 0.0, 1.0), 1.0 + infl) : w;
        } else {
            // Always prefer the authored Graph definition for ordinary
            // procedural brushes when present; geometry and shading share it.
            allowGraph = true;
        }
        const float sd = procEntryGeometrySd(allowGraph, useEntryGraphs,
                                             graphIndex, paramsSeed, q);
        if (lab) {
            const ProceduralTextureParamsGpu ep = proceduralLab.entries[i].params;
            shiftWorld += geoBlendW * proc3ShiftFromSignedRelief(
                ep, q, sd, relief, paramsSeed);
        } else {
            rawSd = sd;
            if (shift) {
                shiftWorld = proc3ShiftFromSignedRelief(
                    proceduralMaterialParams[base], q, sd, matBand,
                    baseSeed);
            }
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
    procProceduralBrushGeometry(labBrush, 0u, worldPos,
                                uvScale, contributionScale,
                                procLabGeometryReliefMeters(), true, false,
                                shiftWorld, rawSd);
    return shiftWorld;
}

float proc3BrushReliefMeters(int brush) {
    if (proc3IsLabBrush(brush)) return procLabGeometryReliefMeters();
    if (!brushIsProcedural(brush) || brushBaseIndex(brush) < 0) return 0.0;
    int last = max(int(proceduralMaterialParams.length()) - 1, 0);
    int base = clamp(brushBaseIndex(brush), 0, last);
    return proc3TableReliefMeters(base);
}

float proc3BrushShiftLipschitzWorld(int brush, vec2 uvScale,
                                    float contributionScale) {
    if (proc3IsLabBrush(brush))
        return procLabGeometryLipschitzWorld(uvScale, contributionScale);
    int last = max(int(proceduralMaterialParams.length()) - 1, 0);
    int base = clamp(brushBaseIndex(brush), 0, last);
    const float ws = proc3WorldScale(uvScale, contributionScale);
    const float worldScale = proc3CoordinateWorldScaleField(
        proceduralMaterialParams[base].lipParams.z, ws);
    const float relief = proc3TableReliefMeters(base);
    const bool hasGraph = procGraphIndexValid(false, base) &&
                          proceduralLab.definitionGraphs[base].header.x > 0u;
    const float baseBound = proc3ShiftLipschitzWorld(
        proceduralMaterialParams[base], relief, worldScale);
    if (hasGraph) {
        // Graph SDF derivative bounds are normalized to the same relief field
        // class; keep the historical 2x allowance on top of the controls.
        return max(baseBound * 2.0, 1.0e-4);
    }
    return max(baseBound, 1.0e-4);
}

// Extra CSG scalar-detail Lipschitz bound (world metres) for the final
// displaced field on Union/Intersection profiles.
float proc3BrushDetailLipschitzWorld(int brush, vec2 uvScale,
                                     float contributionScale) {
    if (proc3IsLabBrush(brush)) return 0.0;
    if (!brushIsProcedural(brush)) return 0.0;
    int last = max(int(proceduralMaterialParams.length()) - 1, 0);
    int base = clamp(brushBaseIndex(brush), 0, last);
    const float ws = proc3WorldScale(uvScale, contributionScale);
    const float worldScale = proc3CoordinateWorldScaleField(
        proceduralMaterialParams[base].lipParams.z, ws);
    const float relief = proc3TableReliefMeters(base);
    return proc3DetailLipschitzWorld(proceduralMaterialParams[base], relief,
                                     worldScale);
}

// Effective maximum |displacement| in metres for material bound/skip paths.
bool proc3BrushIsSurfaceShift(int brush);
float proc3BrushDisplacementMaxAbs(int brush, vec2 uvScale,
                                   float contributionScale) {
    if (proc3IsLabBrush(brush)) {
        return procLabGeometryReliefMeters();
    }
    if (!brushIsProcedural(brush)) return 0.0;
    int last = max(int(proceduralMaterialParams.length()) - 1, 0);
    int base = clamp(brushBaseIndex(brush), 0, last);
    const float relief = proc3TableReliefMeters(base);
    if (proc3BrushIsSurfaceShift(brush) ||
        (procGraphIndexValid(false, base) &&
         proceduralLab.definitionGraphs[base].header.x > 0u)) {
        return proc3ProfileSurfaceShiftMaxAbs(proceduralMaterialParams[base],
                                              relief);
    }
    return proc3ProfileCsgDetailMaxAbs(proceduralMaterialParams[base], relief);
}

bool proc3BrushIsSurfaceShift(int brush) {
    if (proc3IsLabBrush(brush)) return true;
    int last = max(int(proceduralMaterialParams.length()) - 1, 0);
    int base = clamp(brushBaseIndex(brush), 0, last);
    if (procGraphIndexValid(false, base) &&
        proceduralLab.definitionGraphs[base].header.x > 0u) return true;
    const int technique = clamp(
        int(proceduralMaterialParams[base].componentB.z + 0.5), 0, 2);
    return technique == PROC3_TECH_SURFACE_SHIFT;
}

float proc3BrushCellBoundaryDistance(int brush, vec3 worldPos, vec3 worldDir,
                                     vec2 uvScale) {
#ifdef OCTREE_NO_LEGACY_PROCEDURAL
    // Graph-defined materials declare their own discontinuity structure; no
    // legacy profile cell lattice clamp is applied.
    return 1.0e30;
#else
    if (proc3IsLabBrush(brush))
        return procLabGeometryCellBoundaryDistance(worldPos, worldDir, uvScale, 1.0);
    int last = max(int(proceduralMaterialParams.length()) - 1, 0);
    int base = clamp(brushBaseIndex(brush), 0, last);
    const float ws = proc3WorldScale(uvScale, 1.0);
    const ProceduralTextureParamsGpu p = proceduralMaterialParams[base];
    const vec3 q = proc3CoordinateTransform(p, worldPos, ws);
    const vec3 dq = proc3CoordinateDirection(p, worldDir, ws);
    const vec4 cellParams = p.cellParams;
    return proc3CellBoundaryDistanceFields(
        cellParams.xyz, int(cellParams.w + 0.5), vec3(0.0),
        p.shapeB.y, p.header.w, q, dq);
#endif
}

// Signed world-space displacement in metres from the 3D SDF material field.
// Scalar relief helper: shading/scalar variants only, not the geometry-only
// march variants.
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
float proc3DisplacementMeters(int brush, vec3 worldPos, vec2 uvScale,
                              float contributionScale) {
    if (!proc3BrushEnabled(brush)) return 0.0;
    const bool lab = proc3IsLabBrush(brush);
    float reliefM;
    uint seed = 0u;
    if (lab) {
        reliefM = procLabGeometryReliefMeters();
    } else {
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        int base = clamp(brushBaseIndex(brush), 0, last);
        reliefM = proc3TableReliefMeters(base);
        seed = proceduralMaterialParams[base].header.w;
    }
    if (!lab && !(reliefM > 1.0e-6)) return 0.0;
    float shiftWorld;
    float rawSd;
    procProceduralBrushGeometry(brush, seed, worldPos, uvScale,
                                contributionScale, reliefM, true, true,
                                shiftWorld, rawSd);
    return shiftWorld;
}

// Normalized 0..1 height (slice/debug helper).
// Combined shading sample + normalized 0..1 geometry height of one procedural
// contribution. Both derive from the same per-entry evaluation (graph sample or
// legacy 3D fields), so the material mixer runs the procedural evaluator once
// instead of separately for shading and bump dominance.
Proc3Sample proc3EvaluateBrushSampleAndHeightLodAt(
        int brush, vec3 worldPos, vec2 uvScale, float contributionScale,
        float pixelWorld, vec3 worldNormal, uvec4 surfaceRuntime,
        out float geoHeight) {
    geoHeight = 0.5;
    if (!proc3BrushEnabled(brush)) return Proc3Sample(0.5, 0.0, vec3(0.0), 0.5,
                                                      0.0, 1.0, 0.0, 0.0, 0.0,
                                                      0.0, 0.0, 0.0, vec3(0.0));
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
    res.emissive = vec3(0.0);
    ProcLabWeights lw;
    int count = 1;
    float mappingScale = 1.0;
    const float wsNonLab = proc3WorldScale(uvScale, contributionScale);
    const int baseClamped = clamp(brushBaseIndex(brush), 0,
                                  max(int(proceduralMaterialParams.length()) - 1, 0));
    const float baseCoordZ = proceduralMaterialParams[baseClamped].lipParams.z;
    const vec3 baseCoordOrigin = proceduralMaterialParams[baseClamped].cellOffset.xyz;
    const float baseCoordYaw = proceduralMaterialParams[baseClamped].cellOffset.w;
    int base = baseClamped;
    const float nonLabWorldScale = proc3CoordinateWorldScaleField(
        baseCoordZ, wsNonLab);
    float geoShift = 0.0;
    uint nonLabSeed = 0u;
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
    } else {
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        base = clamp(base, 0, last);
        nonLabSeed = proceduralMaterialParams[base].header.w;
    }
    const float globalScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
    for (int i = 0; i < count; ++i) {
        float w = 1.0;
        bool useEntryGraphs = false;
        int graphIndex = base;
        uint paramsSeed = nonLabSeed;
        vec3 q = proc3CoordinateTransformFields(
            baseCoordZ, baseCoordOrigin, baseCoordYaw, worldPos, wsNonLab);
        float qPixel = max(pixelWorld, 0.0) * nonLabWorldScale;
        float relief = 0.0;
        if (lab) {
            w = lw.w[i];
            if (w <= 1.0e-6) continue;
            relief = procLabEntryReliefMeters(i);
            const ProceduralTextureParamsGpu ep = proceduralLab.entries[i].params;
            float ws = procLabEntryWorldScale(
                uvScale, contributionScale * globalScale *
                             proceduralLab.entries[i].coverage.y);
            paramsSeed = ep.header.w;
            q = proc3CoordinateTransform(ep, lw.coord, ws);
            qPixel = max(pixelWorld, 0.0) * mappingScale *
                     proc3CoordinateWorldScaleField(ep.lipParams.z, ws);
            useEntryGraphs = true;
            graphIndex = i;
        }
        float geoRelief = 0.0;
        Proc3Sample ps = procEntrySampleAndGeoReliefAt(
            true, useEntryGraphs, graphIndex, paramsSeed, q, qPixel,
            worldPos, worldNormal, surfaceRuntime, geoRelief);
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
        res.emissive += ps.emissive * w;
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
Proc3Sample proc3EvaluateBrushSampleAndHeightLod(
        int brush, vec3 worldPos, vec2 uvScale, float contributionScale,
        float pixelWorld, out float geoHeight) {
    return proc3EvaluateBrushSampleAndHeightLodAt(
        brush, worldPos, uvScale, contributionScale, pixelWorld,
        vec3(0.0, 1.0, 0.0), uvec4(2u, 0u, 0u, 0u), geoHeight);
}

Proc3Sample proc3EvaluateBrushSample(int brush, vec3 worldPos, vec2 uvScale,
                                     float contributionScale) {
    float geoHeight;
    return proc3EvaluateBrushSampleAndHeightLod(
        brush, worldPos, uvScale, contributionScale, 0.0, geoHeight);
}
#endif

#endif // PROCEDURAL_MATERIAL_SCENE_GLSL
