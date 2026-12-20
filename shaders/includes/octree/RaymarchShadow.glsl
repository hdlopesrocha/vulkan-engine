#ifndef OCTREE_RAYMARCH_SHADOW_GLSL
#define OCTREE_RAYMARCH_SHADOW_GLSL

// LOD-locked SDF shadow ray operation.
#include "RaymarchPrelude.glsl"
#include "RaymarchField.glsl"
#include "RaymarchRootSchedule.glsl"

// Shadow-ray rejection box. The shadow field skips dynamic snow (see
// rmShadowFieldPass), so the box only expands solid roots by the material
// displacement bound and clamps to the root node cube. Using this single
// definition in the caller's interval schedule and inside rmShadowMarchRoot
// removes the duplicate slab test and the snow-expanded over-estimate.
void rmShadowRootTestBox(uint root, out vec3 mn, out vec3 mx) {
    const uint node = rmRoots[root].node;
    const vec3 cubeMin = rmNodeMin(node);
    const vec3 cubeMax = cubeMin + vec3(rmNodeSize(node));
    const vec3 b = vec3(max(ubo.displacementMaxBound, 0.0));
    mn = max(rmRoots[root].surfaceMin.xyz - b, cubeMin);
    mx = min(rmRoots[root].surfaceMax.xyz + b, cubeMax);
}


