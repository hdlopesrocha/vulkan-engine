#ifndef VIRTUAL_SDF_OCTREE_GLSL
#define VIRTUAL_SDF_OCTREE_GLSL

// ── Shared Virtual SDF Octree (SVSO, experimental) ─────────────────────────
//
// Temporary hierarchical acceleration for PROCEDURAL SDF regions. The real
// octree node table is never modified and no CPU geometry/upload is involved:
// every virtual cell is a spatial sub-cube of the current real node,
// identified by (real node index, subdivision depth, octant path). The AABB is
// derived from the owning real node cube on demand, so a cell needs no stored
// bounds.
//
// Conservative interval bound
// ---------------------------
// For a Lipschitz-continuous field F with a proven regional bound L over the
// virtual cell B and a sample F(s) at s in B:
//
//     F(s) - L * r <= F(x) <= F(s) + L * r
//
// where r = max_{x in B} |x - s|:
//   * centre sample:  r = sqrt(3)/2 * cellSize
//   * corner sample:  r = sqrt(3)   * cellSize
//   * early-out base sample (|base| beyond the material/snow band): only the
//     sign direction is proven, so the interval is one-sided:
//       F(s) > 0 -> [clearance - L*r, +inf)
//       F(s) < 0 -> (-inf, -clearance + L*r]
//     This still proves outside (lower > 0) or inside (upper < 0).
//
// Multiple samples intersect their intervals. `rmFieldExLip`'s `lip` is a
// regional bound only for procedural shift/CSG branches: `LB` is constant over
// the node and the procedural Lipschitz metadata is material-global. Snow and
// legacy height displacement use point-local normal-derivative bounds, so
// virtual pruning is disabled for those fields. Non-finite/invalid bounds never
// prune. Material-cell discontinuities are handled by proving the whole cell
// lies inside one integer lattice cell (conservative warp Jacobian bound);
// otherwise the cell subdivides and a leaf at the discontinuity falls back to
// the exact march.
//
// Pruning rules:
//   lower > margin   => entire cell outside (skip)
//   upper < -margin  => entire cell inside (skip only after the ray is already
//                       proven inside; entering an inside cell from outside
//                       returns to the exact march so the front crossing cannot
//                       be skipped)
//   otherwise inconclusive: subdivide or fall back to the exact marcher at the
//   unresolved leaf.
//
// Shared cache (set=3 binding=5):
//   A bounded direct-mapped hash table (per frame slot) keyed by the full
//   inputs that define the field: real node (23 bits), virtual depth (4),
//   octant path (18), sampling strategy (3), material code (10), 64-bit octree
//   table revision and 64-bit material/lab/transform revision. Entries are
//   immutable once published (state 0 -> 1 writing -> 2 ready) and the buffer
//   is cleared by a GPU transfer fill + barrier at the start of every frame
//   slot use, so a reader can never observe a previous frame's bounds or a
//   half-written entry. A collision/rejected publication is a miss that computes
//   locally without waiting and never accepts mismatched data.
//
// Bindings added to set 3 (fragment stage; only the experimental SVSO trace
// module includes this file):
//   binding 5 = VsoCacheBuffer (storage buffer, 40 B/entry, direct mapped)
//   binding 6 = VsoStatsBuffer (storage buffer, 32 uint counters, opt-in)
//
// The normal flat/procedural trace modules do not include this file.

struct VsoCacheEntry {
    uint key0;
    uint key1;
    uint key2;
    uint key3;
    uint key4;
    uint key5;
    uint state;   // 0 = empty, 1 = writing, 2 = ready (immutable this frame)
    float lower;  // conservative cell interval lower bound
    float upper;  // conservative cell interval upper bound
    uint flags;   // bit 0 = valid finite bounds
};

layout(std430, set = 3, binding = 5) buffer VsoCacheBuffer {
    VsoCacheEntry vsoCache[];
};

layout(std430, set = 3, binding = 6) buffer VsoStatsBuffer {
    uint vsoStats[];
};

// PushConstant::virtualFlags bits (mirrors OctreeRaymarchRenderer).
const uint VSO_FLAG_ENABLED = 1u;  // bit 0: local virtual hierarchy
const uint VSO_FLAG_SHARED  = 2u;  // bit 1: shared GPU hash cache
const uint VSO_FLAG_STATS   = 4u;  // bit 2: detailed atomic statistics

// PushConstant::virtualStrategy bits.
const uint VSO_STRATEGY_MODE_MASK = 3u;
const uint VSO_STRATEGY_CENTRE = 0u;
const uint VSO_STRATEGY_CORNERS = 1u;
const uint VSO_STRATEGY_ADAPTIVE = 2u;
const uint VSO_STRATEGY_PARENT_REUSE = 4u;

// Compile-time limits. The node cap (7.34M) fits in 23 bits; the material
// code fits in 10 bits (8-bit base index + procedural + lab flags); octant
// paths fit in 18 bits for at most 6 levels.
const int VSO_MAX_DEPTH_LIMIT = 6;
const int VSO_STACK_CAP = 32;
const uint VSO_STATS_COUNT = 32u;

