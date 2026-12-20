#ifndef OCTREE_RAYMARCH_HIT_RING_GLSL
#define OCTREE_RAYMARCH_HIT_RING_GLSL

// Hit-time per-cell material/normal ring reconstruction operation.
#include "RaymarchPrelude.glsl"

// ── Hit-time brush blending (raster TCS parity) ────────────────────────────
// The raster path compresses the triangle's up-to-three corner materials into
// unique slots (SolidRenderer.tesc) and blends them with the barycentric
// weights of the fragment inside the emitted triangle. A raymarched hit has no
// vertex stream, so reconstruct the same local Surface-Nets triangle:
//   * find the cell edge nearest the hit that carries a sign change,
//   * sample the four quadrant cells around it exactly like sampleQuadrants()
//     in OctreeTriangles.comp,
//   * use each cell's centre as the triangle corner and barycentric weight,
//     falling back to inverse-distance blending when the hit lands slightly
//     off the dual mesh. The direct march hit and its gradient normal remain
//     the shaded surface; the ring only blends the neighbouring cell payloads.
// This smooths material transitions across cell boundaries instead of snapping
// to the hit cell's brush. The corner weights are cell-centre barycentrics,
// not the raster mesh triangle.

const uint RM_INVALID_NODE = 0xFFFFFFFFu;

// Phase 1: the nearest accepted hit's ancestor chain. rmMarchRoot copies its
// local stack here on acceptance, so the hit path can start its node queries
// from a containing ancestor instead of re-descending from the layer root.
// Invocation-local, like the material cache below.
uint rmHitStackNode[RM_MAX_STACK];
int rmHitStackDepth = 0;
uint rmHitStackRoot = 0xFFFFFFFFu;

struct RmSurfaceBlend {
    ivec3 indices; // up to three unique material indices (unused = index 0)
    ivec3 types;   // parallel per-vertex texture types
    vec3 weights;  // slot blend weights (sum = 1)
    vec2 uv;       // legacy barycentric blend of the corner UV scales
    // Per-slot corner UV scales. Each is projected with its own scale before
    // the three results are blended, avoiding the cross-term artifact caused
    // by blending scales before projection.
    vec2 uvScales[3];
    vec3 hsv;      // interpolated per-vertex HSV tint
    vec3 normal;   // interpolated per-vertex base normal (zero = use march normal)
};

// Same root descent as OctreeTriangles.comp findCellAt, over the flattened
// raymarch table. Stops at the deepest stored surface node containing `pos`;
// absent (non-surface/pruned) children stop at the parent, matching the
// raymarch field's own LoD fallback. `nonSurfaceStop` reports that the descent
// ended because the point lies in a Solid/Empty/absent child, in which case the
// caller must not treat the parent as a surface ring vertex (findCellAt would
// have returned that non-surface cell and isSurfaceCell would have rejected it).
uint rmDescendFrom(uint idx, vec3 pos, out bool nonSurfaceStop) {
    nonSurfaceStop = false;
    for (int i = 0; i < RM_MAX_STACK; ++i) {
        if (rmNodeIsLeaf(idx)) break;
        vec3 mn = rmNodeMin(idx);
        float halfSize = rmNodeSize(idx) * 0.5;
        int slot = (pos.x >= mn.x + halfSize ? 4 : 0)
                 + (pos.y >= mn.y + halfSize ? 2 : 0)
                 + (pos.z >= mn.z + halfSize ? 1 : 0);
        int child = rmNodeChild(idx, slot);
        if (child < 0) {
            // Absent slot: a pruned Surface child keeps the parent's field
            // (raymarch fallback); every other absent slot is a non-surface
            // region (Empty/Solid or a surface-push failure) and is not a ring
            // vertex, exactly like a non-surface cell in the raster walker.
            if (!rmNodeChildPruned(idx, slot)) nonSurfaceStop = true;
            break;
        }
        idx = uint(child);
    }
    return idx;
}

