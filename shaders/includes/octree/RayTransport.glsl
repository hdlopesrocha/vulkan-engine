// ── Unified incremental ray transport: policy and accumulation helpers ─────
//
// Shared by the octree traversal and both split shading modules. This file is
// deliberately pure: no march, shadow, GI or shading functions are called from
// here, so the driver cannot clone a heavy ray body through a helper. Spatial
// traversal lives in RaymarchPrelude.glsl (explicit stack, root scheduler,
// events); this file is the transport policy layered on top of those events:
//
//   bit 0 (1u)  unified traversal      shared root scheduling / incremental
//                                      stack descent for secondary rays
//   bit 1 (2u)  adaptive medium        bounded adaptive atmosphere integration
//                                      in PostProcessRenderer
//   bit 2 (4u)  interval merging       coalesced empty/solid cell skips in the
//                                      primary traversal
//   bit 3 (8u)  contribution-aware     weighted secondary rejection and
//                                      transmittance-bounded early termination
//
// The flags are runtime values (push constant pc.transportFlags for the octree
// shaders, UniformObject::rayTransport.x for the post composite), so A/B runs
// select any combination without compiling a second shader variant.

#ifndef OCTREE_RAY_TRANSPORT_GLSL
#define OCTREE_RAY_TRANSPORT_GLSL

const uint RM_TRANSPORT_UNIFIED = 1u;
const uint RM_TRANSPORT_ADAPTIVE_MEDIUM = 2u;
const uint RM_TRANSPORT_INTERVAL_MERGE = 4u;
const uint RM_TRANSPORT_CONTRIBUTION = 8u;
const uint RM_TRANSPORT_ALL = 15u;

bool rmTransportFlag(uint bit) {
    return (pc.transportFlags & bit) != 0u;
}
bool rmTransportUnified() {
    return rmTransportFlag(RM_TRANSPORT_UNIFIED);
}
bool rmTransportIntervalMerge() {
    return rmTransportFlag(RM_TRANSPORT_INTERVAL_MERGE);
}
bool rmTransportContribution() {
    return rmTransportFlag(RM_TRANSPORT_CONTRIBUTION);
}

// Contribution budget (clamped once more in the push-constant uploader; the
// shader clamp keeps a stale/malformed size-safe constant bounded).
float rmTransportContributionEpsilon() {
    return clamp(pc.transportContributionEpsilon, 0.0, 0.05);
}

// Optional per-pixel debug counters. They are updated only while one of the
// transport debug views is active so the normal production path pays no
// instrumentation writes. Trace/telemetry modules define
// OCTREE_NO_TRANSPORT_DEBUG to compile the diagnostics out completely (no
// shading or debug dispatch runs there).
#ifdef OCTREE_NO_TRANSPORT_DEBUG
bool rmTransportDebugActive() { return false; }
#else
bool rmTransportDebugActive() {
    int m = ubo.debugMode;
    return m == DEBUG_MODE_TRANSPORT_LAYERS ||
           m == DEBUG_MODE_TRANSPORT_CONTRIBUTION ||
           m == DEBUG_MODE_TRANSPORT_TRAVERSAL;
}

int rmTransportLayerCount = 0;
int rmTransportTerminations = 0;
int rmTransportRejections = 0;
float rmTransportRemainingT = 1.0;
#endif

// Conservative secondary-ray rejection predicate. A/B (no contribution flag)
// reproduces the historical visibilityWeightEpsilon test exactly; E lifts the
// threshold to max(visibilityWeightEpsilon, contribution epsilon). NaN fails
// safe (conservative, no rejection).
bool rmTransportRejectWeight(float weight) {
    if (isnan(weight)) return false;
    float eps = pc.visibilityWeightEpsilon;
    if (rmTransportContribution()) {
        eps = max(eps, rmTransportContributionEpsilon());
    }
    return weight <= eps;
}

// Front-to-back (straight colour, coverage) accumulation state shared by the
// primary solid layer chain and the water secondary-lobe layer chains:
//   C' = C + T * alpha * layerColor,  A' = A + T * alpha,  T = 1 - A.
// The helpers intentionally do NOT premultiply/divide to a compositing
// convention; the solid chain divides by A at finalization, while the water
// lobe chain adds its own background tail.
float rmTransportTransmittance(float opacity) {
    return max(1.0 - opacity, 0.0);
}

void rmTransportAddLayer(inout vec3 accumColor, inout float accumOpacity,
                         vec3 layerColor, float alpha,
                         out float layerWeight, out float remainingT) {
    alpha = clamp(alpha, 0.0, 1.0);
    float t = rmTransportTransmittance(accumOpacity);
    layerWeight = t * alpha;
    accumColor += layerWeight * layerColor;
    accumOpacity = min(accumOpacity + layerWeight, 1.0);
    remainingT = rmTransportTransmittance(accumOpacity);
}

// Common termination predicate. With E enabled the remaining transmittance
// bound is included: once T <= contribution epsilon the next layer (or the
// continuation ray) can change the pixel by at most epsilon of its radiance.
bool rmTransportTerminated(float accumOpacity, float alpha) {
    if (alpha >= 0.9999) return true;
    if (accumOpacity >= pc.opacityThreshold) return true;
    if (rmTransportContribution() &&
        rmTransportTransmittance(accumOpacity) <= rmTransportContributionEpsilon()) {
        return true;
    }
    return false;
}

vec4 rmTransportFinalizeSolid(vec3 accumColor, float accumOpacity) {
    if (accumOpacity <= 1.0e-6) return vec4(0.0);
    return vec4(accumColor / max(accumOpacity, 1.0e-5), accumOpacity);
}

#endif // OCTREE_RAY_TRANSPORT_GLSL