// Statistics buffer indices (mirrored by the renderer's readback labels).
const uint VSO_STAT_NODE_VISITS      = 0u;
const uint VSO_STAT_SUBDIVISIONS     = 1u;
const uint VSO_STAT_PRUNED_OUTSIDE   = 2u;
const uint VSO_STAT_PRUNED_INSIDE    = 3u;
const uint VSO_STAT_CACHE_HITS       = 4u;
const uint VSO_STAT_CACHE_MISSES     = 5u;
const uint VSO_STAT_CACHE_COLLISIONS = 6u;
const uint VSO_STAT_CACHE_WRITES     = 7u;
const uint VSO_STAT_FALLBACK         = 8u;
const uint VSO_STAT_BOUNDS_UNAVAIL   = 9u;
const uint VSO_STAT_MAX_DEPTH        = 10u;
const uint VSO_STAT_DEPTH_SUM        = 11u;
const uint VSO_STAT_EXACT_EVALS      = 12u;
const uint VSO_STAT_EXACT_PROC_EVALS = 13u;
const uint VSO_STAT_VIRTUAL_EVALS    = 14u;
const uint VSO_STAT_EVALS_SAVED      = 15u;
const uint VSO_STAT_RAYS_WITH_VISITS = 16u;

// Invocation-local per-ray counters (reset at the start of a camera ray).
uint vsoRayNodeVisits = 0u;
uint vsoRaySubdivisions = 0u;
uint vsoRayPrunedOutside = 0u;
uint vsoRayPrunedInside = 0u;
uint vsoRayCacheHits = 0u;
uint vsoRayCacheMisses = 0u;
uint vsoRayCacheCollisions = 0u;
uint vsoRayCacheWrites = 0u;
uint vsoRayFallback = 0u;
uint vsoRayBoundsUnavailable = 0u;
uint vsoRayMaxDepth = 0u;
uint vsoRayDepthSum = 0u;
uint vsoRayExactFieldEvals = 0u;
uint vsoRayExactProcFieldEvals = 0u;
uint vsoRayVirtualSampleEvals = 0u;
uint vsoRayFieldEvalsSaved = 0u;

// Unresolved virtual leaf held for the current ray. While the exact march
// stays inside it, the hierarchy is not re-traversed for every exact step.
bool vsoHoldValid = false;
uint vsoHoldNode = 0xFFFFFFFFu;
vec3 vsoHoldMin = vec3(0.0);
float vsoHoldSize = 0.0;
bool vsoBudgetExhausted = false;

// Last processed cell, used only by the boundary debug view.
bool vsoDbgValid = false;
uint vsoDbgNode = 0xFFFFFFFFu;
uint vsoDbgDepth = 0u;
vec3 vsoDbgCellMin = vec3(0.0);
float vsoDbgCellSize = 0.0;
float vsoDbgT = 0.0;

void rmVsoResetRay() {
    vsoRayNodeVisits = 0u;
    vsoRaySubdivisions = 0u;
    vsoRayPrunedOutside = 0u;
    vsoRayPrunedInside = 0u;
    vsoRayCacheHits = 0u;
    vsoRayCacheMisses = 0u;
    vsoRayCacheCollisions = 0u;
    vsoRayCacheWrites = 0u;
    vsoRayFallback = 0u;
    vsoRayBoundsUnavailable = 0u;
    vsoRayMaxDepth = 0u;
    vsoRayDepthSum = 0u;
    vsoRayExactFieldEvals = 0u;
    vsoRayExactProcFieldEvals = 0u;
    vsoRayVirtualSampleEvals = 0u;
    vsoRayFieldEvalsSaved = 0u;
    vsoHoldValid = false;
    vsoHoldNode = 0xFFFFFFFFu;
    vsoHoldMin = vec3(0.0);
    vsoHoldSize = 0.0;
    vsoBudgetExhausted = false;
    vsoDbgValid = false;
    vsoDbgNode = 0xFFFFFFFFu;
    vsoDbgDepth = 0u;
    vsoDbgCellMin = vec3(0.0);
    vsoDbgCellSize = 0.0;
    vsoDbgT = 0.0;
}

void rmVsoStatFlushAdd(uint index, uint value) {
    if (value == 0u || index >= VSO_STATS_COUNT) return;
    atomicAdd(vsoStats[index], value);
}

