#version 460

// ── Octree SDF raymarcher: traversal pass (R1 pass 1) ───────────────────────
// Marches the octree exactly like the original single-pass shader (the same
// rmTraversePrimary in RaymarchPrelude.glsl) and writes:
//
//   * gl_FragDepth for the accepted hit (unchanged depth contract: the water
//     pass, the composite and the droplet pass keep their solid-depth input;
//     a miss discards, so it writes neither depth nor colour), and
//   * a compact per-pixel hit record into three RGBA32F colour attachments
//     (48 B/px, every field at full float precision):
//
//       location 0  hitPos.xyz, t            (float)
//       location 1  normal.xyz, node index   (float; node < 2^24 is exact)
//       location 2  root index, material, flags, march iterations
//
//     flags bit 0 = HIT. The attachment set is CLEARed to 0 by the pass
//     loadOp, so a discarded (miss) pixel reads back flags = 0 in pass 2 and
//     also discards there. meta.w carries the accepted primary march's
//     iteration count (rmDebugIterations): the shading pass restores it for the
//     primary-step heat view (DEBUG_MODE_PRIMARY_MARCH_ITERATIONS), which is
//     why that view runs the split pair. No spare channel remains; do not widen
//     the record without a new attachment.
//
// No shading, no ring blend, no shadow ray and no water work runs here:
// everything except the march, the hit acceptance and the depth write is in
// OctreeRaymarchShade.frag.
//
// The record's `normal` is the accepted geometric normal that rmHitAllowed()
// returned for this exact hit (the displaced/CSG normal for solids, the
// trilinear interface normal for water), so pass 2 does not recompute it.

// Pass 1 only marches; it never shades, so it never launches bounce rays.
// The procedural geometry-only path is enough here: the trace never evaluates
// the shading-only procedural fBm/albedo evaluator.
#define OCTREE_NO_DIFFUSE_GI 1
#define SURFACE_MAPPING_DISABLED 1
#define OCTREE_PROCEDURAL_GEOMETRY_ONLY 1
#define OCTREE_NO_TRANSPORT_DEBUG 1
// The trace never consumes the hit-time ancestor stack; omit the dead copy.
#define OCTREE_NO_HIT_STACK 1
// The traversal module never shades, launches secondary rays or resolves hit
// rings; compile those prelude sections out to keep the trace SPIR-V compact.
#define OCTREE_TRACE_ONLY 1

#include "../../includes/octree/RaymarchPrelude.glsl"
#include "../../includes/octree/RaymarchPrimary.glsl"

layout(location = 0) out vec4 outHitPosT;      // xyz = world position, w = t
layout(location = 1) out vec4 outHitNormalNode; // xyz = geometric normal, w = node index
layout(location = 2) out vec4 outHitMeta;      // x = root, y = material, z = flags, w = march iterations

const float RM_HIT_RECORD_FLAG_HIT = 1.0;
const float RM_HIT_RECORD_FLAG_DYNAMIC_HIT = 3.0;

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
    const bool staticHit = rmTraversePrimary(ro, rd, nearestT, nearestNode,
                                             nearestRoot, nearestBrush,
                                             nearestNormal);
    // Dynamic SDF scene layer: query the separate analytic SDF body list for
    // any closer hit; the nearest of static octree + dynamic wins.
    const RmDynHit dynHit = rmDynamicIntersect(
        ro, rd, 0.0, staticHit ? nearestT : 1.0e30, 96, true);
    const bool dynamicHit = dynHit.hit && (!staticHit || dynHit.t < nearestT);
    if (!staticHit && !dynamicHit)
        discard;
    float recordFlags = RM_HIT_RECORD_FLAG_HIT;
    if (dynamicHit) {
        nearestT = dynHit.t;
        nearestNode = dynHit.body;
        nearestRoot = 0u;
        nearestBrush = dynHit.material;
        nearestNormal = dynHit.normal;
        recordFlags = RM_HIT_RECORD_FLAG_DYNAMIC_HIT;
        rmDebugIterations = 0;
    }

    vec3 hitPos = ro + rd * nearestT;
    // Same depth expression and clamp as the single-pass shader: pass 2 must
    // not touch the depth attachment, so this is the only depth write. The
    // clamp stays strictly below the cleared 1.0 miss sentinel so the pinned
    // depth-rejection test in the shading passes accepts even far-plane hits.
    vec4 clip = ubo.viewProjection * vec4(hitPos, 1.0);
    gl_FragDepth = rmHitDepth(clip);

    // float(node) is exact for every storable node index (NODE_CAP = 524288,
    // well below 2^24); root/material/flags are small integers. Storing them as
    // floats keeps all three attachments the same RGBA32F format and avoids
    // NaN payload round-trips through a uint attachment.
    // meta.w is the accepted march's step count: rmMarchRoot sets
    // rmDebugIterations on the same acceptance paths that produce (t, node,
    // root, brush, normal), so the record and the counter describe one hit.
    // The step count is at most primarySteps - 1 (<= 1023), exactly
    // representable in the RGBA32F channel.
    outHitPosT = vec4(hitPos, nearestT);
    outHitNormalNode = vec4(nearestNormal, float(nearestNode));
    outHitMeta = vec4(float(nearestRoot), float(nearestBrush),
                      recordFlags, float(rmDebugIterations));
}