bool rmNodeContains(uint id, vec3 pos) {
    vec3 mn = rmNodeMin(id);
    return all(greaterThanEqual(pos, mn)) &&
           all(lessThanEqual(pos, mn + vec3(rmNodeSize(id))));
}

// Half-open membership matches the >= child-slot rule: a point on a shared
// face belongs to the positive child. Used when deciding whether a stacked
// ancestor is a safe starting point, so an exact boundary point cannot start
// in the sibling the root descent would not choose.
bool rmNodeContainsInterior(uint id, vec3 pos) {
    vec3 mn = rmNodeMin(id);
    return all(greaterThanEqual(pos, mn)) &&
           all(lessThan(pos, mn + vec3(rmNodeSize(id))));
}

uint rmFindNodeAtImpl(uint root, vec3 pos, out bool nonSurfaceStop) {
    nonSurfaceStop = false;
    if (!rmNodeContains(root, pos)) return RM_INVALID_NODE;
    return rmDescendFrom(root, pos, nonSurfaceStop);
}

// Phase 1 ancestor-start descent. The nearest accepted hit's node and its
// copied ancestor chain are safe starting points when they contain `pos`: the
// child choices below a containing node depend only on `pos`, so skipping the
// ancestors cannot change the result. Fall back to the layer root otherwise.
// Rebuild the ancestor chain in a shading module from the accepted hit node
// and position. The split traversal no longer copies its stack into the dead
// record (it is invocation-local); this descent reconstructs the same chain
// once per hit so ring/AO/water-normal lookups start from a containing
// ancestor. Stack entries from another layer root are rejected in
// rmFindNodeFromStack by rmHitStackRoot.
#ifndef OCTREE_NO_HIT_STACK
void rmRebuildHitStack(uint rootNode, uint hitNode, vec3 pos) {
    rmHitStackDepth = 0;
    rmHitStackRoot = rootNode;
    uint cur = rootNode;
    if (cur == hitNode) return;
    for (int i = 0; i < RM_MAX_STACK; ++i) {
        if (rmNodeIsLeaf(cur)) break;
        vec3 mn = rmNodeMin(cur);
        float halfSize = rmNodeSize(cur) * 0.5;
        int slot = (pos.x >= mn.x + halfSize ? 4 : 0)
                 + (pos.y >= mn.y + halfSize ? 2 : 0)
                 + (pos.z >= mn.z + halfSize ? 1 : 0);
        int child = rmNodeChild(cur, slot);
        if (child < 0) break;
        rmHitStackNode[rmHitStackDepth++] = cur;
        cur = uint(child);
        if (cur == hitNode) break;
    }
}
#endif // OCTREE_NO_HIT_STACK

uint rmFindNodeFromStack(uint root, uint hitNode, vec3 pos, out bool nonSurfaceStop) {
    if (hitNode != RM_INVALID_NODE && rmNodeContainsInterior(hitNode, pos))
        return rmDescendFrom(hitNode, pos, nonSurfaceStop);
    if (rmHitStackRoot == root) {
        for (int d = rmHitStackDepth - 1; d >= 0; --d) {
            uint n = rmHitStackNode[d];
            if (rmNodeContainsInterior(n, pos))
                return rmDescendFrom(n, pos, nonSurfaceStop);
        }
    }
    // Only a fallback that restarts at the layer root is a "ring descent" in
    // the counter sense; ancestor starts are the saving Phase 1 measures.
    rmCount(RM_COUNTER_RING_DESCENTS);
    return rmFindNodeAtImpl(root, pos, nonSurfaceStop);
}

// EdgeCell::isSurface() + nodeTopologyAllowed() from OctreeTriangles.comp: a
// ring vertex must be a Surface node whose own corners cross zero and whose
// paint is not a raw discard. (Infinity corners are skipped by sdfEvalType.)
// meta.y is the child base now, not a SpaceType: the table only stores Surface
// nodes, so the old type check is implied by construction.
bool rmBlendCellValid(uint id) {
    float sdf[8];
    for (int i = 0; i < 8; ++i) sdf[i] = rmNodeSdf(id, i);
    if (sdfEvalType(sdf) != SDF_TYPE_SURFACE) return false;
    int raw = rmNodes[id].meta.z;
    if (brushBaseIndex(raw) == NORMAL_BRUSH) return brushIsValid(rmResolvedBrush(id));
    return brushIsValid(raw);
}

