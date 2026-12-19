// ── Ray visibility map, opacity accumulation and early termination ─────────
//
// Shared per-pixel visibility record used by the octree SDF raymarcher and all
// of its ray-generation paths (primary, reflection, refraction, shadows and
// diffuse GI). Included by RaymarchPrelude.glsl after the push-constant block
// so the octree entry points (OctreeRaymarchTrace, OctreeRaymarchShade and the
// single-pass OctreeRaymarch) all execute the same visibility predicate.
//
// Set 3 bindings:
//   binding 3 = per-frame RayVisibilityPixel[] storage buffer (8 B/px)
//   binding 4 = opt-in statistics counter buffer (fixed 128 uint words)
//
// The record is deliberately compact:
//   uvec2.x  depthBits  float bits of the nearest resolved primary hit t
//                        (+inf when unresolved/miss), updated with atomicMin
//   uvec2.y  packed     bits  0..15 opacity Q16 (0..65535 -> [0,1])
//                        bits 16..17 state (0 UNRESOLVED, 1 OPAQUE,
//                                           2 TRANSPARENT, 3 TERMINATED)
//                        bits 18..25 per-class resolved mask (8 classes)
//                        bits 26..31 reserved flags
//
// All stateWord updates use an atomic compare-and-swap loop; every ray class
// owns its own mask bit. Camera-ray depth is never compared against secondary
// ray axes: secondary rejection uses only the class bit and the call-site
// remaining contribution weight.
#ifndef RAY_VISIBILITY_GLSL
#define RAY_VISIBILITY_GLSL

layout(std430, set = 3, binding = 3) buffer RayVisibilityBuffer {
    uvec2 rvmPixels[];
};

layout(std430, set = 3, binding = 4) buffer RayVisibilityStatsBuffer {
    uint rvmStats[];
};

// Helper-lane shading in the split shade pass: non-owning lanes execute the
// full shading call graph with a valid stand-in record so quad derivatives and
// implicit texture LODs stay defined, but their visibility-map writes must be
// suppressed so they cannot change the owning pixel's state.
bool rvHelperInvocation = false;

// PushConstant::visibilityFlags bits (mirrors OctreeRaymarchRenderer).
const uint RV_EXEC_FLAG_VISIBILITY = 8u;  // bit 3: visibility/opacity active
const uint RV_EXEC_FLAG_STATS      = 16u; // bit 4: GPU counters enabled

// Visibility states (bits 16..17 of the packed state word).
const uint RV_STATE_UNRESOLVED  = 0u;
const uint RV_STATE_OPAQUE      = 1u;
const uint RV_STATE_TRANSPARENT = 2u;
const uint RV_STATE_TERMINATED  = 3u;

// Ray classes (independent resolved bits 18..25).
const uint RV_CLASS_PRIMARY     = 0u;
const uint RV_CLASS_REFLECTION  = 1u;
const uint RV_CLASS_REFRACTION  = 2u;
const uint RV_CLASS_SHADOW      = 3u;
const uint RV_CLASS_GI          = 4u;
const uint RV_CLASS_WATER_SHADOW = 5u;
const uint RV_CLASS_SECONDARY   = 6u;
const uint RV_CLASS_COUNT       = 8u;

const uint RV_OPACITY_MASK = 0xFFFFu;
const uint RV_ZERO_DEPTH_BITS = 0x7F800000u; // +infinity float bits

// Statistics layout (8 counters per class, global counters after 64).
const uint RV_STAT_GENERATED        = 0u;
const uint RV_STAT_REJECTED         = 1u;
const uint RV_STAT_ENTERED          = 2u;
const uint RV_STAT_TERMINATED       = 3u;
const uint RV_STAT_STEPS            = 4u;
const uint RV_STAT_STRIDE           = 8u;
const uint RV_STAT_GLOBAL_TESTS     = 64u;
const uint RV_STAT_GLOBAL_OPACITY   = 65u;
const uint RV_STAT_GLOBAL_REJECT_W  = 66u;
const uint RV_STAT_GLOBAL_REJECT_S  = 67u;
// Unified ray transport optional counters (same opt-in stats gate as above;
// all writes stay behind rvmStatsEnabled()).
const uint RV_STAT_TRANSPORT_LAYERS     = 68u;
const uint RV_STAT_TRANSPORT_TERMINATED = 69u;
const uint RV_STAT_TRANSPORT_REJECT_W   = 70u;
const uint RV_STAT_TRANSPORT_EVENTS     = 71u;
const uint RV_STAT_TRANSPORT_MEDIUM     = 72u;
// Traversal attribution counters live at words 80..100 (see RaymarchPrelude).
const uint RV_STAT_BUFFER_UINTS     = 128u;

// Current ray class for step/termination counters (invocation-local).
uint rvRayStatClass = RV_CLASS_PRIMARY;

