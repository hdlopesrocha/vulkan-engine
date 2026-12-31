#ifndef OCTREE_SURFACE_EFFECT_FIELD_GLSL
#define OCTREE_SURFACE_EFFECT_FIELD_GLSL
#ifdef OCTREE_STADIUM_COMPACT_SHADE
// Compact RADV live-stadium shading variant: no Surface Effects stacks exist
// in the Football Stadium scene; geometry effects are compiled out.
#include "../surfaceeffects/SurfaceEffectCommon.glsl"
#include "../surface/SurfaceRuntime.glsl"
float seApplyGeometryLayers(int material, uint node, vec3 p, float F) { return F; }
#else

// Geometric SurfaceEffectStack evaluation for the shared combined SDF field.
// Included by RaymarchField.glsl after RaymarchPrelude.glsl; every ray path
// that calls rmFieldExLip / rmField / rmBaseFieldEx (including compact GI and
// transparent continuation through the canonical field path) inherits this
// exact definition. Visual-only layers are skipped here.

#include "../surfaceeffects/SurfaceEffectCommon.glsl"
#include "../surfaceeffects/SurfaceEffectMaskCore.glsl"
#include "../surface/SurfaceRuntime.glsl"

// World-space conversion factor from pattern-space distance to metres.
float seLayerPatternToWorld(int li) {
    const vec4 spatial = surfaceEffectLayers[li].spatial;
    const float scaleMin = max(min(spatial.x, min(spatial.y, spatial.z)), 0.001);
    return scaleMin / max(spatial.w, 0.01);
}

// Evaluate a Graph SDF/mask at a layer coordinate. Returns false when the
// referenced Graph is absent or invalid, keeping Graph-driven geometry safe in
// every module (geometry-only trace, flat shading, full procedural shading).
bool seEvaluateLayerGraphGeometry(int li, int graphIndex, vec3 q,
                                  out float sd) {
    sd = 1.0;
    if (!surfGraphPresent(seLayerGraphEntry(li), graphIndex)) return false;
    const uint seed = surfaceEffectLayers[li].info.z;
    sd = procGraphEvaluateGeometrySdf(seLayerGraphEntry(li), graphIndex, seed, q);
    return !(isnan(sd) || isinf(sd));
}