// ── LOD-locked SDF shadow march ───────────────────────────────────────────
// The primary march's effective LOD is the node whose trilinear field produced
// the accepted surface hit (rmInheritedLodSize). A shadow ray must evaluate
// that SAME cell size everywhere along its path:
//
//   * the descent gate is `nodeSize > inheritedCellSize`, with no dependence
//     on ray distance, screen-space error, pixel footprint or camera distance;
//   * once a cell reaches the inherited size its field is sampled directly and
//     the traversal never descends below it (no independent refinement);
//   * a node that is already coarser than the inherited size is never replaced
//     by an available finer child, so the ray cannot switch representations;
//   * when the hierarchy has no stored cell at the inherited size (leaf above
//     it, pruned/non-surface child, cross-layer level mismatch), the region is
//     sampled with the coarsest field that actually exists and
//     rmShadowDebugMissingLod is raised. This is the explicit, visible
//     fallback mandated by the LOD contract — never a silent substitution.
//
// The field expression, material resolution, displacement, corner-sentinel
// handling and conservative stepping are the same helpers the primary march
// uses, so a shadow sample evaluates exactly the same geometric representation.
//
// Cost bounds (all inside the same LOD contract):
//   * tMax is the per-ray distance bound (min(ubo.shadowMaxDistance, far plane,
//     last SOLID root exit on the ray)); the box test and every child interval
//     are clipped to it, so the march stops at the bound instead of sampling
//     past it;
//   * stepBudget is derived from the per-ray distance bound / lodCell by the
//     caller (the uniform is the cap), so short/coarse rays retire after
//     proportionally fewer cells;
//   * the horizon test in the loop proves "no sign change before the root's
//     interval end" from the field's own conservative lower bound and ends the
//     root immediately.
bool rmShadowMarchRoot(uint root, vec3 ro, vec3 rd, vec3 invRd, float tMax,
                       float lodCell, float biasDist, int stepBudget,
                       float softness, bool haveRootInterval,
                       float rootT0, float rootT1,
                       out float occlT, inout float visibility) {
    occlT = 0.0;

    // Reuse the caller's already-computed displacement-only interval when the
    // shadow exact-opt flag is active; otherwise re-test the local root box
    // (reference behavior). Shadows skip snow, so no snow expansion is used.
    float t0, t1;
    if (haveRootInterval && (pc.flags & RM_FLAG_SHADOW_EXACT) != 0u) {
        t0 = rootT0;
        t1 = rootT1;
    } else {
        vec3 boxMin, boxMax;
        rmShadowRootTestBox(root, boxMin, boxMax);
        if (!rmRayBoxInv(boxMin, boxMax - boxMin, ro, invRd, t0, t1))
            return false;
    }
    t1 = min(t1, tMax);
    float t = max(t0, 0.0);
    if (t >= t1) return false;

    uint stackNode[RM_MAX_STACK];
    float stackExit[RM_MAX_STACK];
    int depth = 0;
    uint node = root;
    float nodeExit = t1;

    // Exact cell-size comparison tolerance. The octree subdivides by exact
    // powers of two, so equality is the common case; the tolerance only covers
    // float round-off from the stored cube sizes.
    float lodTol = max(lodCell * 1.0e-3, 1.0e-5);

    // Carry-forward sample (exact intra-ray reuse, matching rmMarchRoot):
    // each positive step evaluates the field at tNext and the next iteration
    // samples the same node at the same t again. Reuse that exact value when
    // neither the node nor the parameter changed; the equality test is the
    // only validity condition needed.
    uint scNode = 0xFFFFFFFFu;
    float scT = -1.0;
    float scD = 0.0;
    float scBase = 0.0;
    float scMax = 0.0;
    float scLip = 1.0;
    float scClear = 0.0;
    bool scCsg = false;

    for (int iter = 0; iter < RM_SHADOW_STEPS; ++iter) {
        if (iter >= stepBudget) break;
        ++rmDebugShadowSteps;
        rvmStatStep();
        if (t >= tMax) return false;
        if (t >= nodeExit) {
            if (depth == 0) return false;
            --depth;
            node = stackNode[depth];
            nodeExit = stackExit[depth];
            continue;
        }

        vec3 p = ro + rd * t;
        float nodeSize = rmNodeSize(node);
        // Per-ray distance bound: the root interval was clipped to tMax above
        // and every child interval is min()'d with its parent's, so `nodeExit`
        // -- and therefore the next step -- never reaches past the shadow
        // distance. A cell that starts beyond tMax is never entered (the
        // `t >= tMax` test at the loop head), so occluders past the bound are
        // simply outside the ray.
        float cellExit = nodeExit;
        const bool coarser = nodeSize > lodCell + lodTol;
        const bool finer = nodeSize < lodCell - lodTol;

        // Fixed-LOD descent: only the inherited cell size decides whether the
        // traversal may enter a child. There is deliberately no `t`-dependent
        // term here.
        bool descend = !rmNodeIsLeaf(node) && coarser;
        if (descend) {
            vec3 mn = rmNodeMin(node);
            float nudge, tn, childSize;
            vec3 pn, childMin;
            int slot;
            rmChildCellAt(mn, nodeSize, t, ro, rd, nudge, tn, pn,
                          childSize, childMin, slot);
            float c1;
            if (rmChildCellExit(
                    pn, childMin, childSize, rd, invRd,
                    (pc.flags & RM_FLAG_FAST_CHILD_EXIT) != 0u, c1)) {
                cellExit = min(nodeExit, tn + c1);
            } else {
                t = min(t + nudge, nodeExit);
                continue;
            }

            if (childSize < lodCell - lodTol) {
                // The root's hierarchy cannot represent the inherited cell size
                // (different layer root / mixed level). Do not refine
                // independently; sample this node and flag the missing LOD.
                rmShadowDebugMissingLod = 1;
            } else {
                int child = rmNodeChild(node, slot);
                if (child >= 0) {
                    if (depth < RM_MAX_STACK) {
                        stackNode[depth] = node;
                        stackExit[depth] = nodeExit;
                        ++depth;
                        node = uint(child);
                        nodeExit = cellExit;
                        continue;
                    }
                    // Stack exhausted: keep the parent's field for this child
                    // interval (flagged, as in the primary march).
                    rmShadowDebugMissingLod = 1;
                } else if (rmNodeChildPruned(node, slot)) {
                    // Pruned surface child: the primary march samples the
                    // parent's trilinear field over this interval. Same sample,
                    // same explicit flag.
                    rmShadowDebugMissingLod = 1;
                } else {
                    int childType = rmNodeChildType(node, slot);
                    if (childType != RM_TYPE_SURFACE) {
                        int brush = rmCachedBrush(node);
                        const bool shadowExact =
                            (pc.flags & RM_FLAG_SHADOW_EXACT) != 0u;
                        bool displaced = shadowExact
                            ? (brushIsValid(brush) && rmDisplacementActive(brush))
                            : (snowActive() ||
                               (brushIsValid(brush) && rmDisplacementActive(brush)));
                        // A confined secondary-SDF CSG (intersection or
                        // subtraction) cannot cross the primary isosurface from
                        // outside: max(base, secondary) and max(base, -secondary)
                        // both keep base's positive sign when base > 0. An
                        // all-outside (Empty) child therefore holds no caster
                        // even though the material is "displaced", and it may be
                        // skipped exactly. Without this, every shadow ray leaving
                        // the surface fell back to the parent's coarse trilinear
                        // field, whose interpolation error could dip negative
                        // just outside the visible surface and produce
                        // pixel-scale false self-shadowing on the noise-pattern
                        // CSG scenes.
                        bool emptySkip = childType == RM_TYPE_EMPTY &&
                            brushIsValid(brush) && rmCsgConfinedToBase(brush);
                        bool displacedSkip = false;
                        float shadowDispBound = 0.0;
                        if (displaced && !emptySkip && brushIsValid(brush) &&
                            !rmSecondaryCsgActive(brush)) {
                            if (shadowExact) {
                                shadowDispBound =
                                    rmDisplacementBoundForMaterial(brush);
                                displacedSkip = rmCanSkipDisplacedChild(
                                    node, childType, childMin, childSize,
                                    shadowDispBound, 0.0);
                            } else {
                                shadowDispBound =
                                    rmDisplacementBoundForMaterial(brush) +
                                    (snowActive() ? snowHeightBound() : 0.0);
                                displacedSkip = rmCanSkipDisplacedChild(
                                    node, childType, childMin, childSize,
                                    shadowDispBound, 0.0);
                            }
                        }
                        if (!displaced || emptySkip || displacedSkip) {
                            if (childType == RM_TYPE_SOLID) {
                                // The unbumped field is entirely inside this
                                // child (the primary march skips it because no
                                // isosurface can cross it). Entering it means the
                                // ray has already crossed the visible surface.
                                occlT = t;
                                return true;
                            }
                            // Empty: no isosurface can cross. Skip exactly.
                            t = max(cellExit, t + nudge);
                            if (rmTransportIntervalMerge()) {
                                // Bounded sibling skip coalescing as in the
                                // primary march. Non-displaced empty cells are
                                // always exact; displaced empty cells must also
                                // pass the same conservative skip test.
                                const int mergeBudget =
                                    int(min(pc.transportMediumSteps, 8u));
                                for (int merge = 0; merge < mergeBudget; ++merge) {
                                    if (t >= nodeExit || t >= tMax) break;
                                    float tm = t + nudge;
                                    if (tm >= nodeExit) break;
                                    vec3 pm = ro + rd * tm;
                                    vec3 localM = (pm - mn) / max(nodeSize, 1.0e-8);
                                    ivec3 cellM = clamp(ivec3(floor(localM * 2.0)),
                                                        ivec3(0), ivec3(1));
                                    int slotM = cellM.x * 4 + cellM.y * 2 + cellM.z;
                                    int childM = rmNodeChild(node, slotM);
                                    if (childM >= 0 || rmNodeChildPruned(node, slotM)) break;
                                    int childTypeM = rmNodeChildType(node, slotM);
                                    if (childTypeM != RM_TYPE_EMPTY) break;
                                    vec3 childMinM = mn + vec3(cellM) * childSize;
                                    if (displaced) {
                                        bool emptySkipM = brushIsValid(brush) &&
                                            rmCsgConfinedToBase(brush);
                                        bool displacedSkipM = false;
                                        if (!emptySkipM && brushIsValid(brush) &&
                                            !rmSecondaryCsgActive(brush)) {
                                            displacedSkipM = rmCanSkipDisplacedChild(
                                                node, childTypeM, childMinM,
                                                childSize, shadowDispBound, 0.0);
                                        }
                                        if (!emptySkipM && !displacedSkipM) break;
                                    }
                                    float c1m;
                                    if (!rmChildCellExit(
                                            pm, childMinM, childSize, rd, invRd,
                                            (pc.flags & RM_FLAG_FAST_CHILD_EXIT) != 0u,
                                            c1m))
                                        break;
                                    t = max(min(nodeExit, tm + c1m), tm);
                                }
                            }
                            continue;
                        }
                        // Displacement can move the surface across the border,
                        // exactly as in the primary march: keep sampling the
                        // parent field. Coarser than the inherited LOD by one
                        // level; flag it explicitly.
                        rmShadowDebugMissingLod = 1;
                    } else {
                        // Surface child without a stored record (table cap or
                        // missing index): the primary fallback samples the
                        // parent field. Same explicit fallback.
                        rmShadowDebugMissingLod = 1;
                    }
                }
            }
        }

        if (coarser || finer) {
            // Reached a leaf above the inherited LOD, a pruned/non-surface
            // fallback, or a cross-layer level mismatch. The flag makes this
            // visible to the debug views; the sample still uses the only field
            // that exists in the region.
            rmShadowDebugMissingLod = 1;
            rmShadowDebugLodMismatch = 1;
        }

        int material = rmCachedBrush(node);
        // Tolerance follows the cell actually sampled (the inherited LOD in
        // the normal case, the explicit fallback cell in a missing-LOD region).
        float eps = max(nodeSize * 2.0e-3, 1.0e-4);
        float fieldT = t;
        bool outerContinue = false;
        float nearField = -1.0;
        // One rmFieldExLip() call site covers both the current sample and the
        // next step sample. The NIR inliner expands a callee per static site,
        // so the previous two sites duplicated the complete field evaluator.
        for (int samplePhase = 0; samplePhase < 2; ++samplePhase) {
            float baseD;
            float maxDisp;
            float lip;
            float clearance;
            bool csgD;
            float d;
            if (samplePhase == 0 && node == scNode && t == scT) {
                // Exact reuse: same node, same parameter, same field expression.
                d = scD;
                baseD = scBase;
                maxDisp = scMax;
                lip = scLip;
                clearance = scClear;
                csgD = scCsg;
            } else {
                d = rmFieldExLip(node, ro + rd * fieldT, material, false,
                                 baseD, maxDisp, csgD, lip, clearance);
            }
            if (samplePhase == 0) {
                if (isnan(d)) {
                    d = 1.0;
                    lip = 1.0;
                    clearance = 0.0;
                } // defensive
                if (d <= 0.0) {
                    // A lifted origin can still sample inside the receiver's
                    // own cell: the trilinear reconstruction is not a distance
                    // field and can be negative over a broad patch at the
                    // inherited LOD. Near the origin, skip the whole owning
                    // cell instead of re-testing inside the same false-negative
                    // region; only a negative sample beyond that first cell
                    // counts as an occluder.
                    if (t <= biasDist * 1.5) {
                        float tAdvance = min(cellExit,
                                             t + max(biasDist * 2.0, nodeSize));
                        if (tAdvance > t) {
                            t = tAdvance;
                            outerContinue = true;
                            break;
                        }
                    }
                    occlT = t;
                    return true;
                }
                // Conservative stepping approaches a smooth zero set
                // asymptotically (dt = eta * d / L < d / |slope|), so a shadow
                // ray that truly enters a solid approaches the surface without
                // ever sampling a negative value. A sample in the cell-scaled
                // acceptance band is therefore tested by the next step: if
                // the field keeps decreasing the ray is converging on a front
                // crossing (occluded); if it increases the ray is leaving the
                // surface (receiver or grazing miss). This uses only the field
                // values, so displaced/CSG fields behave like the base field.
                nearField = (d <= eps && t > biasDist * 1.5) ? d : -1.0;
                // Occlusion is proven by the field sign above, the converging
                // acceptance band below, or a sign change at the next sample.
                // Soft-shadow penumbra estimate (IQ-style): the closest
                // approach of the ray to the field bounds the visibility.
                if (softness > 0.0 &&
                    t > max(biasDist * 4.0, eps * 4.0)) {
                    visibility = min(visibility,
                                     softness * d / max(t, 1.0e-4));
                }
                // Conservative step, identical to the primary march's field
                // rule: eta * clearance / lip from rmFieldExLip.
                float stepLen =
                    RM_STEP_ETA * clearance / max(lip, 1.0e-6);
                if (csgD && baseD > 0.0 && rmCsgConfinedToBase(material)) {
                    float confined = RM_STEP_ETA * baseD /
                                     max(rmNodeLipBound(node), 1.0e-6);
                    if (confined > stepLen) stepLen = confined;
                }
                stepLen = rmClampToMaterialCell(material, node, p, rd, t,
                                                stepLen);
                float safeSpan = stepLen;
                if (!coarser && !isnan(safeSpan) && !isinf(safeSpan) &&
                    t + safeSpan >= t1)
                    return false;

                float tNext = min(t + stepLen, cellExit);
                if (!(tNext > t)) {
                    float tAdvance = min(
                        t + max(1.0e-7 * max(1.0, abs(t)), 1.0e-9), nodeExit);
                    if (!(tAdvance > t)) return false;
                    t = tAdvance;
                    outerContinue = true;
                    break;
                }
                fieldT = tNext;
            } else {
                if (isnan(d)) {
                    d = -1.0;
                } else {
                    scNode = node;
                    scT = fieldT;
                    scD = d;
                    scBase = baseD;
                    scMax = maxDisp;
                    scLip = lip;
                    scClear = clearance;
                    scCsg = csgD;
                }
                // Any sign change or inside sample occludes. The shadow does
                // not need the primary's exact crossing position.
                if (d <= 0.0) {
                    if (fieldT <= biasDist * 1.5) {
                        t = fieldT;
                        outerContinue = true;
                        break;
                    }
                    occlT = fieldT;
                    return true;
                }
                // Converging acceptance band: the sample was already within
                // the primary hit epsilon and the field decreased over the
                // conservative step, so the ray is entering the front face.
                if (nearField >= 0.0 && d < nearField) {
                    occlT = fieldT;
                    return true;
                }
                t = fieldT;
            }
        }
        if (outerContinue) continue;
    }
    return false;
}