bool rvmEnabled() {
    return (pc.visibilityFlags & RV_EXEC_FLAG_VISIBILITY) != 0u;
}

bool rvmStatsEnabled() {
    return rvmEnabled() && (pc.visibilityFlags & RV_EXEC_FLAG_STATS) != 0u;
}

uint rvmPixelIndex() {
    int w = max(int(pc.viewport.x), 1);
    int h = max(int(pc.viewport.y), 1);
    ivec2 p = clamp(ivec2(gl_FragCoord.xy), ivec2(0), ivec2(w - 1, h - 1));
    return uint(p.y) * uint(w) + uint(p.x);
}

uint rvmPackWord(uint opacityQ16, uint state, uint mask, uint flags) {
    return (opacityQ16 & 0xFFFFu) |
           ((state & 3u) << 16) |
           ((mask & 0xFFu) << 18) |
           ((flags & 0x0Fu) << 26);
}

uint rvmWordState(uint w) { return (w >> 16) & 3u; }
uint rvmWordMask(uint w) { return (w >> 18) & 0xFFu; }
uint rvmWordOpacityQ16(uint w) { return w & 0xFFFFu; }
float rvmWordOpacity(uint w) {
    return float(w & 0xFFFFu) * (1.0 / 65535.0);
}

uint rvmLoadWord(uint idx) {
    // Atomic read (returns the old value without changing the word).
    return atomicOr(rvmPixels[idx].y, 0u);
}

void rvmStatAdd(uint index, uint value) {
    if (rvHelperInvocation || !rvmStatsEnabled()) return;
    if (index < RV_STAT_BUFFER_UINTS) atomicAdd(rvmStats[index], value);
}

void rvmStatStep() {
    if (rvHelperInvocation || !rvmStatsEnabled()) return;
    atomicAdd(rvmStats[rvRayStatClass * RV_STAT_STRIDE + RV_STAT_STEPS], 1u);
}

void rvmStatGenerated(uint cls) {
    if (rvHelperInvocation || !rvmStatsEnabled()) return;
    atomicAdd(rvmStats[cls * RV_STAT_STRIDE + RV_STAT_GENERATED], 1u);
}

void rvmStatRejected(uint cls) {
    if (rvHelperInvocation || !rvmStatsEnabled()) return;
    atomicAdd(rvmStats[cls * RV_STAT_STRIDE + RV_STAT_REJECTED], 1u);
}

void rvmStatEntered(uint cls) {
    if (rvHelperInvocation || !rvmStatsEnabled()) return;
    atomicAdd(rvmStats[cls * RV_STAT_STRIDE + RV_STAT_ENTERED], 1u);
}

void rvmStatTerminated(uint cls) {
    if (rvHelperInvocation || !rvmStatsEnabled()) return;
    atomicAdd(rvmStats[cls * RV_STAT_STRIDE + RV_STAT_TERMINATED], 1u);
}

void rvmInitPixel(uint idx) {
    if (rvHelperInvocation || !rvmEnabled()) return;
    // Every pixel is owned by one fragment invocation in the fullscreen pass.
    // Exchange is used anyway so the write is well-defined under atomics.
    atomicExchange(rvmPixels[idx].x, RV_ZERO_DEPTH_BITS);
    atomicExchange(rvmPixels[idx].y,
                   rvmPackWord(0u, RV_STATE_UNRESOLVED, 0u, 0u));
}

void rvmSetPrimaryDepth(uint idx, float t) {
    if (rvHelperInvocation || !rvmEnabled()) return;
    if (!(t > 0.0) || isnan(t) || isinf(t)) return;
    atomicMin(rvmPixels[idx].x, floatBitsToUint(t));
}

void rvmMarkClassResolved(uint idx, uint cls) {
    if (rvHelperInvocation || !rvmEnabled()) return;
    if (cls >= RV_CLASS_COUNT) return;
    atomicOr(rvmPixels[idx].y, 1u << (18u + cls));
}

void rvmMarkPrimaryMiss(uint idx) {
    if (rvHelperInvocation || !rvmEnabled()) return;
    uint oldW;
    uint next;
    do {
        oldW = rvmLoadWord(idx);
        uint oq = rvmWordOpacityQ16(oldW);
        uint mask = rvmWordMask(oldW) | (1u << RV_CLASS_PRIMARY);
        uint newW = rvmPackWord(oq, RV_STATE_TERMINATED, mask,
                                (oldW >> 26) & 0x0Fu);
        next = atomicCompSwap(rvmPixels[idx].y, oldW, newW);
    } while (next != oldW);
}