// ownerLess(): cube size, min, then table identity (OctreeTriangles.comp uses
// the same rule so both sides of a boundary pick the same owner).
bool rmOwnerLess(uint a, uint b) {
    float sa = rmNodeSize(a);
    float sb = rmNodeSize(b);
    if (sa != sb) return sa < sb;
    vec3 ma = rmNodeMin(a);
    vec3 mb = rmNodeMin(b);
    if (ma.x != mb.x) return ma.x < mb.x;
    if (ma.y != mb.y) return ma.y < mb.y;
    if (ma.z != mb.z) return ma.z < mb.z;
    return a < b;
}

void rmEdgeAxes(int axis, out int u, out int v) {
    if (axis == 0) { u = 1; v = 2; }
    else if (axis == 1) { u = 0; v = 2; }
    else { u = 0; v = 1; }
}

// Quadrant sign pairs (SIGNS in OctreeTriangles.comp).
void rmQuadrantSigns(int axis, int quadrant, out int su, out int sv) {
    const int qs[24] = int[24](
        -1, -1,  -1, 1,   1, 1,   1, -1,
        -1, -1,   1, -1,  1, 1,  -1, 1,
        -1, -1,  -1, 1,   1, 1,   1, -1
    );
    su = qs[axis * 8 + quadrant * 2 + 0];
    sv = qs[axis * 8 + quadrant * 2 + 1];
}

// Barycentric coordinates of p on triangle (a,b,c), least-squares projected
// onto its plane (works when the hit is slightly off the dual mesh plane).
bool rmBary(vec3 p, vec3 a, vec3 b, vec3 c, out vec3 w) {
    vec3 v0 = b - a;
    vec3 v1 = c - a;
    vec3 v2 = p - a;
    float d00 = dot(v0, v0);
    float d01 = dot(v0, v1);
    float d11 = dot(v1, v1);
    float d20 = dot(v2, v0);
    float d21 = dot(v2, v1);
    float den = d00 * d11 - d01 * d01;
    if (abs(den) < 1e-12) {
        w = vec3(1.0, 0.0, 0.0);
        return false;
    }
    float v = (d11 * d20 - d01 * d21) / den;
    float u = (d00 * d21 - d01 * d20) / den;
    w = vec3(1.0 - v - u, v, u);
    return true;
}

// Default blend: the hit cell's own material/type/UV/HSV (previous behavior).
RmSurfaceBlend rmDefaultBlend(uint id) {
    RmSurfaceBlend b;
    int m = rmCachedBrush(id);
    b.indices = ivec3(brushIsValid(m) ? m : 0);
    b.types = ivec3(int(rmNodes[id].hsv0.w + 0.5));
    b.weights = vec3(1.0, 0.0, 0.0);
    b.uv = rmNodes[id].hsv1.xy;
    b.uvScales[0] = rmNodes[id].hsv1.xy;
    b.uvScales[1] = rmNodes[id].hsv1.xy;
    b.uvScales[2] = rmNodes[id].hsv1.xy;
    b.hsv = rmNodes[id].hsv0.xyz;
    b.normal = vec3(0.0); // caller keeps the march's analytic normal
    return b;
}

