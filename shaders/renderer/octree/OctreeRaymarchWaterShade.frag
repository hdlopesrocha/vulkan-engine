#version 460

// ── Octree SDF raymarcher: water shading pass ──────────────────────────────
// Companion to OctreeRaymarchShade.frag: the solid shading pipeline compiles
// solid-only (primary solid shading, shadow march, GI and opacity layers);
// this pipeline compiles water-only (interface normal, wind swell, refraction
// and reflection SDF lobes + water composition). Splitting the two heavy paths
// into separate specialised pipelines keeps each shader's call graph small,
// which is essential on RADV where the monolithic combined module's cold
// compile/optimization used to consume many gigabytes of RAM.
//
// Both passes read the same set-3 hit record + visibility map, use the same
// layout/push constants, have depth test and depth write disabled, and discard
// pixels owned by the other path, so their writes are disjoint.

#include "../../includes/octree/RaymarchPrelude.glsl"

layout(set = 3, binding = 0) uniform sampler2D hitRecordPosT;
layout(set = 3, binding = 1) uniform sampler2D hitRecordNormalNode;
layout(set = 3, binding = 2) uniform sampler2D hitRecordMeta;

#define OCTREE_WATER_ONLY_SHADE 1
#include "../../includes/octree/RaymarchShadeBody.glsl"

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 posT = texelFetch(hitRecordPosT, px, 0);
    vec4 normalNode = texelFetch(hitRecordNormalNode, px, 0);
    vec4 meta = texelFetch(hitRecordMeta, px, 0);
    if (meta.z < 0.5) discard;

    vec3 hitPos = posT.xyz;
    float nearestT = posT.w;
    vec3 nearestNormal = normalNode.xyz;
    uint nearestNode = uint(normalNode.w + 0.5);
    uint nearestRoot = uint(meta.x + 0.5);
    int nearestBrush = int(meta.y);

    rmDebugIterations = int(meta.w + 0.5);

    if (ubo.debugMode == DEBUG_MODE_PRIMARY_MARCH_ITERATIONS) {
        float t = clamp(float(rmDebugIterations) / 1024.0, 0.0, 1.0);
        vec3 heat = mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 0.0),
                        clamp(t * 2.0, 0.0, 1.0));
        heat = mix(heat, vec3(1.0, 0.0, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
        outColor = vec4(heat, 1.0);
        return;
    }

    vec2 extent = max(pc.viewport.xy, vec2(1.0));
    vec2 ndc = gl_FragCoord.xy / extent * 2.0 - 1.0;
    vec4 farPoint = ubo.invViewProjection * vec4(ndc, 1.0, 1.0);
    if (abs(farPoint.w) < 1e-8) discard;
    vec3 ro = ubo.viewPosition;
    vec3 rd = normalize(farPoint.xyz / farPoint.w - ro);

    rmShadeResolvedHit(ro, rd, hitPos, nearestT, nearestNode, nearestRoot,
                       nearestBrush, nearestNormal);
}