void rvmMarkTerminated(uint idx) {
    if (rvHelperInvocation || !rvmEnabled()) return;
    uint oldW;
    uint next;
    do {
        oldW = rvmLoadWord(idx);
        uint oq = rvmWordOpacityQ16(oldW);
        uint mask = rvmWordMask(oldW) | (1u << RV_CLASS_PRIMARY);
        uint newW = rvmPackWord(oq, RV_STATE_TERMINATED, mask,
                                (oldW >> 26) & 0x0Fu);
        next = atomicCompSwap(rvmPixels[idx].y, oldW, newW);
    } while (next != oldW);
}

// Front-to-back primary opacity accumulation: A' = A + (1 - A) * alpha.
// The state resolves to OPAQUE for a fully opaque sample and to TERMINATED
// when the configured opacity threshold is reached. Updates are race-free via
// atomic compare-and-swap.
float rvmAccumulatePrimaryOpacity(uint idx, float alpha) {
    if (rvHelperInvocation) return 1.0;
    if (!rvmEnabled()) return 1.0;
    alpha = clamp(alpha, 0.0, 1.0);
    float result = 0.0;
    uint oldW;
    uint next;
    do {
        oldW = rvmLoadWord(idx);
        uint oldQ = rvmWordOpacityQ16(oldW);
        float oldA = float(oldQ) * (1.0 / 65535.0);
        uint oldState = rvmWordState(oldW);
        uint mask = rvmWordMask(oldW);
        float newA = clamp(oldA + (1.0 - oldA) * alpha, 0.0, 1.0);
        uint newQ = uint(clamp(newA * 65535.0 + 0.5, 0.0, 65535.0));
        uint newState = oldState;
        if (oldState == RV_STATE_UNRESOLVED ||
            oldState == RV_STATE_TRANSPARENT) {
            if (alpha >= 0.9999) {
                newState = RV_STATE_OPAQUE;
                mask |= (1u << RV_CLASS_PRIMARY);
            } else if (newA >= pc.opacityThreshold) {
                newState = RV_STATE_TERMINATED;
                mask |= (1u << RV_CLASS_PRIMARY);
            } else {
                newState = RV_STATE_TRANSPARENT;
            }
        }
        uint newW = rvmPackWord(newQ, newState, mask,
                                (oldW >> 26) & 0x0Fu);
        result = newA;
        if (rvmStatsEnabled()) atomicAdd(rvmStats[RV_STAT_GLOBAL_OPACITY], 1u);
        next = atomicCompSwap(rvmPixels[idx].y, oldW, newW);
    } while (next != oldW);
    return result;
}

// Mandatory pre-march visibility test. Returns true when the ray must be
// discarded with zero marching steps. `weight` is the call-site contribution
// weight (remaining primary transmittance * surface opacity * lobe/light
// weight). `primarySpace` is true only for camera-ray / continuation tests;
// secondary classes never consult the camera depth field.
bool rvmTestRay(uint idx, uint cls, float weight, bool primarySpace,
                float tStart) {
    if (!rvmEnabled()) return false;
    rvmStatGenerated(cls);
    rvmStatAdd(RV_STAT_GLOBAL_TESTS, 1u);
    uint w = rvmLoadWord(idx);
    uint state = rvmWordState(w);
    uint mask = rvmWordMask(w);
    bool reject = false;

    if (cls < RV_CLASS_COUNT && (mask & (1u << cls)) != 0u) {
        reject = true;
        rvmStatAdd(RV_STAT_GLOBAL_REJECT_S, 1u);
    } else if (rmTransportRejectWeight(weight)) {
        // Zero or sub-epsilon contribution: the denied colour change is
        // bounded by the configured contribution epsilon. The E transport
        // flag lifts the epsilon through the same shared predicate.
        reject = true;
        rvmStatAdd(RV_STAT_GLOBAL_REJECT_W, 1u);
        if (rmTransportContribution())
            rvmStatAdd(RV_STAT_TRANSPORT_REJECT_W, 1u);
    } else if (primarySpace) {
        if (state == RV_STATE_OPAQUE || state == RV_STATE_TERMINATED) {
            reject = true;
            rvmStatAdd(RV_STAT_GLOBAL_REJECT_S, 1u);
        } else if (state == RV_STATE_UNRESOLVED) {
            // A depth entry without an accepted opaque/terminated state is
            // not a proof of occlusion; continue conservatively.
            reject = false;
        } else if (tStart > 0.0) {
            // Continuation from behind a transparent layer is allowed; the
            // stored depth is the nearest surface, not an occluding opaque
            // plane, so no depth rejection is applied to TRANSPARENT.
            reject = false;
        }
    }
    if (reject) {
        rvmStatRejected(cls);
#ifndef OCTREE_NO_TRANSPORT_DEBUG
        if (rmTransportDebugActive()) ++rmTransportRejections;
#endif
        return true;
    }
    return false;
}

#endif // RAY_VISIBILITY_GLSL