RmSurfaceBlend rmBlendAtHit(uint root, uint hitId, vec3 baseHit) {
    RmSurfaceBlend outBlend = rmDefaultBlend(hitId);

    float sz = rmNodeSize(hitId);
    vec3 mn = rmNodeMin(hitId);

    // Nearest crossing edge of the hit cell. The hit cell's field crosses zero,
    // so at least one of the 12 edges has a sign change. The dual polygon that
    // covers the hit is generated around the edge closest to it. Edge selection
    // uses the UNDISPLACED base point: the topology/material corners come from
    // the base mesh, while the barycentric weights below use the displaced
    // corners the raster actually draws.
    int bestAxis = -1;
    int bestU = 0, bestV = 0;
    float bestFixedU = 0.0, bestFixedV = 0.0;
    float bestStart = 0.0, bestEnd = 0.0;
    float bestPos = 0.0;
    float bestDist = 1e30;
    for (int e = 0; e < 12; ++e) {
        ivec2 ec = SDF_CELL_EDGES[e];
        float d0 = rmNodeSdf(hitId, ec.x);
        float d1 = rmNodeSdf(hitId, ec.y);
        if ((d0 < 0.0) == (d1 < 0.0)) continue;

        vec3 p0 = mn + SDF_CELL_CORNERS[ec.x] * sz;
        vec3 p1 = mn + SDF_CELL_CORNERS[ec.y] * sz;
        vec3 d = abs(p1 - p0);
        int axis = (d.x >= d.y && d.x >= d.z) ? 0 : ((d.y >= d.x && d.y >= d.z) ? 1 : 2);
        int u, v;
        rmEdgeAxes(axis, u, v);

        float fixedU = p0[u];
        float fixedV = p0[v];
        float start = min(p0[axis], p1[axis]);
        float end = max(p0[axis], p1[axis]);
        float t = clamp(baseHit[axis], start, end);
        float du = baseHit[u] - fixedU;
        float dv = baseHit[v] - fixedV;
        float dist = du * du + dv * dv;
        if (dist < bestDist) {
            bestDist = dist;
            bestAxis = axis;
            bestU = u;
            bestV = v;
            bestFixedU = fixedU;
            bestFixedV = fixedV;
            bestStart = start;
            bestEnd = end;
            bestPos = t;
        }
    }
    if (bestAxis < 0) return outBlend;

    // Same nudge as makeEdgeSpan(): small enough to stay inside a cell but
    // large enough to survive FTZ on the axis planes.
    float offset = max(sz * 1e-3, 1e-6);
    float tSample = clamp(bestPos, bestStart + offset, bestEnd - offset);
    if (bestStart + offset >= bestEnd - offset) {
        tSample = 0.5 * (bestStart + bestEnd);
    }

    // sampleQuadrants(): four cells around the edge, deduped by node/position.
    // Each corner keeps the cell payload (material, type, UV scale, HSV) and
    // its centre, which weights the blend. The surface position and normal are
    // the march's direct hit and gradient, not a reconstructed vertex.
    uint ringId[4];
    vec3 ringPos[4];
    vec3 ringNormal[4];
    int ringMat[4];
    int ringType[4];
    vec2 ringUv[4];
    vec3 ringHsv[4];
    int ringCount = 0;
    float dedupEps = max(sz * 1e-4, 1e-6);
    for (int q = 0; q < 4; ++q) {
        rmCount(RM_COUNTER_RING_CELLS);
        int su, sv;
        rmQuadrantSigns(bestAxis, q, su, sv);
        vec3 sp = vec3(0.0);
        sp[bestAxis] = tSample;
        sp[bestU] = bestFixedU + (su < 0 ? -offset : offset);
        sp[bestV] = bestFixedV + (sv < 0 ? -offset : offset);

        bool nonSurfaceStop;
        uint id = rmFindNodeFromStack(root, hitId, sp, nonSurfaceStop);
        if (nonSurfaceStop || id == RM_INVALID_NODE || !rmBlendCellValid(id)) continue;
        vec3 cp = rmCellCenter(id);
        bool duplicate = false;
        for (int k = 0; k < ringCount; ++k) {
            vec3 dq = cp - ringPos[k];
            if (ringId[k] == id || dot(dq, dq) <= dedupEps * dedupEps) {
                rmCount(RM_COUNTER_RING_DUPLICATES);
                duplicate = true;
                break;
            }
        }
        if (!duplicate && ringCount < 4) {
            ringId[ringCount] = id;
            ringPos[ringCount] = cp;
            ringNormal[ringCount] = rmNodeNormal(id, cp);
            ringMat[ringCount] = rmRingMaterial(id);
            ringType[ringCount] = int(rmNodes[id].hsv0.w + 0.5);
            ringUv[ringCount] = rmNodes[id].hsv1.xy;
            ringHsv[ringCount] = rmNodes[id].hsv0.xyz;
            ++ringCount;
        }
    }
    if (ringCount < 3) return outBlend;

    // Rotate the polygon so the shared owner leads (identical rule to
    // emitSegment()): both sides of a chunk boundary then pick the same
    // triangle fan and material slot order.
    int owner = 0;
    for (int i = 1; i < ringCount; ++i) {
        if (rmOwnerLess(ringId[i], ringId[owner])) owner = i;
    }
    if (owner > 0) {
        uint rid[4]; vec3 rpos[4]; vec3 rnorm[4];
        int rmat[4]; int rtype[4]; vec2 ruv[4]; vec3 rhsv[4];
        for (int i = 0; i < ringCount; ++i) {
            int k = (i + owner) % ringCount;
            rid[i] = ringId[k];
            rpos[i] = ringPos[k];
            rnorm[i] = ringNormal[k];
            rmat[i] = ringMat[k];
            rtype[i] = ringType[k];
            ruv[i] = ringUv[k];
            rhsv[i] = ringHsv[k];
        }
        for (int i = 0; i < ringCount; ++i) {
            ringId[i] = rid[i];
            ringPos[i] = rpos[i];
            ringNormal[i] = rnorm[i];
            ringMat[i] = rmat[i];
            ringType[i] = rtype[i];
            ringUv[i] = ruv[i];
            ringHsv[i] = rhsv[i];
        }
    }

    // Barycentric blend on the same fan the raster emits: (0,1,2) and, for a
    // four-quadrant ring, (0,2,3). Choose the triangle containing the hit (the
    // least-negative minimum weight is the fallback when neither strictly does).
    int ci0 = 0, ci1 = 1, ci2 = 2;
    vec3 triW = vec3(1.0, 0.0, 0.0);
    bool haveWeights = false;
    if (ringCount == 3) {
        haveWeights = rmBary(baseHit, ringPos[0], ringPos[1], ringPos[2], triW);
    } else {
        vec3 w0, w1;
        bool ok0 = rmBary(baseHit, ringPos[0], ringPos[1], ringPos[2], w0);
        bool ok1 = rmBary(baseHit, ringPos[0], ringPos[2], ringPos[3], w1);
        float min0 = ok0 ? min(min(w0.x, w0.y), w0.z) : -1e9;
        float min1 = ok1 ? min(min(w1.x, w1.y), w1.z) : -1e9;
        if (ok0 && (min0 >= -0.02 || min1 < min0)) {
            ci0 = 0; ci1 = 1; ci2 = 2;
            triW = w0;
            haveWeights = true;
        } else if (ok1) {
            ci0 = 0; ci1 = 2; ci2 = 3;
            triW = w1;
            haveWeights = true;
        }
    }
    if (haveWeights && min(min(triW.x, triW.y), triW.z) < -0.5) {
        haveWeights = false; // wildly off the fan: use IDW below
    }

    if (!haveWeights) {
        // Inverse-distance fallback over the ring cells (still blends the
        // local brushes; only the weight shape differs from barycentrics).
        float dw[4];
        float eps2 = dedupEps * dedupEps;
        for (int i = 0; i < ringCount; ++i) {
            vec3 dq = ringPos[i] - baseHit;
            dw[i] = 1.0 / (dot(dq, dq) + eps2);
        }
        // Keep the three strongest quadrants (the raster never blends four).
        int i0 = 0, i1 = 1, i2 = 2;
        if (ringCount == 4) {
            int worst = 0;
            if (dw[1] < dw[worst]) worst = 1;
            if (dw[2] < dw[worst]) worst = 2;
            if (dw[3] > dw[worst]) {
                if (worst == 0) i0 = 3;
                else if (worst == 1) i1 = 3;
                else i2 = 3;
            }
        }
        ci0 = i0; ci1 = i1; ci2 = i2;
        triW = vec3(dw[i0], dw[i1], dw[i2]);
        float wsum = triW.x + triW.y + triW.z;
        if (wsum <= 1e-12) return outBlend;
        triW /= wsum;
    }

    // Clamp/renormalize the barycentrics (a hit can sit marginally outside the
    // dual triangle because the march samples the trilinear field).
    vec3 w = max(triW, vec3(0.0));
    float wsum = w.x + w.y + w.z;
    if (wsum <= 1e-12) return outBlend;
    w /= wsum;

    int mats[3] = int[3](ringMat[ci0], ringMat[ci1], ringMat[ci2]);
    int types[3] = int[3](ringType[ci0], ringType[ci1], ringType[ci2]);
    vec2 uvs[3] = vec2[3](ringUv[ci0], ringUv[ci1], ringUv[ci2]);
    vec3 hsvs[3] = vec3[3](ringHsv[ci0], ringHsv[ci1], ringHsv[ci2]);

    // Unique-slot compression, mirroring SolidRenderer.tesc exactly: slot 0 is
    // corner 0, slot 1 the first differing corner 1, slot 2 the first differing
    // corner 2. Corners with negative material indices get zero weight.
    int u0 = brushIsValid(mats[0]) ? mats[0] : -1;
    int u1 = -1;
    int u2 = -1;
    if (brushIsValid(mats[1]) && mats[1] != u0) u1 = mats[1];
    if (brushIsValid(mats[2]) && mats[2] != u0 && mats[2] != u1) u2 = mats[2];

    vec3 slotW = vec3(0.0);
    for (int i = 0; i < 3; ++i) {
        if (!brushIsValid(mats[i])) continue;
        if (mats[i] == u0) slotW.x += w[i];
        else if (mats[i] == u1) slotW.y += w[i];
        else slotW.z += w[i];
    }
    float slotSum = slotW.x + slotW.y + slotW.z;
    if (slotSum <= 1e-12 || u0 == -1) return outBlend;
    slotW /= slotSum;

    int type0 = brushIsValid(mats[0]) ? types[0] : 0;
    int type1 = (brushIsValid(mats[1]) && mats[1] != u0) ? types[1] : 0;
    int type2 = (brushIsValid(mats[2]) && mats[2] != u0 && mats[2] != u1) ? types[2] : 0;

    outBlend.indices = ivec3(u0, (u1 != -1) ? u1 : u0, (u2 != -1) ? u2 : u0);
    outBlend.types = ivec3(type0, (u1 != -1) ? type1 : type0,
                           (u2 != -1) ? type2 : type0);
    outBlend.weights = slotW;
    // Keep the legacy averaged scale for debug/displacement consumers, but
    // expose each unique slot's own scale for shading.
    outBlend.uv = uvs[0] * w.x + uvs[1] * w.y + uvs[2] * w.z;
    outBlend.uvScales[0] = uvs[0];
    outBlend.uvScales[1] = u1 != -1 ? (mats[1] == u1 ? uvs[1] : uvs[2]) : uvs[0];
    outBlend.uvScales[2] = u2 != -1 ? uvs[2] : uvs[0];
    outBlend.hsv = hsvs[0] * w.x + hsvs[1] * w.y + hsvs[2] * w.z;
    // Smooth the per-cell analytic normals across the same fan. Both the
    // undisplaced solid path (rmResolveHitShading) and the curved water path
    // consume this blend to remove cell-boundary gradient jumps/facets.
    outBlend.normal = ringNormal[ci0] * w.x + ringNormal[ci1] * w.y + ringNormal[ci2] * w.z;
    return outBlend;
}

#endif // RAYMARCHHITRING_GLSL
