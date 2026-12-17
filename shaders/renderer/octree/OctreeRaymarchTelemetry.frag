#version 460

// ── Octree SDF raymarcher: march-telemetry debug views ─────────────────────
// Telemetry-only companion to the split trace/shade pair. It runs the same
// primary march (rmTraversePrimary) and writes depth + colour for exactly the
// five displacement diagnostics whose values are invocation-local to the
// march and therefore not carried in the 32-byte hit record:
//
//   DEBUG_MODE_DISPLACEMENT_MAGNITUDE
//   DEBUG_MODE_DISPLACEMENT_BOUNDS
//   DEBUG_MODE_DISPLACEMENT_ITERATIONS
//   DEBUG_MODE_DISPLACEMENT_STEP
//   DEBUG_MODE_DISPLACEMENT_RESIDUAL
//
// It deliberately does not include RaymarchShadeBody.glsl: no solid/water
// shading, shadow ray, GI, hit-ring reconstruction or water composition is
// compiled here, and it never calls rmShadeResolvedHit(). Normal frames always
// run OctreeRaymarchTrace.frag followed by OctreeRaymarchShade.frag /
// OctreeRaymarchWaterShade.frag; the renderer selects this module only for the
// five views above via OctreeRaymarchRenderer::needsMarchTelemetry().
//
// Depth contract matches the trace pass: a solid hit writes gl_FragDepth; a
// miss discards (no colour, no depth). Water hits and any non-telemetry debug
// mode also discard, leaving the cleared colour/sky behind.

// This module marches only; it never shades and never launches bounce rays.
#define OCTREE_NO_DIFFUSE_GI 1
#define SURFACE_MAPPING_DISABLED 1
#define OCTREE_PROCEDURAL_GEOMETRY_ONLY 1
#define OCTREE_NO_TRANSPORT_DEBUG 1

#include "../../includes/octree/RaymarchPrelude.glsl"

layout(location = FRAG_OUT_COLOR) out vec4 outColor;

// Matches RmHitShading::dispBound from rmResolveHitShading() without pulling
// in the hit-ring / material / AO reconstruction that the five views never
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

    // The five diagnostics describe solid terrain displacement. Water hits
    // have no terrain material to diagnose and are skipped; rmTraversePrimary
    // already rejects solid DISCARD_BRUSH cells, kept as a defensive guard.
    const bool isWater = rmRoots[nearestRoot].kind == 1u;
    if (isWater || nearestBrush == RAYMARCH_DISCARD_BRUSH) discard;

    const int material = brushIsValid(nearestBrush) ? nearestBrush : 0;
    const float bound = max(rmTelemetryDisplacementBound(material), 1.0e-6);
    const int mode = ubo.debugMode;

    vec3 color;
    if (mode == DEBUG_MODE_DISPLACEMENT_MAGNITUDE) {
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
        // The renderer routes only the five telemetry views here. Any other
        // mode discards so this pipeline can never impersonate normal shading.
        discard;
    }

    vec3 hitPos = ro + rd * nearestT;
    vec4 clip = ubo.viewProjection * vec4(hitPos, 1.0);
    gl_FragDepth = (clip.w > 1e-6) ? clamp(clip.z / clip.w, 0.0, 1.0) : 1.0;
    outColor = vec4(color, 1.0);
}
