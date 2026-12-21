#ifndef OCTREE_RAYMARCH_ROOT_SCHEDULE_GLSL
#define OCTREE_RAYMARCH_ROOT_SCHEDULE_GLSL

// Front-to-back root interval schedule and root rejection boxes.
#include "RaymarchPrelude.glsl"

// Front-to-back root scheduling shared by the primary march and the water
// lobes. Each entry is the root's ray interval entry parameter; sorting by
// entry lets a root behind an already-found hit be skipped without marching
// it. The rejection box (see rmRootTestBox) is a conservative bound on every
// point the root march can sample, so a missed or behind-origin box cannot
// hide a crossing.
struct RmRootInterval {
    uint root;
    float t0;
    float t1;
};

// Stable insertion into the ascending-t0 list: roots with the same entry keep
// their table order, so exact ties select the same root as the old unsorted
// loop. t1 is retained so the march can reuse the caller's rejection-box slab
// result when displacement/tessellation is active.
void rmInsertRootInterval(inout RmRootInterval iv[RM_MAX_ROOTS],
                          inout int count, uint root, float t0, float t1) {
    int j = count;
    while (j > 0 && iv[j - 1].t0 > t0) {
        iv[j] = iv[j - 1];
        --j;
    }
    iv[j].root = root;
    iv[j].t0 = t0;
    iv[j].t1 = t1;
    ++count;
}

// Secondary/continuation traces see at most a handful of layer roots. Keep
// their interval schedule compact (8 entries instead of the primary's 32) and
// fall back to the historical unsorted loop when a scene exposes more; this
// avoids reserving a 32-entry invocation-local array in the shading modules.
const int RM_SECONDARY_MAX_ROOTS = 8;

void rmInsertSecondaryRootInterval(
    inout RmRootInterval iv[RM_SECONDARY_MAX_ROOTS],
    inout int count, uint root, float t0, float t1) {
    int j = count;
    while (j > 0 && iv[j - 1].t0 > t0) {
        iv[j] = iv[j - 1];
        --j;
    }
    iv[j].root = root;
    iv[j].t0 = t0;
    iv[j].t1 = t1;
    ++count;
}

// Root rejection box. The stored-cell surface AABB bounds the unbumped
// isosurface exactly, but solid displacement/snow can move the surface outside
// those cells, so the solid box expands by the conservative bounds. Water
// roots never take the material bump (rmField), so their surface AABB stays
// exact and also keeps the march out of the empty water-volume cells.
//
// The expanded box is clamped to the root node cube. rmMarchRoot descends the
// root node's stored cells inside that cube; a rejection box extending past
// the cube would hand rmMarchRoot an end plane beyond its last cell, where
// rmChildExitFast rejects every axis (exit plane behind the nudged point) and
// the traversal falls back to a fixed hair-length nudge per iteration until the
// step budget is exhausted. Clamping keeps the box conservative for rejection
// and sorting while guaranteeing the marched interval stays inside the root
// cube.
void rmRootTestBox(uint root, out vec3 mn, out vec3 mx) {
    const uint node = rmRoots[root].node;
    const vec3 cubeMin = rmNodeMin(node);
    const vec3 cubeMax = cubeMin + vec3(rmNodeSize(node));
    const bool displacedSolid =
        (ubo.displacementEnabled != 0u || ubo.tessellationEnabled != 0u ||
         ubo.surfaceRuntime.x != 0u) &&
        rmRoots[root].kind != 1u;
    mn = rmRoots[root].surfaceMin.xyz;
    mx = rmRoots[root].surfaceMax.xyz;
    float bound = 0.0;
    if (displacedSolid) bound += max(ubo.displacementMaxBound, 0.0);
    // Snow can push the solid isosurface outside the stored surface AABB.
    if (rmRoots[root].kind != 1u && snowActive()) bound += snowHeightBound();
    if (bound > 0.0) {
        vec3 b = vec3(bound);
        mn -= b;
        mx += b;
    }
    mn = max(mn, cubeMin);
    mx = min(mx, cubeMax);
}

// True when displacement/tessellation is active, so the caller's slab result
// for the clamped conservative rejection box can be reused by rmMarchRoot
// instead of re-testing the root cube.
bool rmRootBoxIsCube() {
    return ubo.displacementEnabled != 0u || ubo.tessellationEnabled != 0u ||
           ubo.surfaceRuntime.x != 0u;
}

#endif // RAYMARCHROOTSCHEDULE_GLSL