void rmVsoFlushStats() {
    if ((pc.virtualFlags & VSO_FLAG_STATS) == 0u) return;
    rmVsoStatFlushAdd(VSO_STAT_NODE_VISITS, vsoRayNodeVisits);
    rmVsoStatFlushAdd(VSO_STAT_SUBDIVISIONS, vsoRaySubdivisions);
    rmVsoStatFlushAdd(VSO_STAT_PRUNED_OUTSIDE, vsoRayPrunedOutside);
    rmVsoStatFlushAdd(VSO_STAT_PRUNED_INSIDE, vsoRayPrunedInside);
    rmVsoStatFlushAdd(VSO_STAT_CACHE_HITS, vsoRayCacheHits);
    rmVsoStatFlushAdd(VSO_STAT_CACHE_MISSES, vsoRayCacheMisses);
    rmVsoStatFlushAdd(VSO_STAT_CACHE_COLLISIONS, vsoRayCacheCollisions);
    rmVsoStatFlushAdd(VSO_STAT_CACHE_WRITES, vsoRayCacheWrites);
    rmVsoStatFlushAdd(VSO_STAT_FALLBACK, vsoRayFallback);
    rmVsoStatFlushAdd(VSO_STAT_BOUNDS_UNAVAIL, vsoRayBoundsUnavailable);
    if (vsoRayMaxDepth > 0u) atomicMax(vsoStats[VSO_STAT_MAX_DEPTH], vsoRayMaxDepth);
    rmVsoStatFlushAdd(VSO_STAT_DEPTH_SUM, vsoRayDepthSum);
    rmVsoStatFlushAdd(VSO_STAT_EXACT_EVALS, vsoRayExactFieldEvals);
    rmVsoStatFlushAdd(VSO_STAT_EXACT_PROC_EVALS, vsoRayExactProcFieldEvals);
    rmVsoStatFlushAdd(VSO_STAT_VIRTUAL_EVALS, vsoRayVirtualSampleEvals);
    rmVsoStatFlushAdd(VSO_STAT_EVALS_SAVED, vsoRayFieldEvalsSaved);
    if (vsoRayNodeVisits > 0u)
        rmVsoStatFlushAdd(VSO_STAT_RAYS_WITH_VISITS, 1u);
}

bool rmVsoLocalEnabled() {
    return (pc.virtualFlags & VSO_FLAG_ENABLED) != 0u &&
           pc.virtualMaxNodes > 0u &&
           pc.virtualMaxDepth >= 1u;
}

bool rmVsoSharedEnabled() {
    return rmVsoLocalEnabled() &&
           (pc.virtualFlags & VSO_FLAG_SHARED) != 0u;
}

// True only for a live procedural displacement/CSG field whose `lip` from
// `rmFieldExLip` is regional (not a point-local normal-derivative bound).
bool rmVsoMaterialProcedural(int material) {
    if (!brushIsValid(material)) return false;
    if (snowActive()) return false;
    RmDisplacement d = rmDisplacementParams(material);
    if (!(d.enabled && d.procedural)) return false;
    return true;
}

// Cell bounds derived from the owning real node + path code. Path bits pack
// octant slots (x*4 + y*2 + z) from the root to the leaf, oldest digit first.
void rmVsoCellBounds(uint node, uint depth, uint path, out vec3 mn, out float sz) {
    vec3 base = rmNodeMin(node);
    float rootSize = rmNodeSize(node);
    float s = rootSize;
    mn = base;
    for (int l = 0; l < int(depth); ++l) {
        s *= 0.5;
        uint shift = uint(3 * (int(depth) - 1 - l));
        uint digit = (path >> shift) & 7u;
        if ((digit & 4u) != 0u) mn.x += s;
        if ((digit & 2u) != 0u) mn.y += s;
        if ((digit & 1u) != 0u) mn.z += s;
    }
    sz = s;
}

bool rmVsoHoldContains(uint node, vec3 p) {
    if (!vsoHoldValid || vsoHoldNode != node) return false;
    float eps = max(vsoHoldSize * 1.0e-5, 1.0e-7);
    return all(greaterThanEqual(p, vsoHoldMin - vec3(eps))) &&
           all(lessThanEqual(p, vsoHoldMin + vec3(vsoHoldSize + eps)));
}

void rmVsoSetHold(uint node, vec3 mn, float sz) {
    vsoHoldValid = true;
    vsoHoldNode = node;
    vsoHoldMin = mn;
    vsoHoldSize = sz;
}

