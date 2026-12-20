#version 460

// ── Octree SDF raymarcher: experimental Shared Virtual SDF Octree trace ────
// Separate optional trace module selected only when the experimental SVSO
// feature or one of its diagnostic views is requested. It compiles the same
// traversal as OctreeRaymarchTrace.frag plus the procedural virtual hierarchy
// (shaders/includes/octree/VirtualSdfOctree.glsl) and writes the identical
// three-attachment hit record contract so the normal solid/water shading
// pipelines consume it unchanged.
//
// The normal flat/procedural trace modules do not include VirtualSdfOctree.glsl
// and are not changed by the experiment. The virtual recurrence is bounded and
// uses the existing exact march as its unresolved-leaf fallback.
#define OCTREE_NO_DIFFUSE_GI 1
#define SURFACE_MAPPING_DISABLED 1
#define OCTREE_PROCEDURAL_GEOMETRY_ONLY 1
#define OCTREE_NO_TRANSPORT_DEBUG 1
#define OCTREE_VIRTUAL_SDF_OCTREE 1
#define OCTREE_NO_HIT_STACK 1

#include "../../includes/octree/VirtualSdfDebugModes.glsl"
#include "../../includes/octree/RaymarchPrelude.glsl"
#include "../../includes/octree/RaymarchPrimary.glsl"

layout(location = 0) out vec4 outHitPosT;      // xyz = world position (or debug color), w = t
layout(location = 1) out vec4 outHitNormalNode; // xyz = geometric normal, w = node index
layout(location = 2) out vec4 outHitMeta;      // x = root, y = material, z = flags, w = iterations

const float RM_HIT_RECORD_FLAG_HIT = 1.0;
const float RM_HIT_RECORD_FLAG_VIRTUAL_DEBUG = 2.0;

void main() {
    vec2 extent = max(pc.viewport.xy, vec2(1.0));
    vec2 ndc = gl_FragCoord.xy / extent * 2.0 - 1.0;

    vec4 farPoint = ubo.invViewProjection * vec4(ndc, 1.0, 1.0);
    if (abs(farPoint.w) < 1e-8) discard;

    vec3 ro = ubo.viewPosition;
    vec3 rd = normalize(farPoint.xyz / farPoint.w - ro);

    float nearestT = 1.0e30;
    uint nearestNode = 0u;
    uint nearestRoot = 0u;
    int nearestBrush = RAYMARCH_DISCARD_BRUSH;
    vec3 nearestNormal = vec3(0.0);
    bool hit = rmTraversePrimary(ro, rd, nearestT, nearestNode, nearestRoot,
                                 nearestBrush, nearestNormal);

    // Opt-in detailed counters are flushed once per camera ray (hit or miss).
    rmVsoFlushStats();

    // SVSO diagnostic views render a full-screen per-ray visualization: the
    // record's first attachment carries the debug colour and meta.z = 2 marks
    // it for pass-through in the shading passes (a miss still writes a pixel so
    // hierarchy coverage is visible over the whole screen).
    if (ubo.debugMode >= DEBUG_MODE_VIRTUAL_SDF_DEPTH &&
        ubo.debugMode <= DEBUG_MODE_VIRTUAL_SDF_BOUNDS_UNAVAILABLE) {
        vec3 hitPos = hit ? ro + rd * nearestT : ro;
        vec4 col = rmVsoDebugColor(ro, rd, hit, hitPos, nearestNode, nearestT,
                                   ubo.debugMode);
        outHitPosT = vec4(col.rgb, hit ? nearestT : 1.0);
        outHitNormalNode = vec4(0.0, 0.0, 0.0,
                                hit ? float(nearestNode) : 0.0);
        // Root 0 is a solid root in every terrain table; the dedicated debug
        // display pipeline owns these pixels, and the solid-root marker keeps
        // the unchanged water shading module from accepting them.
        outHitMeta = vec4(0.0, float(nearestBrush),
                          RM_HIT_RECORD_FLAG_VIRTUAL_DEBUG,
                          float(rmDebugIterations));
        // Pass the LESS depth test against the cleared 1.0 attachment so the
        // full-screen diagnostic is visible for hits and misses alike.
        gl_FragDepth = 0.0;
        return;
    }

    if (!hit) discard;

    vec3 hitPos = ro + rd * nearestT;
    vec4 clip = ubo.viewProjection * vec4(hitPos, 1.0);
    gl_FragDepth = rmHitDepth(clip);

    outHitPosT = vec4(hitPos, nearestT);
    outHitNormalNode = vec4(nearestNormal, float(nearestNode));
    outHitMeta = vec4(float(nearestRoot), float(nearestBrush),
                      RM_HIT_RECORD_FLAG_HIT, float(rmDebugIterations));
}
