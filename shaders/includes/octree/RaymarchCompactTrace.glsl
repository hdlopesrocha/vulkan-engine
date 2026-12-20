#ifndef OCTREE_RAYMARCH_COMPACT_TRACE_GLSL
#define OCTREE_RAYMARCH_COMPACT_TRACE_GLSL

// Compact trilinear indirect/continuation ray trace operation.
#include "RaymarchPrelude.glsl"
#include "RaymarchRootSchedule.glsl"
#include "RaymarchHitRing.glsl"
#include "RaymarchField.glsl"

const int RM_GI_MAX_STEPS = 128;
const int RM_GI_MAX_SAMPLES = 16;

// Trilinear distance of the node containing p (compressed override when a
// compressed scene root covers p; returns the conservative Lipschitz bound).
float rmIndirectDistance(uint node, vec3 p, out float lipBound) {
    lipBound = rmNodeLipBound(node);
#ifdef OCTREE_SDF_COMPRESSION
    if (rmCompressedRoot != 0xFFFFFFFFu) {
        float value, errorBound, compressedLip;
        uint instanceId;
        if (rmCompressedEvaluate(p, value, errorBound, compressedLip,
                                 instanceId)) {
            lipBound = max(lipBound, compressedLip);
            return value;
        }
    }
#endif
    float sdf[8];
    for (int i = 0; i < 8; ++i) sdf[i] = rmNodeSdf(node, i);
    return rmTrilinearSdf(sdf, rmNodeMin(node), rmNodeSize(node), p);
}

