#version 460

// ── Octree SDF raymarcher: dormant legacy single-pass module ───────────────
// NOT built and NOT loaded by the renderer. The shipped path is the split pair
// OctreeRaymarchTrace.frag -> OctreeRaymarchShade.frag /
// OctreeRaymarchWaterShade.frag. The march-telemetry debug views use
// OctreeRaymarchTelemetry.frag, a march-only module that never includes
// RaymarchShadeBody.glsl. This file is kept only as the source reference for
// the pre-split full march+shading path; `make shaders` excludes it, and the
// renderer logs and skips terrain instead of compiling a monolithic fallback.
// Do not restore it as a fallback: its RADV cold compile dominated host memory
// and time (>10 GiB RSS, minutes).
//
// Depth contract of the historical shader: a hit writes gl_FragDepth, a miss
// discards (no colour, no depth).

// Kept for source parity with the historical monolith. The telemetry module
// defines the same macro to compile GI out of its march-only build.
#define OCTREE_NO_DIFFUSE_GI 1

#include "../../includes/octree/RaymarchPrelude.glsl"
#include "../../includes/octree/RaymarchField.glsl"
#include "../../includes/octree/RaymarchHitRing.glsl"
#include "../../includes/octree/RaymarchDebugHelpers.glsl"
#include "../../includes/octree/RaymarchRootSchedule.glsl"
#include "../../includes/octree/RaymarchRefine.glsl"
#include "../../includes/octree/RaymarchHitAccept.glsl"
#include "../../includes/octree/RaymarchHitResolve.glsl"
#include "../../includes/octree/RaymarchCompactTrace.glsl"
#include "../../includes/octree/RaymarchGI.glsl"
#include "../../includes/octree/RaymarchShadow.glsl"
#include "../../includes/octree/RaymarchWaterSurface.glsl"
#include "../../includes/octree/RaymarchSolidRoots.glsl"
#include "../../includes/octree/RaymarchPrimary.glsl"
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
    gl_FragDepth = rmHitDepth(clip);

    rmShadeResolvedHit(ro, rd, hitPos, nearestT, nearestNode, nearestRoot,
                       nearestBrush, nearestNormal);
}
