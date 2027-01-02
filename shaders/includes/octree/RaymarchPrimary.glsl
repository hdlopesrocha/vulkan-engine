#ifndef OCTREE_RAYMARCH_PRIMARY_GLSL
#define OCTREE_RAYMARCH_PRIMARY_GLSL

// Primary camera-ray march and traversal operation.
#include "RaymarchPrelude.glsl"
#include "RaymarchField.glsl"
#include "RaymarchRootSchedule.glsl"
#include "RaymarchRefine.glsl"
#include "RaymarchHitAccept.glsl"
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
#ifndef OCTREE_NO_PROCEDURAL_SDF
#include "../../includes/octree/VirtualSdfOctree.glsl"
#endif
#endif

// March one layer root, stopping at tMax. Adaptive descent: the ray is
// confined to the current cell's [t, nodeExit] interval and follows stored
// Surface children. Empty and Solid children are skipped (neither can contain
// an isosurface crossing); only node-cap-pruned Surface children fall back to
// the parent trilinear field. Within a cell the field is sphere-traced with the
// node's cached 1/Lipschitz bound (0.5 safety factor when no payload is
// available) and a sign-change bisection refines the crossing. Discarded
// (underground / -Y NormalBrush) surfaces are skipped and the march continues.
// tMax is the nearest hit already found by an earlier root: it clamps the root
// box exit and aborts the loop as soon as the ray reaches it, so a root ordered
// behind a hit costs only its AABB test. Exact: the caller only passes a hit
// distance produced by the same field, and a first crossing at or beyond it can
// never be the nearest.
// Primary-active trace budget ceiling (Trace.frag / telemetry). The legacy
// 1024 clamp exhausted rays crossing a dense 32 m Earth maximum-tier patch; the
// shading modules keep their own continuation clamp unchanged.
const int RM_PRIMARY_MAX_STEPS = 16384;