// Short nearest-hit compact trace across the visible layer roots. Returns the
// hit in `hitPos`/`hitNode`/`hitRoot`/`hitNormal`; `maxDistance` bounds every
// step. `includeWaterRoots` selects the primary continuation (solid + water)
// instead of the GI solid-only trace. The mandatory rvmTestRay() predicate is
// preserved on both paths, including its primary-space depth/state semantics
// via `rayClass == RV_CLASS_PRIMARY` and `tStart`.
bool rmMarchIndirectRay(vec3 ro, vec3 rd, float maxDistance, int steps,
                        float visibilityWeight, uint rayClass, float tStart,
                        bool acceptStartHits, bool includeWaterRoots,
                        out vec3 hitPos, out uint hitNode, out uint hitRoot,
                        out vec3 hitNormal) {
    hitPos = ro;
    hitNode = RM_INVALID_NODE;
    hitRoot = 0u;
    hitNormal = vec3(0.0);
    rvRayStatClass = rayClass;
    if (rvmTestRay(rvmPixelIndex(), rayClass, visibilityWeight,
                   rayClass == RV_CLASS_PRIMARY, tStart)) {
        return false;
    }
    rvmStatEntered(rayClass);
    vec3 invRd = vec3(rmInvComp(rd.x), rmInvComp(rd.y), rmInvComp(rd.z));
    float bestT = maxDistance;
    bool found = false;
    const uint rootCount = min(pc.rootCount, uint(RM_MAX_ROOTS));
    // Unified traversal (B): sorted root-interval schedule for the compact
    // continuation / GI trace. Kept invocation-local and compact; one eligible
    // root or more than the compact cap keeps the historical order.
    bool unified = rmTransportUnified();
    if (unified) {
        int candidates = 0;
        for (uint r = 0u; r < rootCount; ++r) {
            const bool waterRoot = rmRoots[r].kind == 1u;
            if (waterRoot ? !includeWaterRoots : (rmRoots[r].kind != 0u)) continue;
            if (rmRootVisible(r)) ++candidates;
        }
        if (candidates <= 1 || candidates > RM_SECONDARY_MAX_ROOTS)
            unified = false;
    }
    RmRootInterval iv[RM_SECONDARY_MAX_ROOTS];
    int ivCount = 0;
    if (unified) {
        for (uint r = 0u; r < rootCount; ++r) {
            const bool waterRoot = rmRoots[r].kind == 1u;
            if (waterRoot ? !includeWaterRoots : (rmRoots[r].kind != 0u)) continue;
            if (!rmRootVisible(r)) continue;
            vec3 mn, mx;
            rmRootTestBox(r, mn, mx);
            float t0, t1;
            if (!rmRayBoxInv(mn, mx - mn, ro, invRd, t0, t1)) continue;
            if (t1 <= tStart) continue;
            rmInsertSecondaryRootInterval(iv, ivCount, r, t0, t1);
        }
    }
    const int marchCount = unified ? ivCount : int(rootCount);
#ifdef OCTREE_SDF_COMPRESSION
    const uint indirectPrevRoot = rmCompressedRoot;
#endif
    for (int k = 0; k < marchCount; ++k) {
        uint r;
        float t0, t1;
        if (unified) {
            if (iv[k].t0 >= bestT) break;
            r = iv[k].root;
            t0 = iv[k].t0;
            t1 = iv[k].t1;
        } else {
            r = uint(k);
            const bool isWaterRoot = rmRoots[r].kind == 1u;
            // Solid roots always participate; water roots only for the all-root
            // primary continuation. Unknown kinds are skipped like before.
            if (isWaterRoot ? !includeWaterRoots : (rmRoots[r].kind != 0u)) continue;
            if (!rmRootVisible(r)) continue;
            vec3 mn, mx;
            rmRootTestBox(r, mn, mx);
            if (!rmRayBoxInv(mn, mx - mn, ro, invRd, t0, t1)) continue;
        }
        const bool waterRoot = rmRoots[r].kind == 1u;
#ifdef OCTREE_SDF_COMPRESSION
        rmCompressedRoot = r;
#endif
        float t = max(max(t0, tStart), 0.0);
        float tEnd = min(t1, bestT);
        if (t >= tEnd) continue;
        bool outside = acceptStartHits;
        uint lastNode = RM_INVALID_NODE;
        for (int i = 0; i < steps && t < tEnd; ++i) {
            rvmStatStep();
            vec3 p = ro + rd * t;
            bool nonSurface;
            uint node;
            if (unified && lastNode != RM_INVALID_NODE &&
                rmNodeContains(lastNode, p)) {
                node = rmNodeIsLeaf(lastNode)
                           ? lastNode
                           : rmDescendFrom(lastNode, p, nonSurface);
            } else {
                node = rmFindNodeAtImpl(rmRoots[r].node, p, nonSurface);
            }
            if (node == RM_INVALID_NODE) break;
            lastNode = node;
            float indirectLip;
            float d = rmIndirectDistance(node, p, indirectLip);
            if (isnan(d)) d = 1.0;
            float cell = max(rmNodeSize(node), 1.0e-4);
            float eps = max(cell * 2.0e-3, 1.0e-4);
            // Conservative trilinear step: |grad| <= declared node/compressed lip.
            float triStep = RM_STEP_ETA * abs(d) /
                            max(indirectLip, 1.0e-6);
            if (d <= eps) {
                if (outside) {
                    vec3 n = rmNodeNormal(node, p);
                    bool accept = true;
                    if (waterRoot) {
                        // Same raster-parity visibility gate as rmHitAllowed():
                        // water accepts horizontal top/bottom faces and rejects
                        // the near-vertical NormalBrush volume sides.
                        float nl = length(n);
                        accept = nl > 1.0e-12 && abs(n.y / nl) > 1.0e-3;
                    }
                    if (accept) {
                        hitPos = p;
                        hitNode = node;
                        hitRoot = r;
                        hitNormal = n;
                        bestT = t;
                        found = true;
                        break;
                    }
                    // Rejected water volume side: treat it as a non-surface
                    // and walk the volume interior instead of re-accepting the
                    // same wall on the next step.
                    outside = false;
                    t += max(triStep, 1.0e-7 * max(1.0, abs(t)));
                    continue;
                }
                // Starting behind a transparent surface: step through the
                // solid interior with the conservative absolute-field bound
                // until it emerges, then require a fresh crossing.
                t += max(triStep, 1.0e-7 * max(1.0, abs(t)));
            } else {
                outside = true;
                t += max(triStep, 1.0e-7 * max(1.0, abs(t)));
            }
        }
    }
#ifdef OCTREE_SDF_COMPRESSION
    rmCompressedRoot = indirectPrevRoot;
#endif
    return found;
}

#endif // RAYMARCHCOMPACTTRACE_GLSL