// Conservative proof that the whole q-space ball (qCenter, rQ) is inside one
// integer proc3Cell lattice cell (no material discontinuity inside the virtual
// cell). Uses the conservative warp Jacobian operator bound Jw; the ray-march
// clamp proc3CellBoundaryDistanceFields uses a tighter per-axis velocity bound.
bool rmVsoRegionInsideOneCell(const ProceduralTextureParamsGpu p,
                              vec3 qCenter, float rQ) {
    vec3 cnt, offset;
    int bond;
    bool useWarp;
    if (!proc3CellLattice(p, cnt, bond, offset, useWarp)) return true;
    const float amount = useWarp ? clamp(p.shapeB.y, 0.0, 2.0) * 0.02 : 0.0;
    const float Jw = procLipWarpJacobian(amount);
    vec3 base = qCenter;
    if (useWarp && amount > 1.0e-4) {
        float seed = float(p.header.w % 100000u) + 13.0;
        base = proc3Warp(qCenter, amount, seed);
    }
    vec3 c = (base + offset) * cnt;
    vec3 delta = cnt * Jw * max(rQ, 0.0) + vec3(1.0e-5);
    // The bond stagger depends only on the Y row; prove Y is fixed first.
    float fy = fract(c.y);
    if (fy <= delta.y || (1.0 - fy) <= delta.y) return false;
    if (bond == 1) {
        float row = mod(floor(c.y), cnt.y);
        float st = mod(row, 2.0) * 0.5;
        c.x += st;
        c.z += st;
    } else if (bond == 2) {
        float row = mod(floor(c.y), cnt.y);
        c.x += mod(row, 3.0) / 3.0;
    } else if (bond == 3) {
        float row = mod(floor(c.y), cnt.y);
        c.x += mod(row, 2.0) * 0.5;
    }
    vec3 f = fract(c);
    if (f.x <= delta.x || (1.0 - f.x) <= delta.x) return false;
    if (f.z <= delta.z || (1.0 - f.z) <= delta.z) return false;
    return true;
}

bool rmVsoMaterialCellSafe(uint node, int material, vec3 center,
                           float halfDiag) {
    vec2 uvS = rmNodes[node].hsv1.xy;
    if (proc3IsLabBrush(material)) {
        const int count = procLabActiveCount();
        vec3 baseCoord = procLabBaseCoord(center);
        float mappingScale = proceduralLab.mapping.x > 0.5
            ? max(abs(proceduralLab.mapping.y), 1.0e-6) : 1.0;
        float rBase = halfDiag * mappingScale;
        float globalScale = max(proceduralLab.backgroundResponse.w, 1.0e-4);
        for (int i = 0; i < count; ++i) {
            ProceduralLabEntryGpu e = proceduralLab.entries[i];
            float ws = procLabEntryWorldScale(
                uvS, globalScale * e.coverage.y);
            if (!rmVsoRegionInsideOneCell(e.params, baseCoord * ws, rBase * ws))
                return false;
        }
        return true;
    }
    ProceduralTextureParamsGpu pp = proc3BrushParams(material);
    float ws = proc3WorldScale(uvS, 1.0);
    return rmVsoRegionInsideOneCell(pp, center * ws, halfDiag * ws);
}

// Evaluate one conservative field interval at `pos` with the maximal distance
// `radius` to the cell corners. Returns false when any bound is non-finite or
// unusable; callers then fall back to the exact march and never prune.
bool rmVsoEvalAt(uint node, int material, vec3 pos, float radius,
                 out float lo, out float hi) {
    ++vsoRayVirtualSampleEvals;
    float baseD;
    float maxDisp;
    float lip;
    float clearance;
    bool csgD;
    float d = rmFieldExLip(node, pos, material, false, baseD, maxDisp, csgD,
                           lip, clearance);
    if (!rmIsFinite(d) || !rmIsFinite(lip) || !(lip > 0.0) ||
        !rmIsFinite(clearance) || !(clearance >= 0.0))
        return false;
    // Small inflation protects against float round-off in the Lipschitz bound
    // and the cell diagonal; never prune on a boundary tie.
    float Lsafe = lip * 1.0005 + 1.0e-6;
    float rsafe = max(radius, 0.0) * 1.0005 + 1.0e-6;
    float spread = Lsafe * rsafe;
    if (!rmIsFinite(spread)) return false;
    if (d > 0.0) {
        lo = clearance - spread;
        hi = 1.0e30;
    } else if (d < 0.0) {
        lo = -1.0e30;
        hi = -clearance + spread;
    } else {
        lo = -spread;
        hi = spread;
    }
    return rmIsFinite(lo) && rmIsFinite(hi);
}

bool rmVsoIntervalResolved(float lo, float hi, float cellSize) {
    float margin = max(cellSize * 1.0e-5, 1.0e-6);
    return lo > margin || hi < -margin;
}