bool rmMarchRoot(uint root, vec3 ro, vec3 rd, vec3 invRd,
                 float tMax, bool haveRootInterval, float rootT0, float rootT1,
                 float tStart,
                 out uint hitNode, out float hitT, out int hitBrush,
                 out vec3 hitNormal, bool waterRoot, int stepBudget) {
    hitNormal = vec3(0.0);
    float t0, t1;
    if (haveRootInterval) {
        // The caller already tested the root's conservative rejection box
        // (displacement/tessellation active) with the same invRd.
        t0 = rootT0;
        t1 = rootT1;
    } else if (!rmRayBoxInv(rmNodeMin(root), rmNodeSize(root), ro, invRd, t0, t1)) {
        rmCount(RM_COUNTER_EARLY_ROOTS);
        return false;
    }
    t1 = min(t1, tMax);
    // Continuation rays start behind the accepted transparent hit. The loop
    // still uses the absolute field so a solid interior is traversed by its
    // distance bound until the next front crossing or the root exit.
    float t = max(max(t0, tStart), 0.0);
    if (t >= t1) {
        rmCount(RM_COUNTER_EARLY_ROOTS);
        return false;
    }
    rmCount(RM_COUNTER_ROOT_MARCHES);
    rmCount(RM_COUNTER_NODE_VISITS);

    uint stackNode[RM_MAX_STACK];
    float stackExit[RM_MAX_STACK];
    int depth = 0;

    uint node = root;
    float nodeExit = t1;

    // Carry-forward sample. The loop evaluates the field at t and then at
    // t+dt; on the next iteration it would evaluate the same node at the same
    // t again. Reuse that exact value when neither the node nor the parameter
    // changed. The cache is invocation-local registers, so it needs no
    // invalidation beyond the equality test.
    uint cachedNode = 0xFFFFFFFFu;
    float cachedT = -1.0;
    float cachedD = 0.0;
    float cachedBase = 0.0;
    float cachedMaxDisp = 0.0;
    float cachedLip = 1.0;
    float cachedClearance = 0.0;
    bool cachedCsg = false;

    // Previous accepted sample of the CURRENT node, for the secant refinement
    // of a hit accepted inside a screen-space-widened tolerance band. Reset on
    // every discard path so a stale bracket is never reused.
    uint prevNode = 0xFFFFFFFFu;
    float prevT = -1.0;
    float prevD = 0.0;
    // True after skipping an all-outside child: the ray is known to approach
    // the next sampled cell from air, even though no sample was taken there.
    bool prevOutside = false;
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
    // Last exact sample was inside (used only to permit skipping a virtual
    // cell proven entirely inside after the front crossing was already handled).
    bool vsoPrevInside = false;
    uint vsoPrevInsideNode = 0xFFFFFFFFu;
#endif

    int batchedDescents = 0;
    for (int iter = 0; iter < stepBudget; ++iter) {
        ++rmDebugShadowSteps; // reset by solidShadowTrace; debug telemetry only
        rvmStatStep();
        // An earlier root already found a nearer hit: this march cannot
        // improve it and every candidate from here on is behind tMax.
        if (t >= tMax) return false;
        // Left the current cell: resume the parent (or stop at the root).
        if (t >= nodeExit) {
            if (depth == 0) return false;
            --depth;
            node = stackNode[depth];
            nodeExit = stackExit[depth];
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
            vsoPrevInside = false;
            vsoPrevInsideNode = 0xFFFFFFFFu;
#endif
            continue;
        }

        vec3 p = ro + rd * t;
        float nodeSize = rmNodeSize(node);
        if (rmNodeIsLeaf(node)) rmCount(RM_COUNTER_LEAF_ITERS);
        else rmCount(RM_COUNTER_NONLEAF_ITERS);

        // The step below must never jump over the child cell that contains p:
        // stored Surface children are only noticed when the sample lands inside
        // them, and a thin front-face shell is much smaller than the distance
        // step that a coarse parent field (pruned children or the distance LOD
        // gate) produces. Clamp every step to this child's exit so the ray
        // visits the next cell (and descends into a Surface child) instead of
        // skipping it. When the LOD gate stops descending, cellExit stays at
        // nodeExit and the parent field is sampled for the whole node.
        float cellExit = nodeExit;

        // Distance-adaptive LOD gate. Once this cell is no larger than the
        // screen-space target for the current ray distance, keep sampling its
        // trilinear field for the rest of the cell instead of descending into
        // the stored children. The children remain available to the hit-time
        // ring reconstruction; only the march itself is coarsened. At close
        // range the target is below the leaf size, so lod 0 is still reached.
        // Water roots use a finer target (RM_WATER_LOD_SCALE): their prisms are
        // only a few metres thick and a solid-rate cell samples over them.
        const float lodCell =
            rmLodCellSize(t) * (waterRoot ? RM_WATER_LOD_SCALE : 1.0);
        bool descend = !rmNodeIsLeaf(node) && nodeSize > lodCell;
        if (!descend) rmCount(RM_COUNTER_LOD_STOPS);

        // Descend into the child cell containing p. Select the cell at a small
        // forward nudge: after a cell skip/exit t lands exactly on a shared
        // face, where floor(local*2) rounds back into the cell being left and
        // the child ray-box test can report c1<=0. The default cellExit then
        // stays at the parent's exit, so the same node is re-entered with a
        // far-too-large interval and every sibling in between is skipped (the
        // observed cause of the missing terrain). The nudge is negligible at
        // cell scale but strictly inside the cell the ray is about to enter.
        if (descend) {
            vec3 mn = rmNodeMin(node);
            float nudge, tn, childSize;
            vec3 pn, childMin;
            int slot;
            rmChildCellAt(mn, nodeSize, t, ro, rd, nudge, tn, pn,
                          childSize, childMin, slot);
            float c1;
            if (!rmChildCellExit(pn, childMin, childSize, rd, invRd,
                                 (pc.flags & RM_FLAG_FAST_CHILD_EXIT) != 0u,
                                 c1)) {
                // Degenerate slab/ray-plane result: advance a hair and retry.
                t = min(t + nudge, nodeExit);
                continue;
            }
            cellExit = min(nodeExit, tn + c1);
            int child = rmNodeChild(node, slot);

            if (child >= 0 && uint(child) < pc.nodeCount) {
                if (depth < RM_MAX_STACK) {
                    stackNode[depth] = node;
                    stackExit[depth] = nodeExit;
                    ++depth;
                    node = uint(child);
                    nodeExit = cellExit;
                    rmCount(RM_COUNTER_NODE_VISITS);
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
                    vsoPrevInside = false;
                    vsoPrevInsideNode = 0xFFFFFFFFu;
#endif
                    if ((pc.flags & RM_FLAG_BATCH_DESCENT) != 0u) {
                        // Pure hierarchy descent needs no field sample and no
                        // budget iteration: undo the loop increment so this
                        // descent is folded into the current iteration. The
                        // accepted hit records the true total (iteration +
                        // batched descents) for debug-view parity.
                        ++batchedDescents;
                        --iter;
                    }
                    continue; // p is already inside the child: keep t
                }
            } else if (child < 0 && !rmNodeChildPruned(node, slot) &&
                       rmNodeChildType(node, slot) != RM_TYPE_SURFACE) {
                // Empty (all-outside) or Solid (all-inside): the unbumped
                // isosurface cannot pass through, so skip to the child's
                // ray-box exit without sampling. Pruned SURFACE children also
                // have no stored index, but their pruned bit keeps them out of
                // this branch: they fall through to the parent field below.
                //
                // Tessellation bump: base - disp CAN cross inside this child
                // even though the child's own corners are all one sign (the
                // bump pushes the rasterized surface across cell borders), so
                // while this node's material is displaced, keep sampling the
                // parent field instead of skipping. Without an active bump the
                // skip is exact and stays enabled.
                // Water roots never carry the solid material bump (see
                // rmField), so their Empty/Solid children keep the exact skip
                // and must not fall back to the parent field.
                int bumpBrush = rmCachedBrush(node);
                const int childType = rmNodeChildType(node, slot);
                const bool childBoundOpt =
                    (pc.flags & RM_FLAG_CHILD_DISP_BOUNDS) != 0u;
                const bool matDispActive = brushIsValid(bumpBrush) &&
                    rmDisplacementActive(bumpBrush);
                const bool snowBump = !waterRoot && snowActive() &&
                    (childBoundOpt ? brushIsValid(bumpBrush) : true);
                bool bumpActive;
                if (childBoundOpt)
                    bumpActive = !waterRoot && (snowBump || matDispActive);
                else
                    bumpActive = !waterRoot &&
                        (snowActive() || matDispActive);
                // A confined secondary-SDF CSG (intersection/subtraction)
                // cannot cross the primary isosurface from outside, so an
                // all-outside child can never contain its zero set even though
                // the material reports displacement active. The shadow path
                // uses the same rule; both then skip empty space exactly.
                bool emptySkip = !waterRoot && brushIsValid(bumpBrush) &&
                    rmCsgConfinedToBase(bumpBrush) &&
                    childType == RM_TYPE_EMPTY;
                // Displaced/procedural materials: skip a child only when the
                // base field stays beyond the global displacement bound over
                // the whole child (conservative centre/Lipschitz test).
                bool displacedSkip = false;
                float childDispBound = 0.0;
                float childSnowBound = 0.0;
                // CSG secondary fields can carve or add inside deep solid
                // children far from the primary surface, so they keep the
                // original suspended-skip path; offset/snow/procedural
                // displacements are bounded by the global band and may skip.
                if (bumpActive && !emptySkip && brushIsValid(bumpBrush) &&
                    !rmSecondaryCsgActive(bumpBrush)) {
                    if (childBoundOpt) {
                        childSnowBound =
                            snowBump ? snowHeightBound() : 0.0;
                        childDispBound = matDispActive
                            ? rmDisplacementBoundForMaterial(bumpBrush) : 0.0;
                    } else {
                        childSnowBound = 0.0;
                        childDispBound = rmDisplacementBoundForMaterial(bumpBrush) +
                                         (snowActive() ? snowHeightBound() : 0.0);
                    }
                    displacedSkip = rmCanSkipDisplacedChild(
                        node, childType, childMin, childSize,
                        childDispBound, childSnowBound);
                }
                if (!bumpActive || emptySkip || displacedSkip) {
                    rmCount(RM_COUNTER_CHILD_SKIPS);
                    prevOutside = childType == RM_TYPE_EMPTY;
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
                    vsoPrevInside = false;
                    vsoPrevInsideNode = 0xFFFFFFFFu;
#endif
                    t = max(cellExit, t + nudge); // nudge guards a zero-length skip
                    if (rmTransportIntervalMerge()) {
                        // Interval merging (transport flag D): coalesce adjacent
                        // provably-skipped Empty/Solid child cells of this parent
                        // into one traversal event. Non-displaced children use
                        // the exact occupancy rule; displaced/snow/CSG roots
                        // only merge siblings that pass the same conservative
                        // rmCanSkipDisplacedChild test as the single-child path.
                        const int mergeBudget = int(min(pc.transportMediumSteps, 8u));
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
                            if (childTypeM == RM_TYPE_SURFACE) break;
                            vec3 childMinM = mn + vec3(cellM) * childSize;
                            if (bumpActive) {
                                bool emptySkipM = !waterRoot &&
                                    brushIsValid(bumpBrush) &&
                                    rmCsgConfinedToBase(bumpBrush) &&
                                    childTypeM == RM_TYPE_EMPTY;
                                bool displacedSkipM = false;
                                if (!emptySkipM && brushIsValid(bumpBrush) &&
                                    !rmSecondaryCsgActive(bumpBrush)) {
                                    displacedSkipM = rmCanSkipDisplacedChild(
                                        node, childTypeM, childMinM, childSize,
                                        childDispBound, childSnowBound);
                                }
                                if (!emptySkipM && !displacedSkipM) break;
                            }
                            float c1m;
                            if (!rmChildCellExit(
                                    pm, childMinM, childSize, rd, invRd,
                                    (pc.flags & RM_FLAG_FAST_CHILD_EXIT) != 0u,
                                    c1m))
                                break;
                            prevOutside = childTypeM == RM_TYPE_EMPTY;
                            t = max(min(nodeExit, tm + c1m), tm);
                            rmCount(RM_COUNTER_CHILD_SKIPS);
                        }
                    }
                    continue;
                }
            }
            // Pruned surface child (also: stack exhausted): keep sampling the
            // parent field, but only up to the end of this child cell.
        } else if ((pc.flags & RM_FLAG_COARSE_LOD_CHILD_SKIP) != 0u &&
                   !rmNodeIsLeaf(node)) {
#ifndef OCTREE_NO_COARSE_LOD_SKIP
            // The distance LOD stopped descent, so the parent trilinear field
            // is sampled below. Stored non-surface child metadata still proves
            // that a child cell cannot contain the unbumped surface; skip that
            // cell interval instead of sampling sign-definite field. Restricted
            // to globally non-bumped scenes (no displacement master, no snow)
            // or water roots (which never take the material bump) so the
            // proof is exact; bumped fields keep the legacy sampling path.
            const bool coarseBump = !waterRoot &&
                (ubo.displacementEnabled != 0u ||
                 ubo.tessellationEnabled != 0u || snowActive());
            if (!coarseBump) {
                const vec3 mn = rmNodeMin(node);
                float nudge, tn, childSize;
                vec3 pn, childMin;
                int slot;
                rmChildCellAt(mn, nodeSize, t, ro, rd, nudge, tn, pn,
                              childSize, childMin, slot);
                if (tn < nodeExit) {
                    const int child = rmNodeChild(node, slot);
                    if (child < 0 && !rmNodeChildPruned(node, slot)) {
                        const int childType = rmNodeChildType(node, slot);
                        if (childType != RM_TYPE_SURFACE &&
                            (childType == RM_TYPE_EMPTY ||
                             childType == RM_TYPE_SOLID)) {
                            float c1c;
                            if (rmChildCellExit(
                                    pn, childMin, childSize, rd, invRd,
                                    (pc.flags & RM_FLAG_FAST_CHILD_EXIT) != 0u,
                                    c1c)) {
                                rmCount(RM_COUNTER_CHILD_SKIPS);
                                prevOutside = childType == RM_TYPE_EMPTY;
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
                                vsoPrevInside = false;
                                vsoPrevInsideNode = 0xFFFFFFFFu;
#endif
                                t = max(min(nodeExit, tn + c1c), t + nudge);
                                continue;
                            }
                        }
                    }
                }
            }
#endif // OCTREE_NO_COARSE_LOD_SKIP
        }

#ifdef OCTREE_VIRTUAL_SDF_OCTREE
        // Experimental SVSO: skip/reject virtual cells for procedural fields
        // before evaluating the exact field at t. The exact march remains the
        // leaf fallback and the sole authority for accepted hits.
        if (rmVsoLocalEnabled() && !waterRoot && !vsoBudgetExhausted) {
            int vsoMaterial = rmCachedBrush(node);
            bool vsoPrevInsideNodeOk =
                vsoPrevInside && vsoPrevInsideNode == node;
            if (rmVsoMaterialProcedural(vsoMaterial)) {
                float vsoNewT;
                bool vsoNewInside, vsoNewOutside;
                if (rmVsoAdvance(node, vsoMaterial, ro, rd, invRd, t,
                                 cellExit, vsoPrevInsideNodeOk, vsoNewT,
                                 vsoNewInside, vsoNewOutside) &&
                    vsoNewT > t) {
                    t = vsoNewT;
                    cachedNode = 0xFFFFFFFFu;
                    cachedT = -1.0;
                    prevNode = 0xFFFFFFFFu;
                    prevOutside = vsoNewOutside;
                    vsoPrevInside = vsoNewInside;
                    vsoPrevInsideNode = vsoNewInside ? node : 0xFFFFFFFFu;
                    continue;
                }
            }
        }
#endif

        int material = rmCachedBrush(node);
        float baseD;
        float maxDisp;
        float lip;
        float clearance;
        bool csgD;
        float d;
        if (node == cachedNode && t == cachedT) {
            // Exact reuse: same node, same parameter, same expression.
            rmCount(RM_COUNTER_CARRY_HITS);
            d = cachedD;
            baseD = cachedBase;
            maxDisp = cachedMaxDisp;
            lip = cachedLip;
            clearance = cachedClearance;
            csgD = cachedCsg;
        } else {
            rmCount(RM_COUNTER_FIELD_EVALS);
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
            ++vsoRayExactFieldEvals;
            if (brushIsProcedural(material)) ++vsoRayExactProcFieldEvals;
#endif
            d = rmFieldExLip(node, p, material, waterRoot, baseD, maxDisp,
                             csgD, lip, clearance);
        }
        if (isnan(d)) d = 1.0; // defensive: never let a bad sample freeze the march
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
        vsoPrevInside = (d <= 0.0);
        vsoPrevInsideNode = node;
#endif
        float eps = rmHitEpsilon(nodeSize, t);
        // The stellated icosahedron is deliberately sharp: its conservative
        // plane field approaches zero on the circumsphere between spikes. A
        // screen-pixel epsilon can accept that near-zero shell as a surface.
        // Cap the tolerance for a CSG field that includes the star; the real
        // spike surface is still resolved by the bracket refinement.
        if (csgD && brushIsValid(material) &&
            (int(materials[brushBaseIndex(material)].patternParams.x) ==
                 RM_PATTERN_STAR_ICOSAHEDRON ||
             int(materials[brushBaseIndex(material)].patternBlendParams.x) ==
                 RM_PATTERN_STAR_ICOSAHEDRON)) {
            eps = min(eps, max(nodeSize * 5.0e-4, 1.0e-4));
        }

        // Cross-node front crossing. A cell boundary (including the LOD
        // gate's parent/child switch) can fall between the last outside sample
        // and the first sample in the next node, and skipping an all-outside
        // child can enter a Surface cell whose coarse trilinear field already
        // reads inside; the within-node d>0 -> dNext<=0 path never sees either
        // pair. Accept the entry sample as a front crossing instead of
        // silently skipping the surface and later hitting the back face. For a
        // displaced/CSG field the secondary part is world-global and the
        // finite-difference hit is safe; the same-material check avoids
        // treating a material seam as a crossing there.
        bool fromOutside = prevOutside ||
            (prevNode != 0xFFFFFFFFu && prevNode != node && prevD > 0.0);

        // Candidate-hit acceptance funnel: cross-node front crossing, the
        // tolerance-band hit and the within-cell sign-change refinement all
        // reach rmHitAllowed() through this single static call site. The NIR
        // inliner expands a callee per call site, so the previous three sites
        // duplicated the complete normal/field evaluator three times.
        bool advanceOuter = false;
        int hitAttempt = 0; // 0 = cross-node, 1 = tolerance, 2 = sign change
        while (hitAttempt < 3) {
            float tHit = t;
            bool frontCrossing = false;
            bool haveCandidate = false;
            float candDebugStep = 0.0;
            float candDebugResidual = abs(d);
            int candDebugRefineIters = 0;
            int refineMode = -1;
            float refineA0 = 0.0, refineA1 = 0.0;
            float refineB0 = 0.0, refineB1 = 0.0;

            if (hitAttempt == 0) {
                if (fromOutside && d <= 0.0 &&
                    (!csgD || (prevNode != 0xFFFFFFFFu &&
                               rmCachedBrush(prevNode) == material))) {
                    frontCrossing = true;
                    candDebugStep = abs(t - prevT);
                    haveCandidate = true;
                } else {
                    prevOutside = false;
                    hitAttempt = 1;
                    continue;
                }
            } else if (hitAttempt == 1) {
                prevOutside = false;
                if (abs(d) <= eps) {
                    // Screen-space tolerance: the accepted sample can sit up
                    // to `eps` before the true crossing. Refine with the secant
                    // of the two same-node bracket samples, clamped to the band.
                    if (ubo.raymarchScreenEps > 0.0 && prevNode == node) {
                        refineMode = 0;
                        refineA0 = prevT; refineA1 = prevD;
                        refineB0 = t; refineB1 = d;
                    }
                    // Raster-parity visibility: solid back faces and
                    // DISCARD_BRUSH_INDEX cells are not shaded; water accepts
                    // only the +Y surface, not the volume sides/bottom.
                    frontCrossing = (prevNode == node && prevD > 0.0);
                    candDebugStep =
                        (prevNode == node) ? abs(t - prevT) : 0.0;
                    haveCandidate = true;
                } else {
                    hitAttempt = 2;
                    continue;
                }
            } else {
                // Conservative sphere-trace step. rmFieldExLip returns a
                // proven Lipschitz bound `lip` and a guaranteed lower bound
                // `clearance` on the true combined |F| at this sample.
                float stepLen = RM_STEP_ETA * clearance / max(lip, 1.0e-6);
                // Confined secondary CSG (intersection/subtraction): F >=
                // base > 0 whenever base > 0, so base/L_B is also a valid safe
                // step.
                if (csgD && baseD > 0.0 && rmCsgConfinedToBase(material)) {
                    float confined =
                        RM_STEP_ETA * baseD / max(rmNodeLipBound(node), 1.0e-6);
                    if (confined > stepLen) stepLen = confined;
                }
                stepLen = rmClampToMaterialCell(material, node, p, rd, t,
                                                stepLen);
                float tNext = min(t + stepLen, cellExit);
                // Numerical guard: a zero/negative step would spin the
                // bounded loop for its whole budget on one sample. Advance a
                // hair or leave the cell.
                if (!(tNext > t)) {
                    float tAdvance = min(
                        t + max(1.0e-7 * max(1.0, abs(t)), 1.0e-9), nodeExit);
                    if (!(tAdvance > t)) return false;
                    t = tAdvance;
                    prevNode = 0xFFFFFFFFu;
                    advanceOuter = true;
                    break;
                }
                float dNextBase;
                float dNextMax;
                float dNextLip;
                float dNextClear;
                bool dNextCsg;
                rmCount(RM_COUNTER_FIELD_EVALS);
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
                ++vsoRayExactFieldEvals;
                if (brushIsProcedural(material))
                    ++vsoRayExactProcFieldEvals;
#endif
                float dNext = rmFieldExLip(node, ro + rd * tNext, material,
                                           waterRoot, dNextBase, dNextMax,
                                           dNextCsg, dNextLip, dNextClear);
                if (isnan(dNext)) {
                    // Cache only finite values: the displacement branch
                    // consumes baseD/maxDisp too, and a NaN there would poison
                    // the next reuse.
                    dNext = -1.0;
                    dNextBase = -1.0;
                    dNextMax = 0.0;
                    dNextLip = 1.0;
                    dNextClear = 0.0;
                    dNextCsg = false;
                }

                // Sign change inside this cell: safeguarded secant/bisection.
                if (d > 0.0 && dNext <= 0.0) {
                    refineMode = 1;
                    refineA0 = t; refineA1 = d;
                    refineB0 = tNext; refineB1 = dNext;
                    frontCrossing = true;
                    candDebugStep = stepLen;
                    haveCandidate = true;
                } else {
                    cachedNode = node;
                    cachedT = tNext;
                    cachedD = dNext;
                    cachedBase = dNextBase;
                    cachedMaxDisp = dNextMax;
                    cachedLip = dNextLip;
                    cachedClearance = dNextClear;
                    cachedCsg = dNextCsg;
                    // Bracket endpoint for the next iteration's hit refinement.
                    prevNode = node;
                    prevT = t;
                    prevD = d;
                    t = tNext;
                    break;
                }
            }

            if (!haveCandidate) continue;
            if (refineMode >= 0) {
                float refineResidual;
                int refineIters;
                tHit = rmRefineField(refineMode, node, ro, rd, material,
                                     waterRoot, refineA0, refineA1, refineB0,
                                     refineB1, eps, refineResidual,
                                     refineIters);
                if (refineMode == 1) {
                    candDebugResidual = refineResidual;
                    candDebugRefineIters = refineIters;
                }
            }
            float normalEps = clamp(rmPixelWorldSize(tHit) * 0.5,
                                    nodeSize * 2.0e-4, nodeSize * 0.05);
            vec3 candidateBase, candidateNormal;
            float candidateDisp;
            if (rmHitAllowed(node, ro + rd * tHit, rd, material, waterRoot,
                             frontCrossing, normalEps, candidateBase,
                             candidateNormal, candidateDisp)) {
                hitNode = node;
                hitT = tHit;
                hitBrush = material;
                hitNormal = candidateNormal;
                rmDebugIterations = iter + batchedDescents;
                rmDebugStep = candDebugStep;
                rmDebugResidual = candDebugResidual;
                rmDebugRefineIters = candDebugRefineIters;
                rmDebugDisplacement = candidateDisp;
                rmDebugBound = maxDisp;
#ifndef OCTREE_NO_HIT_STACK
                rmHitStackDepth = depth;
                rmHitStackRoot = root;
                for (int i = 0; i < depth; ++i)
                    rmHitStackNode[i] = stackNode[i];
#endif
                return true;
            }
            if (hitAttempt == 0) {
                prevOutside = false;
                hitAttempt = 1;
                continue;
            }
            rmCount(RM_COUNTER_DISCARD_SKIPS);
            if (hitAttempt == 1) {
                t += rmRejectStepConservative(clearance, lip, t);
            } else {
                // tHit moved at most |tHit - t| from the sampled point;
                // remove that much from the conservative clearance.
                float rejectClearance =
                    max(clearance - lip * abs(tHit - t), 0.0);
                t = tHit + rmRejectStepConservative(rejectClearance, lip, tHit);
            }
            prevNode = 0xFFFFFFFFu;
            advanceOuter = true;
            break;
        }
        if (advanceOuter) continue;
    }
    return false;
}



