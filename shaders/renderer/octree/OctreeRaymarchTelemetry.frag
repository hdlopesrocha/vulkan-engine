#version 460

// ── Octree SDF raymarcher: march-telemetry debug views ─────────────────────
// Telemetry-only companion to the split trace/shade pair. It runs the same
// primary march (rmTraversePrimary) and writes depth + colour for the thirteen
// displacement/shadow diagnostics whose values are invocation-local to the
// march and therefore not carried in the 48-byte hit record:
//
//   OriginalSdfSurface, DisplacementMagnitude, DisplacementBounds,
//   DisplacedNormals, DisplacementIterations, DisplacementStep,
//   DisplacementResidual, DisplacementShadow, PrimaryLod, ShadowLod,
//   ShadowVisibility, ShadowDistance, ShadowLodMissing.
//
// It deliberately does not include RaymarchShadeBody.glsl: no solid/water
// shading, shadow ray, GI, hit-ring reconstruction or water composition is
// compiled here, and it never calls rmShadeResolvedHit(). Normal frames always
// run OctreeRaymarchTrace.frag followed by OctreeRaymarchShade.frag /
// OctreeRaymarchWaterShade.frag; the renderer selects this module only for the
// views above via OctreeRaymarchRenderer::needsMarchTelemetry().
//
// Depth contract matches the trace pass: a solid hit writes gl_FragDepth; a
// miss discards (no colour, no depth). Water hits and any non-telemetry debug
// mode also discard, leaving the cleared colour/sky behind.

// This module marches only; it never shades and never launches bounce rays.
#define OCTREE_NO_DIFFUSE_GI 1
#define SURFACE_MAPPING_DISABLED 1
#define OCTREE_PROCEDURAL_GEOMETRY_ONLY 1
#define OCTREE_NO_TRANSPORT_DEBUG 1
// The telemetry shelf never consumes the accepted hit's ancestor stack (its
// debug-normal helper falls back to root descent).
#define OCTREE_NO_HIT_STACK 1
// Opt-in traversal attribution counters (words 80..100) live only in this
// diagnostics module so the production trace/shade shaders pay no cost.
#define OCTREE_TRAVERSAL_STATS 1

#include "../../includes/octree/RaymarchPrelude.glsl"
#include "../../includes/octree/RaymarchDebugHelpers.glsl"
#include "../../includes/octree/RaymarchPrimary.glsl"
#include "../../includes/octree/RaymarchShadow.glsl"
#include "../../includes/octree/RaymarchHitResolve.glsl"

layout(location = FRAG_OUT_COLOR) out vec4 outColor;

// Matches RmHitShading::dispBound from rmResolveHitShading() without pulling
// in the hit-ring / material / AO reconstruction that these views never
// read. rmResolveHitShading() computes exactly:
//   csg ? 0.0 : d.maxAbs + (snowActive() ? snowHeightBound() : 0.0)
float rmTelemetryDisplacementBound(int material) {
    if (rmSecondaryCsgActive(material) || rmProceduralCsgActive(material)) return 0.0;
    RmDisplacement d = rmDisplacementParams(material);
    return d.maxAbs + (snowActive() ? snowHeightBound() : 0.0);
}