// Sample the virtual cell (centre, fixed corners or adaptive corners) and
// return the intersection of the sample intervals. The cell diagonal radii
// are exact for a cube: sqrt(3)/2 * s from the centre, sqrt(3) * s from a corner.
bool rmVsoComputeCellInterval(uint node, int material, vec3 cellMin,
                              float cellSize, out float lo, out float hi) {
    lo = -1.0e30;
    hi = 1.0e30;
    uint mode = pc.virtualStrategy & VSO_STRATEGY_MODE_MASK;
    bool adaptive = (mode == VSO_STRATEGY_ADAPTIVE || mode == 3u);
    bool corners = (mode == VSO_STRATEGY_CORNERS || adaptive);
    const int sampleCount = corners ? 9 : 1;
    const float rCentre = 0.866025403784 * cellSize;
    const float rCorner = 1.732050807569 * cellSize;
    // Centre and corners share one rmVsoEvalAt() call site (a second static
    // site duplicates the complete field evaluator after inlining).
    for (int s = 0; s < 9; ++s) {
        if (s >= sampleCount) break;
        vec3 pos;
        float radius;
        if (s == 0) {
            pos = cellMin + vec3(0.5 * cellSize);
            radius = rCentre;
        } else {
            const int c = s - 1;
            pos = cellMin + vec3((c & 4) != 0 ? 1.0 : 0.0,
                                 (c & 2) != 0 ? 1.0 : 0.0,
                                 (c & 1) != 0 ? 1.0 : 0.0) * cellSize;
            radius = rCorner;
        }
        float sLo, sHi;
        if (!rmVsoEvalAt(node, material, pos, radius, sLo, sHi)) return false;
        lo = max(lo, sLo);
        hi = min(hi, sHi);
        if (!(lo <= hi)) return false;
        if (s == 0) {
            if (!corners) return true;
            if (adaptive && rmVsoIntervalResolved(lo, hi, cellSize)) return true;
        } else if (adaptive && rmVsoIntervalResolved(lo, hi, cellSize)) {
            break;
        }
    }
    return true;
}

uint rmVsoHashKeys(uint k0, uint k1, uint k2, uint k3, uint k4, uint k5) {
    uint h = 0x9E3779B9u;
    h = (h ^ k0) * 0x85EBCA6Bu; h ^= h >> 13;
    h = (h ^ k1) * 0xC2B2AE35u; h ^= h >> 16;
    h = (h ^ k2) * 0x27D4EB2Fu; h ^= h >> 15;
    h = (h ^ k3) * 0x165667B1u; h ^= h >> 13;
    h = (h ^ k4) * 0x9E3779B1u; h ^= h >> 16;
    h = (h ^ k5) * 0x85EBCA77u; h ^= h >> 13;
    return h;
}

bool rmVsoCacheKeyMatches(uint slot, uint k0, uint k1, uint k2, uint k3,
                          uint k4, uint k5) {
    return vsoCache[slot].key0 == k0 && vsoCache[slot].key1 == k1 &&
           vsoCache[slot].key2 == k2 && vsoCache[slot].key3 == k3 &&
           vsoCache[slot].key4 == k4 && vsoCache[slot].key5 == k5;
}

// Classify one virtual cell with conservative intervals. `smpLo/smpHi` are
// the cell-local sample bounds (cached without parent interval); the caller
// intersects them with the inherited parent interval.
bool rmVsoClassifyCell(uint node, int material, uint depth, uint path,
                       vec3 cellMin, float cellSize,
                       out float smpLo, out float smpHi) {
    uint k0 = (node & 0x7FFFFFu) |
              ((depth & 15u) << 23u) |
              ((pc.virtualStrategy & 7u) << 27u);
    uint baseIdx = uint(max(brushBaseIndex(material), 0)) & 0xFFu;
    uint matCode = baseIdx;
    if (brushIsProcedural(material)) matCode |= 0x100u;
    if (proc3IsLabBrush(material)) matCode |= 0x200u;
    uint k1 = (path & 0x3FFFFu) | ((matCode & 0x3FFu) << 18u);
    uint k2 = pc.tableVersion;
    uint k3 = pc.virtualTableRevHi;
    uint k4 = pc.virtualMaterialRevLo;
    uint k5 = pc.virtualMaterialRevHi;

    bool useShared = rmVsoSharedEnabled() && vsoCache.length() > 0u;
    uint slot = 0u;
    bool claimed = false;
    if (useShared) {
        slot = rmVsoHashKeys(k0, k1, k2, k3, k4, k5) % uint(vsoCache.length());
        uint st = atomicAdd(vsoCache[slot].state, 0u);
        if (st == 2u) {
            memoryBarrierBuffer();
            if (rmVsoCacheKeyMatches(slot, k0, k1, k2, k3, k4, k5) &&
                (vsoCache[slot].flags & 1u) != 0u) {
                float lo = vsoCache[slot].lower;
                float hi = vsoCache[slot].upper;
                if (rmIsFinite(lo) && rmIsFinite(hi)) {
                    ++vsoRayCacheHits;
                    ++vsoRayFieldEvalsSaved;
                    smpLo = lo;
                    smpHi = hi;
                    return true;
                }
            }
            ++vsoRayCacheMisses;
            ++vsoRayCacheCollisions;
        } else {
            ++vsoRayCacheMisses;
            if (st == 0u) {
                uint old = atomicCompSwap(vsoCache[slot].state, 0u, 1u);
                if (old == 0u) {
                    claimed = true;
                } else {
                    ++vsoRayCacheCollisions;
                }
            } else {
                // Another invocation is writing this slot (or a transient
                // unexpected state): compute locally, never wait or publish.
                ++vsoRayCacheCollisions;
            }
        }
    }

    float lo, hi;
    if (!rmVsoComputeCellInterval(node, material, cellMin, cellSize, lo, hi)) {
        if (claimed) atomicExchange(vsoCache[slot].state, 0u);
        return false;
    }
    if (claimed) {
        vsoCache[slot].key0 = k0;
        vsoCache[slot].key1 = k1;
        vsoCache[slot].key2 = k2;
        vsoCache[slot].key3 = k3;
        vsoCache[slot].key4 = k4;
        vsoCache[slot].key5 = k5;
        vsoCache[slot].lower = lo;
        vsoCache[slot].upper = hi;
        vsoCache[slot].flags = 1u;
        // Publish the bounds before the ready state so a reader that observes
        // state == 2 is guaranteed to see the written key and interval.
        memoryBarrierBuffer();
        atomicExchange(vsoCache[slot].state, 2u);
        ++vsoRayCacheWrites;
    }
    smpLo = lo;
    smpHi = hi;
    return true;
}