// ── Primary budget LOD and sky/horizon early-out (T1) ──────────────────────
// Distance-adaptive budget for ONE root march. `t0` is the ray-box entry of the
// root interval (< 0 when the origin already sits inside the root box, which is
// the near case). The result is a pure function of (budget, t0), so a root's
// march is identical every frame the root entry distance is: no temporal
// flicker, and the near tiers are the historical budget exactly.
int rmPrimaryStepBudget(int budget, float t0) {
    // Runtime override (RaymarchWidget): an invalid pair keeps the constants.
    const bool lodOverride = ubo.raymarchLodFullDist > 0.0 &&
                             ubo.raymarchLodFarDist > ubo.raymarchLodFullDist;
    const float fullDist = lodOverride ? ubo.raymarchLodFullDist
                                       : RM_PRIMARY_LOD_FULL_DIST;
    const float farDist = lodOverride ? ubo.raymarchLodFarDist
                                      : RM_PRIMARY_LOD_FAR_DIST;
    // Near root, or a NaN/absent entry: keep the caller's budget untouched.
    if (!(t0 > fullDist)) return budget;
    // The LOD may only ever REDUCE the primary budget. min() also keeps a
    // lowered VULKAN_PRIMARY_STEPS A/B intact (at <= 512 nothing changes).
    const int farBudget = min(budget, max(budget / 2, RM_PRIMARY_LOD_MIN_STEPS));
    if (t0 >= farDist) return farBudget;
    const float k = clamp((t0 - fullDist) / (farDist - fullDist), 0.0, 1.0);
    // ceil(): a root that just crossed the near boundary keeps the full budget
    // (the ramp leaves an integer step only once it has really lost one).
    return clamp(int(ceil(mix(float(budget), float(farBudget), k))),
                 farBudget, budget);
}

