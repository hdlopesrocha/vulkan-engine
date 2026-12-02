#version 460

// ── Octree SDF raymarcher: single-pass fallback ─────────────────────────────
// The full march AND the shading in one fragment. R1 splits the shipped path
// into OctreeRaymarchTrace.frag (march -> hit record + depth) and
// OctreeRaymarchShade.frag (hit record -> final colour); this pipeline is kept
// for the debug views that read march-local telemetry which is deliberately
// not part of the 32-byte hit record:
//
//   DEBUG_MODE_DISPLACEMENT_MAGNITUDE  (rmDebugDisplacement)
//   DEBUG_MODE_DISPLACEMENT_BOUNDS     (rmDebugDisplacement)
//   DEBUG_MODE_DISPLACEMENT_ITERATIONS (rmDebugIterations)
//   DEBUG_MODE_DISPLACEMENT_STEP       (rmDebugStep)
//   DEBUG_MODE_DISPLACEMENT_RESIDUAL   (rmDebugResidual)
//
// The renderer selects this pipeline for exactly those modes
// (OctreeRaymarchRenderer::needsMarchTelemetry); every other view, including
// the water branch and the remaining octree debug views, runs the split pair.
// Both paths share RaymarchPrelude.glsl + RaymarchShadeBody.glsl, so the
// shading code cannot drift between them.
//
// Depth contract (unchanged): a hit writes gl_FragDepth, a miss discards (no
// colour, no depth).

#include "../../includes/octree/RaymarchPrelude.glsl"
#include "../../includes/octree/RaymarchShadeBody.glsl"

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

    vec3 hitPos = ro + rd * nearestT;
    vec4 clip = ubo.viewProjection * vec4(hitPos, 1.0);
    gl_FragDepth = (clip.w > 1e-6) ? clamp(clip.z / clip.w, 0.0, 1.0) : 1.0;

    rmShadeResolvedHit(ro, rd, hitPos, nearestT, nearestNode, nearestRoot,
                       nearestBrush, nearestNormal);
}