// One virtual-traversal attempt over [tBegin, tLimit] inside the current real
// node/material. It skips proven-outside cells, skips proven-inside cells only
// when the ray was already inside, subdivides inconclusive/material-boundary
// cells near-to-far and returns the first unresolved leaf/unsupported region to
// the exact march (or advances to tLimit when the whole interval was pruned).
bool rmVsoAdvance(uint node, int material, vec3 ro, vec3 rd, vec3 invDir,
                  float tBegin, float tLimit, bool prevInside,
                  out float tOut, out bool outPrevInside,
                  out bool outPrevOutside) {
    tOut = tBegin;
    outPrevInside = prevInside;
    outPrevOutside = false;
    if (!rmVsoLocalEnabled() || vsoBudgetExhausted || !(tLimit > tBegin))
        return false;
    vec3 startP = ro + rd * tBegin;
    if (rmVsoHoldContains(node, startP)) return false;

    vec3 rootMin = rmNodeMin(node);
    float rootSize = rmNodeSize(node);
    float r0, r1;
    if (!rmRayBoxInv(rootMin, rootSize, ro, invDir, r0, r1)) return false;
    r0 = max(max(r0, tBegin), 0.0);
    r1 = min(r1, tLimit);
    float tEps = max(1.0e-6 * max(1.0, abs(r0)), 1.0e-9);
    if (!(r1 > r0 + tEps)) return false;
    if (r0 > tBegin + max(rootSize * 1.0e-5, 1.0e-6)) return false;

    const uint maxDepth = clamp(pc.virtualMaxDepth, 1u,
                                uint(VSO_MAX_DEPTH_LIMIT));
    const int maxNodes = max(int(pc.virtualMaxNodes), 1);
    const bool reuseParent =
        (pc.virtualStrategy & VSO_STRATEGY_PARENT_REUSE) != 0u;

    uint stCode[VSO_STACK_CAP];
    float stLo[VSO_STACK_CAP];
    float stHi[VSO_STACK_CAP];
    int sp = 0;
    stCode[sp] = 0u; // depth 0, path 0
    stLo[sp] = -1.0e30;
    stHi[sp] = 1.0e30;
    ++sp;

    float skippedTo = tBegin;
    bool insideState = prevInside;
    bool outsideState = false;
    bool sawAdvance = false;

    while (sp > 0) {
        if (vsoRayNodeVisits >= uint(maxNodes)) {
            ++vsoRayFallback;
            vsoBudgetExhausted = true;
            break;
        }
        --sp;
        uint code = stCode[sp];
        float parentLo = stLo[sp];
        float parentHi = stHi[sp];
        uint depth = (code >> 24u) & 15u;
        uint path = code & 0x3FFFFu;
        vec3 cellMin;
        float cellSize;
        rmVsoCellBounds(node, depth, path, cellMin, cellSize);

        float c0, c1;
        if (!rmRayBoxInv(cellMin, cellSize, ro, invDir, c0, c1)) continue;
        c0 = max(max(c0, tBegin), skippedTo);
        c1 = min(c1, tLimit);
        float epsT = max(1.0e-6 * max(1.0, abs(c0)), 1.0e-9);
        if (!(c1 > c0 + epsT)) continue;
        float gapTol = max(cellSize * 1.0e-4,
                           1.0e-6 * max(1.0, abs(skippedTo)));
        if (c0 > skippedTo + gapTol) {
            // Never jump over an uncovered gap.
            ++vsoRayFallback;
            break;
        }
        if (c0 < skippedTo) c0 = skippedTo;

        ++vsoRayNodeVisits;
        ++vsoRayDepthSum;
        vsoRayMaxDepth = max(vsoRayMaxDepth, depth);
        vsoDbgValid = true;
        vsoDbgNode = node;
        vsoDbgDepth = depth;
        vsoDbgCellMin = cellMin;
        vsoDbgCellSize = cellSize;
        vsoDbgT = c0;

        bool leaf = depth >= maxDepth ||
                    (pc.virtualMinCellSize > 0.0 &&
                     cellSize <= pc.virtualMinCellSize);
        float halfDiag = 0.866025403784 * cellSize;
        bool materialSafe = rmVsoMaterialCellSafe(
            node, material, cellMin + vec3(0.5 * cellSize), halfDiag);

        float cellLo = parentLo;
        float cellHi = parentHi;
        bool boundsInvalid = false;
        bool classified = false;
        int cls = 0; // 0 inconclusive, 1 outside, 2 inside

        if (materialSafe) {
            float smpLo, smpHi;
            if (rmVsoClassifyCell(node, material, depth, path, cellMin,
                                  cellSize, smpLo, smpHi)) {
                cellLo = max(parentLo, smpLo);
                cellHi = min(parentHi, smpHi);
                if (cellLo <= cellHi) {
                    // Margin prevents pruning on a boundary tie or round-off.
                    float margin = max(cellSize * 1.0e-5, 1.0e-6);
                    if (cellLo > margin) cls = 1;
                    else if (cellHi < -margin) cls = 2;
                    classified = true;
                } else {
                    boundsInvalid = true;
                }
            } else {
                boundsInvalid = true;
            }
        } else {
            // A cell crossing a material-cell lattice face has no valid
            // continuous Lipschitz bound; subdivide it until it lies inside one
            // lattice cell, or fall back at the leaf.
            boundsInvalid = false;
        }

        if (classified && cls == 1) {
            ++vsoRayPrunedOutside;
            ++vsoRayFieldEvalsSaved;
            skippedTo = max(skippedTo, c1);
            insideState = false;
            outsideState = true;
            sawAdvance = true;
            continue;
        }
        if (classified && cls == 2) {
            if (insideState) {
                ++vsoRayPrunedInside;
                ++vsoRayFieldEvalsSaved;
                skippedTo = max(skippedTo, c1);
                insideState = true;
                outsideState = false;
                sawAdvance = true;
                continue;
            }
            // Entering an inside cell from outside/unknown: the exact march must
            // sample at the cell entry to resolve the front crossing.
            ++vsoRayFallback;
            break;
        }

        if (leaf) {
            if (materialSafe && (boundsInvalid || !classified)) {
                if (boundsInvalid) ++vsoRayBoundsUnavailable;
            } else if (!materialSafe) {
                ++vsoRayBoundsUnavailable;
            }
            ++vsoRayFallback;
            rmVsoSetHold(node, cellMin, cellSize);
            break;
        }

        // Subdivide the cell. Only children intersecting the ray are pushed;
        // they are inserted near-to-far so the nearest child is popped first.
        ++vsoRaySubdivisions;
        float childSize = 0.5 * cellSize;
        float childLo = reuseParent ? cellLo : -1.0e30;
        float childHi = reuseParent ? cellHi : 1.0e30;
        uint chCode[8];
        float chT0[8];
        int nch = 0;
        for (int slot = 0; slot < 8; ++slot) {
            vec3 childMin = cellMin + vec3(
                (slot & 4) != 0 ? childSize : 0.0,
                (slot & 2) != 0 ? childSize : 0.0,
                (slot & 1) != 0 ? childSize : 0.0);
            float d0, d1;
            if (!rmRayBoxInv(childMin, childSize, ro, invDir, d0, d1)) continue;
            d0 = max(max(d0, c0), skippedTo);
            d1 = min(min(d1, c1), tLimit);
            float e = max(1.0e-6 * max(1.0, abs(d0)), 1.0e-9);
            if (!(d1 > d0 + e)) continue;
            uint childPath = (path << 3u) | uint(slot);
            uint childCode = ((depth + 1u) << 24u) | (childPath & 0x3FFFFu);
            // Insertion sort by increasing entry t.
            int ins = nch;
            while (ins > 0 && chT0[ins - 1] > d0) {
                if (ins < 8) {
                    chCode[ins] = chCode[ins - 1];
                    chT0[ins] = chT0[ins - 1];
                }
                --ins;
            }
            if (ins < 8) {
                chCode[ins] = childCode;
                chT0[ins] = d0;
                if (nch < 8) ++nch;
            }
        }
        if (nch == 0) {
            ++vsoRayFallback;
            rmVsoSetHold(node, cellMin, cellSize);
            break;
        }
        bool overflow = false;
        for (int i = nch - 1; i >= 0; --i) {
            if (sp >= VSO_STACK_CAP) {
                overflow = true;
                break;
            }
            stCode[sp] = chCode[i];
            stLo[sp] = childLo;
            stHi[sp] = childHi;
            ++sp;
        }
        if (overflow) {
            ++vsoRayFallback;
            rmVsoSetHold(node, cellMin, cellSize);
            break;
        }
    }

    tOut = skippedTo;
    outPrevInside = insideState;
    outPrevOutside = outsideState;
    return sawAdvance && skippedTo > tBegin;
}