// Conservative sky/horizon early-out. True only when the ray PROVABLY produces
// no hit for any root, which is the case when it leaves the scene volume
// upward: rd.y > 0 AND every visible root rejection box is entirely below the
// origin (its top is below ro.y). Then every box's y-slab exits behind the
// origin, rmRayBoxInv() rejects each one, and the loop below would test them
// all and find nothing. The proof never covers a root the loop still reaches:
//   * a root past the interval-sort budget takes the unsorted fallback loop, so
//     the scan cannot see it and the early-out stays off in that case;
//   * a descending ray (rd.y <= 0) can enter a root below the eye: no proof;
//   * NaN inputs make the comparisons fail "unsafe" (no early-out), never
//     "safe".
// The scan stops at the first visible root that reaches the camera height, so
// ground-facing pixels pay one box compare. The win is the sky/horizon band of
// an elevated camera (Lisbon ~450 m and Madeira ~2.2 km above the water, plus
// the mostly-sky Main default): those pixels skip the per-root slab tests, the
// interval sort and the whole traversal, and return the cleared record (no
// depth, no colour, no shading) exactly like a march that exhausted every root.
bool rmPrimaryRayEscapesUpward(vec3 ro, vec3 rd) {
    if (!(rd.y > 0.0)) return false;
    if (pc.rootCount > uint(RM_MAX_ROOTS)) return false;
    // CPU-precomputed "camera strictly above every primary-visible root box"
    // predicate: exact O(1) replacement for the per-pixel root scan.
    if ((pc.flags & RM_FLAG_PRIMARY_SKY_CLEAR) != 0u) return true;
    for (uint i = 0u; i < pc.rootCount; ++i) {
        if (!rmRootPrimaryVisible(i)) continue;
        vec3 testMin, testMax;
        rmRootTestBox(i, testMin, testMax);
        if (!(ro.y > testMax.y)) return false; // this root can still be entered
    }
    return true;
}