// Primary-hit sun shadow: march the SOLID layer roots from the shaded point
// toward the light using the inherited primary-hit LOD. Returns 1.0 when the
// light is blocked, 0.0 when it is visible (the convention used by
// shadeSolidSurface). No raster CSM term is sampled: terrain shadows are
// evaluated against the same octree representation that rendered the surface.
float solidShadowTraceRange(vec3 p, vec3 n, vec3 l, float rangeLimit,
                            uint rayClass, float visibilityWeight,
                            float softness, out int shadowHint) {
    shadowHint = 0;
    if (ubo.shadowsEnabled == 0u) return 0.0;

    vec3 toSun = normalize(l);
    float ndl = max(dot(n, toSun), 0.0);
    // A surface facing away from the sun cannot receive direct light; skip the
    // shadow ray entirely (same early-out as the shared shading path).
    if (ndl <= 0.01) return 1.0;

    // Mandatory visibility test before entering the shadow march loop. A
    // rejected shadow contributes the unshadowed value (0.0 in this
    // convention) and executes zero marching steps.
    rvRayStatClass = rayClass;
    if (rvmTestRay(rvmPixelIndex(), rayClass, visibilityWeight, false, 0.0)) {
        return 0.0;
    }
    rvmStatEntered(rayClass);

    // Inherited LOD: exactly the cell size of the node that produced the hit.
    // rmInheritedLodSize is written before shading (camera march, water bed or
    // reflection ray). No distance/screen-space term is consulted here.
    const float lodCell = max(rmInheritedLodSize, 1.0e-4);
    rmShadowDebugPrimaryLod = lodCell;
    rmShadowDebugMissingLod = 0;
    rmShadowDebugLodMismatch = 0;
    rmDebugShadowSteps = 0;
    rmDebugShadowT = 0.0;

    // Bias in world units: a fraction of the inherited cell size (local SDF
    // sampling resolution) plus the material's displacement amplitude. This
    // scales with the actual representation instead of a fixed world offset.
    // The primary hit can be accepted up to rmHitEpsilon() OUTSIDE the
    // trilinear zero set (and marginally inside it after refinement), so the
    // origin must clear that residual band: one cell epsilon is exactly the
    // band the camera march accepts, and a single-epsilon lift could still
    // sample inside. Four hit-epsilons is a small fraction of a cell (0.8%)
    // while safely clearing the accepted residual without visible peter-panning.
    float eps = max(lodCell * 2.0e-3, 1.0e-4);
    float bias = max(eps * 4.0,
                     max(fragDisplacementBound * 0.05, fragShadowBias));
    // Coarse inherited cells have a trilinear reconstruction whose gradient
    // can dip below zero away from the visible surface; a sub-percent bias
    // leaves contact cells self-shadowing in broad blocks. Use a small
    // fraction of the inherited cell as the floor.
    bias = max(bias, lodCell * 0.05);
    // The field skips the snow shell during the shadow pass, so the snow hit
    // p is already above the base terrain by the local snow depth. Starting
    // there (rather than at the inverse-mapped base point, which can land
    // marginally below the trilinear surface) keeps the origin outside the
    // base field on every slope.
    vec3 ro = p + n * bias + toSun * (bias * 0.05);
    vec3 rd = toSun;
    vec3 invRd = vec3(rmInvComp(rd.x), rmInvComp(rd.y), rmInvComp(rd.z));

    float maxT = rangeLimit;
    if (!(maxT > 0.0)) {
        maxT = max(ubo.farPlane, 1.0);
    }

    // Front-to-back root intervals among SOLID roots only: water is
    // transparent and must not cast an opaque shadow.
    RmRootInterval iv[RM_MAX_ROOTS];
    int ivCount = 0;
    // Farthest SOLID exit along the ray. Past it no solid root contains the
    // ray at all, so it is a hard per-ray distance bound (it can only be
    // shorter than ubo.shadowMaxDistance) and the natural scale for the step
    // budget below. The rejection box is the same conservative one the march
    // itself samples: the stored surface AABB, expanded by the global
    // displacement bound while displacement can move the surface outside its
    // stored cells (rmRootTestBox).
    const bool shadowExact = (pc.flags & RM_FLAG_SHADOW_EXACT) != 0u;
    float rayEnd = 0.0;
    const uint sortedRoots = min(pc.rootCount, uint(RM_MAX_ROOTS));
    for (uint i = 0u; i < sortedRoots; ++i) {
        if (rmRoots[i].kind != 0u || !rmRootVisible(i)) continue;
        vec3 testMin, testMax;
        if (shadowExact) rmShadowRootTestBox(i, testMin, testMax);
        else rmRootTestBox(i, testMin, testMax);
        float t0, t1;
        if (!rmRayBoxInv(testMin, testMax - testMin, ro, invRd, t0, t1)) continue;
        // Roots whose interval starts beyond the distance bound are dropped
        // here (and again in the fallback list below and in the march itself,
        // which clips every interval to its tMax argument).
        if (t1 <= 0.0 || t0 >= maxT) continue;
        rayEnd = max(rayEnd, min(t1, maxT));
        rmInsertRootInterval(iv, ivCount, i, t0, t1);
    }

    // Per-ray shadow distance. Inside this the march is unchanged; beyond it
    // there is no SOLID geometry on the ray, so clipping every interval to it
    // cannot hide an occluder. Roots past the interval-sort budget are marched
    // in table order and their extents are not known yet, so the full maxT is
    // kept in that (rare) case.
    float rayLimit = (pc.rootCount > sortedRoots) ? maxT : min(rayEnd, maxT);

    // Distance-scaled step budget (R2). A ray that is only `rayLimit` long and
    // samples the inherited `lodCell` can need about rayLimit / lodCell cells;
    // the margin covers the hierarchy descent/pops and retries. The near field
    // (small lodCell) therefore keeps the full budget, while distant hits with
    // coarse cells and rays that leave the layers early retire much sooner.
    // ubo.shadowMaxSteps stays the hard cap (and wins when it is smaller), and
    // the sampled cell size stays exactly `lodCell`: only the number of samples
    // changes, never the LOD contract.
    const int stepCap = clamp(int(ubo.shadowMaxSteps), 1, RM_SHADOW_STEPS);
    const int scaledBudget = int(ceil(rayLimit / max(lodCell, eps))) +
                             RM_SHADOW_DESCENT_MARGIN;
    const int stepBudget = min(stepCap, max(RM_SHADOW_MIN_STEPS, scaledBudget));

    float visibility = 1.0;
    // Sorted intervals first, then the roots past the sorting budget in table
    // order: one rmShadowMarchRoot call site for both lists (the driver clones
    // each call site, and the shadow march body is one of the largest blocks in
    // the shader).
    const int shadowCount = ivCount + int(pc.rootCount - sortedRoots);
    rmShadowFieldPass = true;
#ifdef OCTREE_SDF_COMPRESSION
    const uint shadowPrevRoot = rmCompressedRoot;
#endif
    for (int k = 0; k < shadowCount; ++k) {
        uint root;
        float t0, t1;
        if (k < ivCount) {
            root = iv[k].root;
            t0 = iv[k].t0;
            t1 = iv[k].t1;
            if (t0 >= rayLimit) continue;
        } else {
            root = uint(k - ivCount) + sortedRoots;
            if (rmRoots[root].kind != 0u || !rmRootVisible(root)) continue;
            vec3 testMin, testMax;
            if (shadowExact) rmShadowRootTestBox(root, testMin, testMax);
            else rmRootTestBox(root, testMin, testMax);
            if (!rmRayBoxInv(testMin, testMax - testMin, ro, invRd, t0, t1)) continue;
            if (t1 <= 0.0 || t0 >= rayLimit) continue;
        }
        float occlT;
#ifdef OCTREE_SDF_COMPRESSION
        rmCompressedRoot = root;
#endif
        if (rmShadowMarchRoot(root, ro, rd, invRd, rayLimit, lodCell,
                              bias, stepBudget, softness, shadowExact,
                              t0, t1, occlT, visibility)) {
            rmDebugShadowT = occlT;
            rvmStatTerminated(rayClass);
            rmShadowFieldPass = false;
#ifdef OCTREE_SDF_COMPRESSION
            rmCompressedRoot = shadowPrevRoot;
#endif
            return 1.0;
        }
    }
    rmShadowFieldPass = false;
#ifdef OCTREE_SDF_COMPRESSION
    rmCompressedRoot = shadowPrevRoot;
#endif
    float staticOccl = clamp(1.0 - visibility, 0.0, 1.0);
    // Dynamic SDF scene layer: analytic wall/fragments/sphere cast shadows on
    // the static octree and receive them; skip the shaded body itself.
    float dynamicOccl = rmDynamicOccluded(
        p + n * bias + toSun * (bias * 0.05), toSun, maxT,
        rmDynamicShadowSkipBody) ? 1.0 : 0.0;
    return max(staticOccl, dynamicOccl);
}

// Directional-sun wrapper: same march bounded by the scene shadow distance.
float solidShadowTrace(vec3 p, vec3 n, vec3 l, uint rayClass,
                       float visibilityWeight, out int shadowHint) {
    float maxT = (ubo.shadowMaxDistance > 0.0)
        ? min(ubo.shadowMaxDistance, max(ubo.farPlane, 1.0))
        : max(ubo.farPlane, 1.0);
    return solidShadowTraceRange(p, n, l, maxT, rayClass, visibilityWeight,
                                 ubo.shadowSoftness, shadowHint);
}

#endif // RAYMARCHSHADOW_GLSL