// Modify the current combined field F by every enabled geometric layer.
// Coordinates come from the shared SurfaceMappingContext so World, Object,
// Triplanar and Surface (field-safe normal projection) modes are available in
// geometry-only modules as well as shading. Graph masks and Graph-driven
// geometric layers are first-class here; finite/absent results fail safe.
float seApplyGeometryLayers(int material, uint node, vec3 p, float F) {
    if (!seMaterialGeometryActive(material)) return F;
    uvec4 stackHeader = seStackHeader(material);
    const uint offset = stackHeader.x;
    const uint count = min(stackHeader.y, uint(surfaceEffectLayers.length()));
    vec3 baseNormal = rmNodeNormal(node, p);
    if (dot(baseNormal, baseNormal) < 1.0e-12) baseNormal = vec3(0.0, 1.0, 0.0);
    baseNormal = normalize(baseNormal);
    const float nodePixelWorld = 0.0; // field resolution is carried by Lipschitz/cell bounds
    for (uint k = 0u; k < count; ++k) {
        const int li = int(offset + k);
        if (li < 0 || li >= int(surfaceEffectLayers.length())) break;
        if (seLayerModeInt(li) != SE_MODE_GEOMETRIC) continue;
        const int type = int(seLayerType(li));
        const vec4 spatial = surfaceEffectLayers[li].spatial;
        const vec4 params = surfaceEffectLayers[li].params;
        const vec4 geometry = surfaceEffectLayers[li].geometry;
        const float intensity = max(params.x, 0.0);
        if (intensity <= 0.0) continue;
        const SurfaceMappingContext mapCtx = surfBuildMappingContext(
            p, baseNormal, seLayerSpace(li), nodePixelWorld);
        float pixelQ = 0.0;
        const vec3 q = surfLayerPatternCoord(li, mapCtx, 1.0, pixelQ);
        const int maskType = seLayerMaskType(li);
        // Graph-driven geometry and Graph masks share one static Graph
        // evaluator call site (slot 0 = layer Graph or mask Graph, slot 1 =
        // mask Graph when both are Graph-backed). Keeping one call site stops
        // the inliner from duplicating the bounded node interpreter.
        const bool graphGeometry = type == SE_TYPE_GRAPH;
        const bool graphMask = maskType == SE_MASK_GRAPH;
        int graphIndex[2] = int[2](-1, -1);
        if (graphGeometry) graphIndex[0] = seLayerGraph(li);
        else if (graphMask) graphIndex[0] = seLayerMaskGraph(li);
        if (graphGeometry && graphMask) graphIndex[1] = seLayerMaskGraph(li);
        float graphResult[2] = float[2](1.0, 1.0);
        bool graphValid[2] = bool[2](true, true);
        for (int gi = 0; gi < 2; ++gi) {
            if (graphIndex[gi] < 0) continue;
            graphValid[gi] = seEvaluateLayerGraphGeometry(
                li, graphIndex[gi], q, graphResult[gi]);
        }
        float featureScale = 0.5;
        float coverage = 1.0;
        if (graphGeometry) {
            if (!graphValid[0]) continue;
            // Graph geometry is a bounded signed displacement derived from
            // its structural SDF, never a raw unbounded SDF added to F.
            coverage = 1.0;
        } else {
            coverage = sePatternCoverage(li, q, baseNormal, pixelQ,
                                         featureScale);
        }
        const float graphSd = graphResult[0];
        float maskDistance = -1.0;
        float maskCoverage = 1.0;
        if (maskType != SE_MASK_NONE) {
            if (graphMask) {
                const int resultSlot = graphGeometry ? 1 : 0;
                if (graphValid[resultSlot]) {
                    const float maskSd = graphResult[resultSlot];
                    maskDistance = maskSd +
                        (surfaceEffectLayers[li].maskParams.z - 0.5);
                    maskCoverage = seCoverageFromDistance(
                        maskDistance, surfaceEffectLayers[li].maskParams.w,
                        pixelQ);
                } else {
                    maskCoverage = 0.0;
                }
            } else {
                SurfaceEffectMaskSample ms = seMaskEvaluate(
                    maskType, q, p, baseNormal,
                    surfaceEffectLayers[li].maskShape,
                    surfaceEffectLayers[li].maskParams,
                    surfaceEffectLayers[li].direction,
                    surfaceEffectLayers[li].orientation,
                    surfaceEffectLayers[li].maskExtra,
                    surfaceEffectLayers[li].info.z, pixelQ);
                maskDistance = ms.distance;
                maskCoverage = ms.coverage;
            }
            coverage *= maskCoverage;
        }
        coverage = clamp(coverage, 0.0, 1.0);
        if (isnan(coverage) || isinf(coverage) || coverage <= 1.0e-6) continue;
        const float depth = geometry.x;
        const float maxBound = max(geometry.y, 1.0e-5);
        const float smoothness = max(surfaceEffectLayers[li].geometry2.x, 1.0e-5);
        const int op = seLayerGeoOperation(li);
        const bool smoothCsg = op == SE_GEO_SMOOTH_UNION ||
                               op == SE_GEO_SMOOTH_INTERSECTION ||
                               op == SE_GEO_SMOOTH_SUBTRACTION;
        if (smoothCsg && maskType != SE_MASK_NONE) {
            const float dWorld = maskDistance * seLayerPatternToWorld(li);
            if (isnan(dWorld) || isinf(dWorld)) continue;
            const float k = max(smoothness * 1.5, 0.001);
            if (op == SE_GEO_SMOOTH_UNION) {
                F = seSmoothMin(F, dWorld, k);
            } else if (op == SE_GEO_SMOOTH_INTERSECTION) {
                F = seSmoothMax(F, dWorld, k);
            } else {
                F = seSmoothMax(F, -dWorld, k);
            }
            continue;
        }
        float delta;
        if (type == SE_TYPE_GRAPH) {
            delta = clamp(-graphSd * 1.65, -1.0, 1.0) * depth * intensity * coverage;
            delta = clamp(delta, -maxBound, maxBound);
        } else {
            delta = clamp(depth * intensity * coverage, -maxBound, maxBound);
        }
        if (isnan(delta) || isinf(delta)) continue;
        if (op == SE_GEO_SMOOTH_CARVE) {
            float d = abs(delta);
            F = seSmoothMax(F, F + d, smoothness);
        } else if (op == SE_GEO_SMOOTH_PROTRUDE) {
            float d = abs(delta);
            F = seSmoothMin(F, F - d, smoothness);
        } else {
            // Displace: signed depth (+ recesses, - protrudes).
            F += delta;
        }
    }
    return F;
}

#endif // OCTREE_STADIUM_COMPACT_SHADE
#endif // OCTREE_SURFACE_EFFECT_FIELD_GLSL