// ── Primary camera-ray traversal (pass 1 of the split) ────────────────────
// Marches every visible terrain layer root and returns the nearest accepted
// hit. Writes NO colour and no shading state: the caller owns gl_FragDepth
// and, in the split path, the hit record. rmInheritedLodSize is set here for
// the dormant pre-split source; the shading pass recomputes what it needs
// from the record (rmShadeResolvedHit).
bool rmTraversePrimaryFrom(vec3 ro, vec3 rd, float tStart,
                           out float nearestT, out uint nearestNode,
                           out uint nearestRoot, out int nearestBrush,
                           out vec3 nearestNormal) {
    rmCount(RM_COUNTER_RAYS);
#ifdef OCTREE_VIRTUAL_SDF_OCTREE
    rmVsoResetRay();
#endif
#if !defined(OCTREE_TRACE_ONLY) && !defined(OCTREE_NO_HIT_STACK)
    rmHitStackDepth = 0;
    rmHitStackRoot = 0xFFFFFFFFu;
#endif
    // The out parameters are the march's accumulators: initialize them here so
    // the moved loop body preserves the original march order.
    nearestT = 1.0e30;
    nearestNode = 0u;
    nearestRoot = 0u;
    nearestBrush = RAYMARCH_DISCARD_BRUSH;
    nearestNormal = vec3(0.0);
    bool found = false;
    // Initialize the visibility record for a new camera ray; continuation
    // rays keep the accumulated opacity/depth and only test their own state.
    uint pixel = rvmPixelIndex();
    if (tStart <= 0.0) rvmInitPixel(pixel);
    rvRayStatClass = RV_CLASS_PRIMARY;
    if (rvmTestRay(pixel, RV_CLASS_PRIMARY, 1.0, true, tStart)) {
        return false;
    }
    rvmStatEntered(RV_CLASS_PRIMARY);
    // T1 sky/horizon early-out: a ray that provably leaves every root interval
    // before entering one is a cleared record. It runs before the guarded
    // reciprocals below so those pixels pay a single y-compare, not a divide.
    if (rmPrimaryRayEscapesUpward(ro, rd)) {
        rvmMarkPrimaryMiss(pixel);
        return false;
    }
    vec3 invRd = vec3(rmInvComp(rd.x), rmInvComp(rd.y), rmInvComp(rd.z));

    // Nearest hit across every visible terrain layer root (Solid + Water).
    // Roots are ordered by rejection-box entry (the stored-cell surface AABB,
    // or the root cube while tessellation displacement is active), so the first
    // hit found clamps every later march. The box bounds every point the root
    // march samples, so rejecting a missed root or stopping behind a hit cannot
    // skip geometry.

    // Primary step budget (T1 step-budget A/B). The renderer clamps
    // VULKAN_PRIMARY_STEPS to [RM_PRIMARY_MIN_STEPS, RM_MAX_STEPS] and pushes
    // it in pc.primarySteps, so the default push marches exactly like the old
    // hard-coded RM_MAX_STEPS and an A/B is a run, not a shader edit. The
    // displaced band keeps its tighter RM_DISPLACEMENT_STEPS cap, but never
    // above the knob, so lowering the budget also bounds displaced roots.
    // Shadow rays read their own budget (solidShadowTrace) and are unaffected.
    const int primaryBudget =
        clamp(int(pc.primarySteps), RM_PRIMARY_MIN_STEPS, RM_PRIMARY_MAX_STEPS);
    const int displacedBudget = min(RM_DISPLACEMENT_STEPS, primaryBudget);

    RmRootInterval iv[RM_MAX_ROOTS];
    int ivCount = 0;
    const uint sortedRoots = min(pc.rootCount, uint(RM_MAX_ROOTS));
    for (uint i = 0u; i < sortedRoots; ++i) {
        if (!rmRootPrimaryVisible(i)) continue;
        vec3 testMin, testMax;
        rmRootTestBox(i, testMin, testMax);
        float t0, t1;
        rmCount(RM_COUNTER_ROOT_TESTS);
        if (!rmRayBoxInv(testMin, testMax - testMin, ro, invRd, t0, t1)) {
            rmCount(RM_COUNTER_EARLY_ROOTS);
            continue;
        }
        if (t1 <= tStart) continue;
        rmInsertRootInterval(iv, ivCount, i, t0, t1);
    }

    // One traversal over the sorted intervals followed by the roots past the
    // sorting budget (which keep their table order, exactly like the old
    // unsorted fallback loop). The two lists share ONE rmMarchRoot call site:
    // a second call site makes the driver's inliner clone the whole per-root
    // march (field, displacement, hit validation) into the fragment, which is
    // what made the startup pipeline compile take minutes on RADV.
    const int marchCount = ivCount + int(pc.rootCount - sortedRoots);
    // T1 empty-root early-out: no root entered a positive interval and no root
    // is left for the unsorted fallback, so no candidate exists. A successful
    // rmRayBoxInv() always reports t1 >= 0, so "no candidate" is exactly "no
    // interval inserted", and the loop below would call rmMarchRoot() for
    // nothing. Return the cleared record instead.
    if (marchCount == 0) {
        rvmMarkPrimaryMiss(pixel);
        return false;
    }
    for (int k = 0; k < marchCount; ++k) {
        uint i;
        float t0, t1;
        if (k < ivCount) {
            i = iv[k].root;
            t0 = iv[k].t0;
            t1 = iv[k].t1;
            if (t0 >= nearestT || t1 <= tStart) {
                rmCount(RM_COUNTER_EARLY_ROOTS);
                continue;
            }
        } else {
            i = uint(k - ivCount) + sortedRoots;
            if (!rmRootPrimaryVisible(i)) continue;
            vec3 testMin, testMax;
            rmRootTestBox(i, testMin, testMax);
            rmCount(RM_COUNTER_ROOT_TESTS);
            if (!rmRayBoxInv(testMin, testMax - testMin, ro, invRd, t0, t1)) {
                rmCount(RM_COUNTER_EARLY_ROOTS);
                continue;
            }
            if (t1 <= tStart) continue;
        }
        // T1 distance-adaptive budget for this root: near roots keep the full
        // primary budget, distant/horizon roots get fewer steps. A displaced
        // solid root still honours its own tighter cap, applied after the LOD
        // so this rule can only reduce the value. The hit record itself
        // (t/node/root/brush/normal) is written for any distance, so only the
        // iteration ceiling changes, never what is recorded for an accepted hit.
        const int baseBudget = (ubo.displacementEnabled != 0u &&
                                rmRoots[i].kind != 1u)
            ? displacedBudget : primaryBudget;
        const int rootBudget = min(baseBudget,
                                   rmPrimaryStepBudget(primaryBudget, t0));
        uint node;
        float t;
        int brush;
        vec3 normal;
#ifdef OCTREE_SDF_COMPRESSION
        rmCompressedRoot = i;
#endif
        const bool haveRootInterval =
            ((pc.flags & RM_FLAG_ROOT_INTERVAL_REUSE) != 0u) ||
            rmRootBoxIsCube();
        if (rmMarchRoot(rmRoots[i].node, ro, rd, invRd, nearestT,
                        haveRootInterval, t0, t1, tStart,
                        node, t, brush, normal, rmRoots[i].kind == 1u,
                        rootBudget) &&
            t < nearestT) {
            nearestT = t;
            nearestNode = node;
            nearestRoot = i;
            nearestBrush = brush;
            nearestNormal = normal;
            found = true;
        }
    }
    if (!found) {
        rvmMarkPrimaryMiss(pixel);
        return false;
    }
    rvmSetPrimaryDepth(pixel, nearestT);
    rvmStatTerminated(RV_CLASS_PRIMARY);
    rmCount(RM_COUNTER_HITS);
    rmCountMax(RM_COUNTER_MAX_ITERS,
               uint(max(rmDebugIterations, 0)));
    // Effective primary LOD at the accepted hit. Preserved verbatim so every
    // shadow ray launched while shading this surface evaluates the same octree
    // representation (rmShadowMarchRoot).
    rmInheritedLodSize = rmNodeSize(nearestNode);
#ifdef OCTREE_SDF_COMPRESSION
    rmCompressedRoot = nearestRoot;
#endif
    const bool isWater = rmRoots[nearestRoot].kind == 1u;
    // rmHitAllowed() already rejected solid DISCARD_BRUSH_INDEX cells and
    // non-upward water faces. Keep the solid guard as a defensive backstop;
    // water shading is driven by the +Y surface geometry, not the material
    // index (shore cells may still carry the NormalBrush discard value).
    if (!isWater && nearestBrush == RAYMARCH_DISCARD_BRUSH) return false;
    return true;
}

// Original entry point: camera ray starting at t=0. Kept as a thin wrapper so
// existing callers stay unchanged while the continuation path shares the exact
// same root traversal and visibility contract.
bool rmTraversePrimary(vec3 ro, vec3 rd,
                       out float nearestT, out uint nearestNode,
                       out uint nearestRoot, out int nearestBrush,
                       out vec3 nearestNormal) {
    return rmTraversePrimaryFrom(ro, rd, 0.0, nearestT, nearestNode,
                                 nearestRoot, nearestBrush, nearestNormal);
}

#endif // RAYMARCHPRIMARY_GLSL