// ── Debug visualization colors (evaluated in the SVSO trace variant) ────────
vec3 rmVsoHeat(float t) {
    t = clamp(t, 0.0, 1.0);
    vec3 heat = mix(vec3(0.05, 0.12, 0.85), vec3(0.05, 0.85, 0.20),
                    clamp(t * 2.0, 0.0, 1.0));
    return mix(heat, vec3(0.95, 0.18, 0.05),
               clamp(t * 2.0 - 1.0, 0.0, 1.0));
}

vec4 rmVsoDebugColor(vec3 ro, vec3 rd, bool hit, vec3 hitPos, uint hitNode,
                     float hitT, int mode) {
    float maxDepth = max(float(pc.virtualMaxDepth), 1.0);
    float depthT = clamp(float(vsoRayMaxDepth) / maxDepth, 0.0, 1.0);
    if (mode == DEBUG_MODE_VIRTUAL_SDF_DEPTH) {
        vec3 c = rmVsoHeat(depthT);
        if (vsoRayNodeVisits == 0u) c = vec3(0.05);
        return vec4(c, 1.0);
    }
    if (mode == DEBUG_MODE_VIRTUAL_SDF_BOUNDARIES) {
        uint dbgNode = hit ? hitNode : vsoDbgNode;
        if (dbgNode == 0xFFFFFFFFu || rmNodeSize(dbgNode) <= 0.0)
            return vec4(0.04, 0.05, 0.07, 1.0);
        vec3 p = hit ? hitPos : ro + rd * vsoDbgT;
        uint depth = min(vsoRayMaxDepth, uint(maxDepth));
        float cellSize = rmNodeSize(dbgNode) / float(1u << depth);
        vec3 local = (p - rmNodeMin(dbgNode)) / max(cellSize, 1.0e-6);
        vec3 f = fract(local);
        vec3 e = min(f, 1.0 - f);
        float edge = min(min(e.x, e.y), e.z);
        float line = 1.0 - smoothstep(0.0, 0.06, edge);
        vec3 base = mix(vec3(0.03, 0.04, 0.08), vec3(0.10, 0.30, 0.55),
                        depthT);
        vec3 c = mix(base, vec3(0.60, 0.95, 1.0), line);
        // Depth contour bands hint at subdivision level.
        float band = 1.0 - smoothstep(0.0, 0.05,
                                      abs(fract(depthT * 6.0) - 0.5));
        c = mix(c, vec3(1.0, 0.85, 0.25), band * 0.25);
        return vec4(c, 1.0);
    }
    if (mode == DEBUG_MODE_VIRTUAL_SDF_OUTSIDE) {
        float t = clamp(float(vsoRayPrunedOutside) / 8.0, 0.0, 1.0);
        return vec4(0.04 + 0.06 * t, 0.08 + 0.82 * t, 0.10, 1.0);
    }
    if (mode == DEBUG_MODE_VIRTUAL_SDF_INSIDE) {
        float t = clamp(float(vsoRayPrunedInside) / 8.0, 0.0, 1.0);
        return vec4(0.08, 0.10 + 0.20 * t, 0.08 + 0.80 * t, 1.0);
    }
    if (mode == DEBUG_MODE_VIRTUAL_SDF_SUBDIVIDE) {
        float t = clamp(float(vsoRaySubdivisions) / 8.0, 0.0, 1.0);
        return vec4(0.10 + 0.85 * t, 0.08 + 0.50 * t, 0.06, 1.0);
    }
    if (mode == DEBUG_MODE_VIRTUAL_SDF_CACHE_HITS) {
        float t = clamp(float(vsoRayCacheHits) / 8.0, 0.0, 1.0);
        return vec4(0.06, 0.12 + 0.82 * t, 0.18 + 0.40 * t, 1.0);
    }
    if (mode == DEBUG_MODE_VIRTUAL_SDF_CACHE_MISSES) {
        float t = clamp(float(vsoRayCacheMisses) / 8.0, 0.0, 1.0);
        return vec4(0.12 + 0.80 * t, 0.10 + 0.20 * t, 0.10, 1.0);
    }
    if (mode == DEBUG_MODE_VIRTUAL_SDF_CACHE_COLLISIONS) {
        float t = clamp(float(vsoRayCacheCollisions) / 8.0, 0.0, 1.0);
        return vec4(0.12 + 0.75 * t, 0.06, 0.12 + 0.78 * t, 1.0);
    }
    if (mode == DEBUG_MODE_VIRTUAL_SDF_FALLBACK) {
        float t = clamp(float(vsoRayFallback) / 8.0, 0.0, 1.0);
        return vec4(0.12 + 0.82 * t, 0.10 + 0.25 * t, 0.08, 1.0);
    }
    if (mode == DEBUG_MODE_VIRTUAL_SDF_BOUNDS_UNAVAILABLE) {
        float t = clamp(float(vsoRayBoundsUnavailable) / 8.0, 0.0, 1.0);
        return vec4(0.30 + 0.55 * t, 0.08, 0.25 + 0.65 * t, 1.0);
    }
    return vec4(0.05, 0.05, 0.05, 1.0);
}

#endif // VIRTUAL_SDF_OCTREE_GLSL