void main() {
    vec2 extent = max(pc.viewport.xy, vec2(1.0));
    vec2 ndc = gl_FragCoord.xy / extent * 2.0 - 1.0;

    vec4 farPoint = ubo.invViewProjection * vec4(ndc, 1.0, 1.0);
    if (abs(farPoint.w) < 1e-8) discard;

    vec3 ro = ubo.viewPosition;
    vec3 rd = normalize(farPoint.xyz / farPoint.w - ro);

    float nearestT;
    uint nearestNode;
    uint nearestRoot;
    int nearestBrush;
    vec3 nearestNormal;
    if (!rmTraversePrimary(ro, rd, nearestT, nearestNode, nearestRoot,
                           nearestBrush, nearestNormal))
        discard;

    // These diagnostics describe solid terrain displacement/shadow state. Water
    // hits have no terrain material to diagnose and are skipped; rmTraversePrimary
    // already rejects solid DISCARD_BRUSH cells, kept as a defensive guard.
    const bool isWater = rmRoots[nearestRoot].kind == 1u;
    if (isWater || nearestBrush == RAYMARCH_DISCARD_BRUSH) discard;

    const int material = brushIsValid(nearestBrush) ? nearestBrush : 0;
    const float bound = max(rmTelemetryDisplacementBound(material), 1.0e-6);
    const int mode = ubo.debugMode;
    vec3 hitPos = ro + rd * nearestT;
    const bool wantsShadowDebug =
        mode == DEBUG_MODE_DISPLACEMENT_SHADOW ||
        (mode >= DEBUG_MODE_PRIMARY_LOD && mode <= DEBUG_MODE_SHADOW_LOD_MISSING);
    vec3 debugNormal = nearestNormal;
    if (mode == DEBUG_MODE_DISPLACED_NORMALS || wantsShadowDebug) {
        debugNormal = rmDebugSolidNormal(
            rmRoots[nearestRoot].node, nearestNode, material, hitPos, rd,
            nearestNormal);
    }
    float debugShadow = 0.0;
    if (wantsShadowDebug) {
        rmInheritedLodSize = rmNodeSize(nearestNode);
        int shadowHint;
        debugShadow = solidShadowTrace(hitPos, normalize(debugNormal),
                                       normalize(-ubo.lightDirection),
                                       RV_CLASS_SHADOW, 1.0, shadowHint);
    }

    vec3 color;
    if (mode == DEBUG_MODE_ORIGINAL_SDF_SURFACE) {
        vec3 baseN = rmNodeNormal(nearestNode, hitPos);
        color = normalize(baseN) * 0.5 + 0.5;
    } else if (mode == DEBUG_MODE_DISPLACED_NORMALS) {
        color = normalize(debugNormal) * 0.5 + 0.5;
    } else if (mode == DEBUG_MODE_DISPLACEMENT_SHADOW) {
        float steps = clamp(float(rmDebugShadowSteps) / 128.0, 0.0, 1.0);
        color = vec3(steps, debugShadow, 0.0);
    } else if (mode >= DEBUG_MODE_PRIMARY_LOD && mode <= DEBUG_MODE_SHADOW_LOD_MISSING) {
        float shadow = debugShadow;
        float visibility = clamp(1.0 - shadow, 0.0, 1.0);
        float rootSize = max(rmNodeSize(rmRoots[nearestRoot].node), 1.0e-6);
        float primaryLevel = clamp(log2(rootSize /
                                        max(rmShadowDebugPrimaryLod, 1.0e-6)) / 12.0,
                                   0.0, 1.0);
        if (mode == DEBUG_MODE_PRIMARY_LOD) {
            color = rmLodHeat(primaryLevel);
        } else if (mode == DEBUG_MODE_SHADOW_LOD) {
            float ok = (rmShadowDebugLodMismatch == 0) ? 1.0 : 0.0;
            color = vec3(1.0 - ok, ok, 0.0);
        } else if (mode == DEBUG_MODE_SHADOW_VISIBILITY) {
            color = vec3(1.0 - visibility, visibility, 0.0);
        } else if (mode == DEBUG_MODE_SHADOW_DISTANCE) {
            float maxT = (ubo.shadowMaxDistance > 0.0)
                ? ubo.shadowMaxDistance : max(ubo.farPlane, 1.0);
            float t = clamp(rmDebugShadowT / max(maxT, 1.0e-4), 0.0, 1.0);
            color = mix(vec3(0.0, 1.0, 0.2), vec3(1.0, 0.0, 0.0), t);
        } else {
            float missing = (rmShadowDebugMissingLod != 0) ? 1.0 : 0.0;
            color = vec3(missing, 1.0 - missing, 0.0);
        }
    } else if (mode == DEBUG_MODE_DISPLACEMENT_MAGNITUDE) {
        float s = clamp(rmDebugDisplacement / bound, -1.0, 1.0);
        color = (s >= 0.0) ? mix(vec3(0.5), vec3(0.0, 1.0, 0.0), s)
                           : mix(vec3(0.5), vec3(1.0, 0.0, 0.0), -s);
    } else if (mode == DEBUG_MODE_DISPLACEMENT_BOUNDS) {
        // Green: the hit sits inside the conservative |disp| band.
        // Red: outside (the base distance property governs the step).
        float inside = step(abs(rmDebugDisplacement), bound + 1.0e-4);
        color = vec3(1.0 - inside, inside, 0.0);
    } else if (mode == DEBUG_MODE_DISPLACEMENT_ITERATIONS) {
        float t = clamp(float(rmDebugIterations) / 128.0, 0.0, 1.0);
        vec3 heat = mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 0.0),
                        clamp(t * 2.0, 0.0, 1.0));
        color = mix(heat, vec3(1.0, 0.0, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
    } else if (mode == DEBUG_MODE_DISPLACEMENT_STEP) {
        float px = rmDebugStep / max(rmPixelWorldSize(nearestT), 1.0e-6);
        float t = clamp(px / 16.0, 0.0, 1.0);
        vec3 heat = mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 0.0),
                        clamp(t * 2.0, 0.0, 1.0));
        color = mix(heat, vec3(1.0, 0.0, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
    } else if (mode == DEBUG_MODE_DISPLACEMENT_RESIDUAL) {
        float eps = rmHitEpsilon(rmNodeSize(nearestNode), nearestT);
        float t = clamp(rmDebugResidual / max(eps, 1.0e-6), 0.0, 1.0);
        color = mix(vec3(0.0, 1.0, 0.0), vec3(1.0, 0.0, 0.0), t);
    } else {
        // The renderer routes only the telemetry views here. Any other mode
        // discards so this pipeline can never impersonate normal shading.
        discard;
    }

    vec4 clip = ubo.viewProjection * vec4(hitPos, 1.0);
    gl_FragDepth = rmHitDepth(clip);
    outColor = vec4(color, 1.0);
}
