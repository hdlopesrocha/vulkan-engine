#ifndef SURFACE_MAPPING_GLSL
#define SURFACE_MAPPING_GLSL

// Per-material surface texture mapping interface.
//
// Per-vertex TextureType::Triplanar surfaces normally generate X/Y/Z world
// projections. Each material selects its own algorithm:
//   0 = Triplanar (reference / fallback, untouched code path)
//   1 = SDF Surface-Following (Implicit UVs: per-pixel log map, CPU seed graph)
//   2 = Smoothed Geodesic Splines (Madan & Levin: CPU radial charts, GPU inverse)
//   3 = inherit the global default from ubo.mappingFlags.x (Settings).
// This include produces ONE coherent world-metre surface coordinate and tangent
// frame per material contribution. Explicit per-vertex modes
// (ProjectionX/Y/Z, Angular, Custom) never take this branch.
//
// The mapping data buffers are compact std430 tables:
//   binding 42: vec4 words (seed records or chart headers + spline cells)
//   binding 43: uint spatial-grid linked-list heads
//   binding 44: optional atomic diagnostic counters
// Keep in sync with mapping/SurfaceMappingGpuLayout.hpp.

const uint SM_DATA_BINDING = 42u;
const uint SM_GRID_BINDING = 43u;
const uint SM_STATS_BINDING = 44u;

const uint SM_MAX_SEEDS = 1024u;
const uint SM_MAX_CHARTS = 1024u;
const uint SM_SEED_WORDS = 11u;
const uint SM_MAX_CONNECTIONS = 8u;
const uint SM_CHART_HEADER_WORDS = 5u;
const uint SM_CHART_CELL_WORDS = 16u;
const uint SM_MAX_RADIAL_CURVES = 32u;
const uint SM_MAX_RADIAL_STEPS = 16u;
const uint SM_EMPTY_GRID = 0xFFFFFFFFu;
const uint SM_MAX_ROOTS = 32u;
const int SM_MAX_STACK = 24;

const float SM_PI = 3.14159265358979323846;
const float SM_TWO_PI = 6.28318530717958647692;
const float SM_SHARP_TOL = 0.35;
const float SM_MIN_WALK = 0.05;

const uint SM_STAT_SDF_EVALS = 0u;
const uint SM_STAT_WALK_STEPS = 1u;
const uint SM_STAT_SEED_CANDIDATES = 2u;
const uint SM_STAT_WALK_FAILURES = 3u;
const uint SM_STAT_CHART_EVALS = 4u;
const uint SM_STAT_INVERSE_ITERS = 5u;
const uint SM_STAT_INVERSE_VALID = 6u;
const uint SM_STAT_VALID_HITS = 7u;
const uint SM_STAT_INVALID_HITS = 8u;
const uint SM_STAT_FALLBACK_HITS = 9u;
const uint SM_STAT_OVERLAP_CANDIDATES = 10u;
const uint SM_STAT_CHART_REJECTS = 11u;
const uint SM_STAT_TEXTURE_FETCHES = 12u;
const uint SM_STAT_WALK_INIT_FAILS = 13u;
const uint SM_STAT_WALK_STEP_SDF_FAILS = 14u;
const uint SM_STAT_WALK_NONFINITE_FAILS = 15u;
const uint SM_STAT_WALK_SHARP_FAILS = 16u;
const uint SM_STAT_WALK_MAXWALK_FAILS = 17u;
const uint SM_STAT_WALK_CONVERGE_FAILS = 18u;
const uint SM_STAT_WALK_STARTED = 19u;

layout(std430, set = 0, binding = 42) readonly buffer SurfaceMappingDataBuffer {
    vec4 mappingWords[];
};
layout(std430, set = 0, binding = 43) readonly buffer SurfaceMappingGridBuffer {
    uint mappingGrid[];
};
layout(std430, set = 0, binding = 44) buffer SurfaceMappingStatsBuffer {
    uint mappingStats[];
};

struct SurfaceMappingResult {
    vec2 uv;             // surface-following coordinate in world metres
    vec3 tangent;        // world-space dS/du (orthogonal to normal)
    vec3 bitangent;      // world-space dS/dv (right-handed with normal)
    vec3 normal;         // geometric normal used by the frame
    vec3 seedPos;        // nearest seed position (debug)
    vec3 chartOrigin;    // winning chart origin (debug)
    float valid;         // 1 = parameterization succeeded
    float fallback;      // 1 = triplanar fallback active
    float invalid;       // 1 = selected mode had no valid patch (why fallback)
    float mode;          // 0/1/2
    float seedId;        // nearest seed index (-1 = none)
    float chartId;       // winning chart index (-1 = none)
    float steps;         // geodesic walk steps or inverse iterations
    float curvature;     // max absolute directional curvature encountered
    float chartBoundary; // r / validityRadius of winning chart
    float overlapWeight; // number of valid overlapping charts
    float distortion;    // spare diagnostic slot (Jacobian anisotropy)
};

struct SmLogMap {
    bool ok;
    vec2 uv;
    float dist;
    float remaining;
    float steps;
    float curvature;
    mat3 transport;
};

SurfaceMappingResult smEmptyResult(uint mode) {
    SurfaceMappingResult r;
    r.uv = vec2(0.0);
    r.tangent = vec3(1.0, 0.0, 0.0);
    r.bitangent = vec3(0.0, 0.0, 1.0);
    r.normal = vec3(0.0, 1.0, 0.0);
    r.seedPos = vec3(0.0);
    r.chartOrigin = vec3(0.0);
    r.valid = 0.0;
    r.fallback = 1.0;
    r.invalid = 1.0;
    r.mode = float(mode);
    r.seedId = -1.0;
    r.chartId = -1.0;
    r.steps = 0.0;
    r.curvature = 0.0;
    r.chartBoundary = 0.0;
    r.overlapWeight = 0.0;
    r.distortion = 0.0;
    return r;
}

SurfaceMappingResult smTriplanarResult() {
    SurfaceMappingResult r = smEmptyResult(0u);
    r.valid = 1.0;
    r.invalid = 0.0;
    r.fallback = 0.0;
    return r;
}

bool surfaceMappingModeSelected(uint mode) {
    return mode == 1u || mode == 2u;
}

// Resolve one material's effective algorithm:
//   0 = Triplanar, 1 = SDF Surface-Following, 2 = Smoothed Geodesic Splines.
// Material::normalParams.w stores 0..2 explicitly or 3 for "inherit global"
// (ubo.mappingFlags.x), matching MaterialManager::toGPU.
uint surfaceMappingModeForMaterial(int brush) {
    if (!brushIsValid(brush)) return 0u;
    // Only normalParams.w is needed; read it directly to avoid inlining the
    // full MaterialNamed decode at every mapping call site.
    const int selector =
        int(materials[brushBaseIndex(brush)].normalParams.w + 0.5);
    if (selector == 3) return min(ubo.mappingFlags.x, 2u);
    return uint(clamp(selector, 0, 2));
}

bool smStatsOn() {
    return ubo.mappingFlags.y != 0u;
}

void smStatAdd(uint index, uint count) {
    if (smStatsOn() && index < mappingStats.length()) {
        atomicAdd(mappingStats[index], count);
    }
}

#ifndef SURFACE_MAPPING_DISABLED
vec3 smNormalizeOr(vec3 v, vec3 fallback) {
    float len = length(v);
    if (!(len > 1.0e-9) || isnan(len) || isinf(len)) return fallback;
    return v / len;
}

float smWrapPi(float a) {
    return mod(a + SM_PI, SM_TWO_PI) - SM_PI;
}

vec3 smProjectTangent(vec3 v, vec3 n) {
    return v - n * dot(v, n);
}

// Minimal rotation taking n1 onto n2 (Rodrigues; antipodal guard).
mat3 smMinimalRotation(vec3 n1, vec3 n2) {
    vec3 a = smNormalizeOr(n1, vec3(0.0, 1.0, 0.0));
    vec3 b = smNormalizeOr(n2, vec3(0.0, 1.0, 0.0));
    vec3 axis = cross(a, b);
    float c = clamp(dot(a, b), -1.0, 1.0);
    if (c < -0.9999) {
        vec3 perp = abs(a.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0);
        vec3 ax = smNormalizeOr(cross(a, perp), vec3(1.0, 0.0, 0.0));
        return 2.0 * outerProduct(ax, ax) - mat3(1.0);
    }
    float s = sqrt(max(1.0 - c * c, 0.0));
    if (s < 1.0e-8) return mat3(1.0);
    // Rodrigues: R = I + sin(theta) K + (1-cos)(K^2), with K built from unit
    // axis. Here sin(theta)=|axis|, so (sin(theta)/sin(theta)) cancels:
    mat3 K = mat3(0.0);
    vec3 u = axis / s;
    K[1][0] = -u.z; K[2][0] = u.y;
    K[0][1] = u.z;  K[2][1] = -u.x;
    K[0][2] = -u.y; K[1][2] = u.x;
    return mat3(1.0) + s * K + (1.0 - c) * (K * K);
}

// ── SDF differential geometry (octree raymarch tables) ─────────────────
// Returns the union solid distance and its UNNORMALIZED trilinear gradient at
// world point p. A value > 1e29 means no containing solid root/node was found.
#ifdef OCTREE_RAYMARCH_PRELUDE_GLSL
float smNodeGradient(float sdf[8], vec3 mn, float sz, vec3 p, out vec3 grad) {
    vec3 local = clamp((p - mn) / max(sz, 1.0e-8), 0.0, 1.0);
    float x = local.x, y = local.y, z = local.z;
    bool finite = true;
    for (int i = 0; i < 8; ++i) {
        if (!rmIsFinite(sdf[i])) finite = false;
    }
    if (finite) {
        float dx = (1.0 - y) * (1.0 - z) * (sdf[4] - sdf[0]) +
                   (1.0 - y) * z * (sdf[5] - sdf[1]) +
                   y * (1.0 - z) * (sdf[6] - sdf[2]) +
                   y * z * (sdf[7] - sdf[3]);
        float dy = (1.0 - x) * (1.0 - z) * (sdf[2] - sdf[0]) +
                   (1.0 - x) * z * (sdf[3] - sdf[1]) +
                   x * (1.0 - z) * (sdf[6] - sdf[4]) +
                   x * z * (sdf[7] - sdf[5]);
        float dz = (1.0 - x) * (1.0 - y) * (sdf[1] - sdf[0]) +
                   (1.0 - x) * y * (sdf[3] - sdf[2]) +
                   x * (1.0 - y) * (sdf[5] - sdf[4]) +
                   x * y * (sdf[7] - sdf[6]);
        grad = vec3(dx, dy, dz) / max(sz, 1.0e-8);
        return rmTrilinearSdf(sdf, mn, sz, p);
    }
    // Unknown (INF) corners: tetrahedral finite difference of the same node's
    // finite-corner trilinear reconstruction.
    float h = max(sz * 0.005, 1.0e-4);
    const vec3 kTetra[4] = vec3[4](
        vec3( 0.57735027,  0.57735027,  0.57735027),
        vec3( 0.57735027, -0.57735027, -0.57735027),
        vec3(-0.57735027,  0.57735027, -0.57735027),
        vec3(-0.57735027, -0.57735027,  0.57735027));
    float f0 = rmTrilinearSdf(sdf, mn, sz, p);
    grad = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
        float fi = rmTrilinearSdf(sdf, mn, sz, p + kTetra[i] * h);
        if (rmIsFinite(fi) && rmIsFinite(f0))
            grad += (fi - f0) * kTetra[i];
    }
    grad *= 3.0 / (4.0 * h);
    return f0;
}

// SDF evaluation count instrumented only when the optional stats SSBO is on.
float smSdfValueGradient(vec3 p, out vec3 grad) {
    smStatAdd(SM_STAT_SDF_EVALS, 1u);
    float best = 1.0e30;
    vec3 bestGrad = vec3(0.0);
    bool found = false;
    uint roots = min(rmRoots.length(), SM_MAX_ROOTS);
    if (pc.rootCount > 0u) roots = min(roots, pc.rootCount);
    int maxDepth = clamp(int(ubo.mappingSeedMeta.z) + 8, 8, SM_MAX_STACK);
    for (uint r = 0u; r < roots; ++r) {
        if (rmRoots[r].kind != 0u) continue;
        if ((pc.hiddenRootMask & (1u << r)) != 0u) continue;
        uint id = rmRoots[r].node;
        vec3 mn = rmNodeMin(id);
        float size = rmNodeSize(id);
        if (any(lessThan(p, mn)) || any(greaterThan(p, mn + vec3(size))))
            continue;
        // The raymarch table stores only Surface cells. A point just across a
        // cell boundary can land in an omitted Empty/Solid sibling; evaluating
        // the coarse parent trilinear field there gives a wrong gradient near
        // the surface. Snap to the nearest stored Surface sibling, evaluate
        // its local field at the snapped boundary point and extrapolate the
        // signed value back to the original point with that gradient.
        vec3 sp = p;
        bool snapped = false;
        for (int d = 0; d < maxDepth; ++d) {
            if (rmNodeIsLeaf(id)) break;
            vec3 nmn = rmNodeMin(id);
            float hs = rmNodeSize(id) * 0.5;
            int slot = (sp.x >= nmn.x + hs ? 4 : 0) +
                       (sp.y >= nmn.y + hs ? 2 : 0) +
                       (sp.z >= nmn.z + hs ? 1 : 0);
            int child = rmNodeChild(id, slot);
            if (child < 0) {
                if (rmNodeChildPruned(id, slot)) break;
                int bestChild = -1;
                float bestDist = 1.0e30;
                vec3 bestQ = sp;
                for (int s = 0; s < 8; ++s) {
                    if (s == slot) continue;
                    int c = rmNodeChild(id, s);
                    if (c < 0) continue;
                    vec3 cmn = rmNodeMin(c);
                    float csz = rmNodeSize(c);
                    vec3 cq = clamp(sp, cmn, cmn + vec3(csz));
                    float dd = distance(sp, cq);
                    if (dd < bestDist) {
                        bestDist = dd;
                        bestChild = c;
                        bestQ = cq;
                    }
                }
                if (bestChild < 0 || bestDist > rmNodeSize(id)) break;
                id = uint(bestChild);
                sp = bestQ;
                snapped = true;
                continue;
            }
            id = uint(child);
        }
        float sdf[8];
        for (int i = 0; i < 8; ++i) sdf[i] = rmNodeSdf(id, i);
        vec3 nmn = rmNodeMin(id);
        float nsz = rmNodeSize(id);
        vec3 g;
        float v = smNodeGradient(sdf, nmn, nsz, sp, g);
        if (snapped) v = dot(g, p - sp);
        if (!rmIsFinite(v) || any(isnan(g)) || any(isinf(g))) continue;
        float gl = length(g);
        if (!(gl > 1.0e-8) || isnan(gl) || isinf(gl)) continue;
        if (v < best) {
            best = v;
            bestGrad = g;
            found = true;
        }
    }
    if (!found) {
        grad = vec3(0.0);
        return 1.0e30;
    }
    grad = bestGrad;
    return best;
}
#else
float smSdfValueGradient(vec3 p, out vec3 grad) {
    grad = vec3(0.0);
    return 1.0e30;
}
#endif

// Generic Newton projection onto the SDF zero level set.
bool smProjectOntoSurface(vec3 start, out vec3 outP, out vec3 outN) {
    vec3 p = start;
    float tol = 2.0e-3;
    for (int i = 0; i < 8; ++i) {
        vec3 g;
        float f = smSdfValueGradient(p, g);
        float g2 = dot(g, g);
        if (f > 1.0e29 || g2 < 1.0e-12 || isnan(g2) || isinf(g2))
            return false;
        if (abs(f) <= tol) {
            outN = smNormalizeOr(g, vec3(0.0, 1.0, 0.0));
            outP = p;
            return length(outN) > 0.5;
        }
        vec3 step = g * (f / g2);
        if (isnan(step.x) || isinf(step.x) || length(step) > 64.0)
            return false;
        p -= step;
    }
    vec3 g;
    float f = smSdfValueGradient(p, g);
    float gl = length(g);
    if (f > 1.0e29 || gl < 1.0e-6 || abs(f) > tol * 4.0) return false;
    outN = g / gl;
    outP = p;
    return true;
}

// ── Algorithm B: Implicit UVs logarithmic map walk ──────────────────────
SmLogMap smComputeLogMap(vec3 query, vec3 seedPos, vec3 seedE1,
                         float maxWalk, int maxSteps, bool secondOrder) {
    SmLogMap outLM;
    outLM.ok = false;
    outLM.uv = vec2(0.0);
    outLM.dist = 1.0e30;
    outLM.remaining = distance(query, seedPos);
    outLM.steps = 0.0;
    outLM.curvature = 0.0;
    outLM.transport = mat3(1.0);
    if (outLM.remaining > maxWalk) return outLM;
    smStatAdd(SM_STAT_WALK_STARTED, 1u);

    vec3 cur = query;
    vec3 prev = query;
    float accum = 0.0;
    vec3 grad;
    float v0 = smSdfValueGradient(cur, grad);
    float gradLen = length(grad);
    if (v0 > 1.0e29 || gradLen < 1.0e-6 || isnan(gradLen) || isinf(gradLen)) {
        smStatAdd(SM_STAT_WALK_INIT_FAILS, 1u);
        return outLM;
    }
    vec3 n = grad / gradLen;
    mat3 transport = mat3(1.0);
    vec3 gradPos = cur;
    vec3 prevGrad = grad;
    vec3 prevGradPos = cur;
    bool haveSecant = false;
    float maxCurvature = 0.0;
    int executed = 0;

    int steps = clamp(maxSteps, 1, 64);
    for (int i = 0; i < steps; ++i) {
        vec3 dir = seedPos - cur;
        vec3 v = smProjectTangent(dir, n);
        float lenV = length(v);
        if (lenV < 1.0e-3) break;
        v /= lenV;

        float tau;
        float tau2 = 0.0;
        float alpha = 0.0;
        float alpha2 = 0.0;
        if (secondOrder) {
            float curvature = 0.0;
            if (haveSecant) {
                float ds = distance(gradPos, prevGradPos);
                if (ds > 1.0e-8) curvature = dot(grad - prevGrad, v) / ds;
            }
            maxCurvature = max(maxCurvature, abs(curvature));
            alpha = -curvature / gradLen;
            alpha2 = alpha * alpha;
            float s = length(dir) / float(steps - i);
            tau = s * sqrt(2.0 / (sqrt(1.0 + s * s * alpha2) + 1.0));
            tau2 = tau * tau;
        } else {
            tau = length(dir) / float(steps - i);
        }

        vec3 stepPos = cur + tau * v + (0.5 * tau2) * alpha * n;
        vec3 gradNext;
        float fNext = smSdfValueGradient(stepPos, gradNext);
        float gradNextLen = length(gradNext);
        if (fNext > 1.0e29 || gradNextLen < 1.0e-6 || isnan(gradNextLen) ||
            isinf(gradNextLen)) {
            smStatAdd(SM_STAT_WALK_FAILURES, 1u);
            smStatAdd(SM_STAT_WALK_STEP_SDF_FAILS, 1u);
            outLM.remaining = distance(stepPos, seedPos);
            return outLM;
        }
        vec3 nNext = gradNext / gradNextLen;
        vec3 next = stepPos - gradNext * (fNext / (gradNextLen * gradNextLen));
        if (isnan(next.x) || isinf(next.x)) {
            smStatAdd(SM_STAT_WALK_FAILURES, 1u);
            smStatAdd(SM_STAT_WALK_NONFINITE_FAILS, 1u);
            return outLM;
        }
        if (dot(nNext, n) < 1.0 - SM_SHARP_TOL) {
            smStatAdd(SM_STAT_WALK_FAILURES, 1u);
            smStatAdd(SM_STAT_WALK_SHARP_FAILS, 1u);
            outLM.remaining = distance(next, seedPos);
            return outLM;
        }

        transport = transport * smMinimalRotation(nNext, n);
        if (secondOrder) {
            float tau2a2 = tau2 * alpha2;
            float speedMid = sqrt(1.0 + 0.25 * tau2a2);
            float speedEnd = sqrt(1.0 + tau2a2);
            accum += (tau / 6.0) * (1.0 + 4.0 * speedMid + speedEnd);
        } else {
            accum += distance(next, cur);
        }
        if (accum + distance(next, seedPos) > maxWalk) {
            smStatAdd(SM_STAT_WALK_FAILURES, 1u);
            smStatAdd(SM_STAT_WALK_MAXWALK_FAILS, 1u);
            outLM.remaining = distance(next, seedPos);
            return outLM;
        }
        prev = cur;
        cur = next;
        n = nNext;
        gradLen = gradNextLen;
        prevGrad = grad;
        prevGradPos = gradPos;
        grad = gradNext;
        gradPos = stepPos;
        haveSecant = true;
        executed = i + 1;
        smStatAdd(SM_STAT_WALK_STEPS, 1u);
    }

    float finalDist = distance(cur, seedPos);
    outLM.remaining = finalDist;
    if (finalDist >= SM_MIN_WALK) {
        smStatAdd(SM_STAT_WALK_FAILURES, 1u);
        smStatAdd(SM_STAT_WALK_CONVERGE_FAILS, 1u);
        return outLM;
    }
    accum += finalDist;
    vec3 seedN = n;
    vec3 seedT = smProjectTangent(prev - seedPos, seedN);
    float seedTLen = length(seedT);
    if (seedTLen > 1.0e-3) {
        vec3 tt = seedT / seedTLen;
        outLM.uv = accum * vec2(dot(tt, seedE1),
                                dot(tt, cross(seedN, seedE1)));
    } else {
        outLM.uv = vec2(accum, 0.0);
    }
    outLM.ok = true;
    outLM.dist = accum;
    outLM.steps = float(executed);
    outLM.curvature = maxCurvature;
    outLM.transport = transport * smMinimalRotation(seedN, n);
    return outLM;
}

// Seed word accessors.
vec4 smSeedWord(int seed, int word) {
    return mappingWords[ubo.mappingSeedMeta.x + uint(seed) * SM_SEED_WORDS +
                        uint(word)];
}
vec3 smSeedPos(int seed) { return smSeedWord(seed, 0).xyz; }
float smSeedMaxWalk(int seed) { return smSeedWord(seed, 0).w; }
vec3 smSeedE1(int seed) { return smSeedWord(seed, 1).xyz; }
vec2 smSeedOffset(int seed) { return smSeedWord(seed, 2).xy; }

float smAdjDistance(int a, int b) {
    int maxConn = clamp(int(ubo.mappingSeedMeta.y), 1, int(SM_MAX_CONNECTIONS));
    for (int i = 0; i < SM_MAX_CONNECTIONS; ++i) {
        if (i >= maxConn) break;
        vec4 adj = smSeedWord(a, 3 + i);
        if (adj.x < -0.5) continue;
        if (int(adj.x + 0.5) == b) return adj.y;
    }
    return 0.0;
}

int smSeedGridIndex(ivec3 cell) {
    uvec3 dim = ubo.mappingSeedGridDim.yzw;
    if (dim.x == 0u || dim.y == 0u || dim.z == 0u) return -1;
    if (cell.x < 0 || cell.y < 0 || cell.z < 0 ||
        uint(cell.x) >= dim.x || uint(cell.y) >= dim.y || uint(cell.z) >= dim.z)
        return -1;
    uint idx = ubo.mappingSeedGridDim.x + uint(cell.x) +
               dim.x * (uint(cell.y) + dim.y * uint(cell.z));
    if (idx >= mappingGrid.length()) return -1;
    return int(idx);
}

float smWeightingFunction(float t) {
    t = clamp(t, 0.0, 1.0);
    return 3.0 * t * t - 2.0 * t * t * t;
}

float smGetWeight(float dXpi, float dXpj, float dPiPj, float sigma) {
    if (dPiPj <= 0.0) return 1.0;
    float dVij = (dXpi * dXpi - dXpj * dXpj) / (2.0 * dPiPj);
    if (dVij < -sigma) return 1.0;
    if (sigma < dVij) return 0.0;
    return smWeightingFunction(0.5 - dVij / (2.0 * sigma));
}

SurfaceMappingResult surfaceMappingSeed(vec3 pos, vec3 geomN) {
    SurfaceMappingResult res = smEmptyResult(1u);
    uint seedCount = min(ubo.mappingFlags.z, SM_MAX_SEEDS);
    if (seedCount == 0u) {
        smStatAdd(SM_STAT_INVALID_HITS, 1u);
        smStatAdd(SM_STAT_FALLBACK_HITS, 1u);
        return res;
    }
    float cellSize = max(ubo.mappingSeedGridMin.w, 1.0e-3);
    ivec3 baseCell = ivec3(floor((pos - ubo.mappingSeedGridMin.xyz) / cellSize));
    int maxSteps = int(round(ubo.mappingSeedMeta.z));
    bool secondOrder = ubo.mappingSeedMeta.w != 0u;
    float sigma = max(ubo.mappingParams.x, 0.0001);
    int gridRange = (ubo.mappingParams.x < -1.0) ? 0 : 1;
    int cellGuard = clamp(int(ubo.mappingSeedMeta.z), 4, 64);

    // Two-pass working-set query. Pass 0 first finds the nearest Euclidean
    // seed (cheap grid walk) and evaluates logarithmic maps only for seeds
    // within that distance + the 2*sigma blend frontier; if none converges,
    // pass 1 evaluates the remaining seeds in range. This preserves the
    // geodesic Voronoi result while avoiding a full walk for every distant
    // candidate in the 3x3x3 grid neighborhood.
    float minEuc = 1.0e30;
    for (int dz = -gridRange; dz <= gridRange; ++dz)
        for (int dy = -gridRange; dy <= gridRange; ++dy)
            for (int dx = -gridRange; dx <= gridRange; ++dx) {
                int gi = smSeedGridIndex(baseCell + ivec3(dx, dy, dz));
                if (gi < 0) continue;
                uint slot = mappingGrid[gi];
                for (int guard = 0; guard < cellGuard && slot != SM_EMPTY_GRID; ++guard) {
                    if (slot >= seedCount) break;
                    int seed = int(slot);
                    vec3 sp = smSeedPos(seed);
                    float euc = distance(pos, sp);
                    smStatAdd(SM_STAT_SEED_CANDIDATES, 1u);
                    if (euc <= smSeedMaxWalk(seed) && euc < minEuc)
                        minEuc = euc;
                    float nextF = smSeedWord(seed, 2).z;
                    if (nextF < 0.0) break;
                    slot = uint(nextF + 0.5);
                }
            }
    if (minEuc > 1.0e29) {
        smStatAdd(SM_STAT_INVALID_HITS, 1u);
        smStatAdd(SM_STAT_FALLBACK_HITS, 1u);
        return res;
    }

    int best = -1;
    SmLogMap bestLM;
    bestLM.ok = false;
    bestLM.uv = vec2(0.0);
    bestLM.dist = 1.0e30;
    bestLM.remaining = 0.0;
    bestLM.steps = 0.0;
    bestLM.curvature = 0.0;
    bestLM.transport = mat3(1.0);
    float bestGeo = 1.0e30;
    const float nearThreshold = minEuc + 2.0 * sigma;
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1 && best >= 0) break;
        for (int dz = -gridRange; dz <= gridRange; ++dz)
            for (int dy = -gridRange; dy <= gridRange; ++dy)
                for (int dx = -gridRange; dx <= gridRange; ++dx) {
                    int gi = smSeedGridIndex(baseCell + ivec3(dx, dy, dz));
                    if (gi < 0) continue;
                    uint slot = mappingGrid[gi];
                    for (int guard = 0; guard < cellGuard && slot != SM_EMPTY_GRID; ++guard) {
                        if (slot >= seedCount) break;
                        int seed = int(slot);
                        vec3 sp = smSeedPos(seed);
                        float maxWalk = smSeedMaxWalk(seed);
                        float euc = distance(pos, sp);
                        bool inPass = (pass == 0) ? (euc <= nearThreshold)
                                                  : (euc > nearThreshold);
                        if (inPass && euc <= maxWalk &&
                            euc <= bestGeo + 2.0 * sigma) {
                            SmLogMap lm = smComputeLogMap(
                                pos, sp, smSeedE1(seed),
                                min(maxWalk, max(bestGeo, euc) + 2.0 * sigma),
                                maxSteps, secondOrder);
                            if (lm.ok && lm.dist < bestGeo) {
                                best = seed;
                                bestLM = lm;
                                bestGeo = lm.dist;
                            }
                        }
                        float nextF = smSeedWord(seed, 2).z;
                        if (nextF < 0.0) break;
                        slot = uint(nextF + 0.5);
                    }
                }
    }
    if (best < 0 || !bestLM.ok) {
        smStatAdd(SM_STAT_INVALID_HITS, 1u);
        smStatAdd(SM_STAT_FALLBACK_HITS, 1u);
        return res;
    }

    // Collect up to two closest graph neighbours in blending range.
    int jA = -1, jB = -1;
    float dA = 0.0, dB = 0.0;
    vec2 uA = vec2(0.0), uB = vec2(0.0);
    vec3 tA = vec3(0.0), tB = vec3(0.0);
    int maxConn = clamp(int(ubo.mappingSeedMeta.y), 1, int(SM_MAX_CONNECTIONS));
    for (int j = 0; j < SM_MAX_CONNECTIONS; ++j) {
        if (j >= maxConn) break;
        vec4 adj = smSeedWord(best, 3 + j);
        if (adj.x < -0.5) continue;
        int nb = int(adj.x + 0.5);
        if (nb < 0 || uint(nb) >= seedCount || nb == best) continue;
        float d_ji = adj.y;
        if (d_ji < 0.0) continue;
        float euc = distance(pos, smSeedPos(nb));
        if (bestGeo * bestGeo + 2.0 * sigma * d_ji < euc * euc) continue;
        SmLogMap lm = smComputeLogMap(
            pos, smSeedPos(nb), smSeedE1(nb),
            min(bestGeo + 2.0 * sigma, smSeedMaxWalk(nb)), maxSteps,
            secondOrder);
        if (!lm.ok) continue;
        float dj = lm.dist;
        vec2 uj = lm.uv + smSeedOffset(nb);
        vec3 tj = lm.transport * smSeedE1(nb);
        if (jA < 0) {
            jA = nb; dA = dj; uA = uj; tA = tj;
        } else if (jB < 0) {
            jB = nb; dB = dj; uB = uj; tB = tj;
        } else if (dj < max(dA, dB)) {
            if (dA > dB) { jA = nb; dA = dj; uA = uj; tA = tj; }
            else { jB = nb; dB = dj; uB = uj; tB = tj; }
        }
    }
    vec2 uI = bestLM.uv + smSeedOffset(best);
    vec3 tI = bestLM.transport * smSeedE1(best);
    vec2 uv = uI;
    vec3 tBlend = tI;
    float overlap = 1.0;
    if (jA >= 0) {
        float w_IA = smGetWeight(bestGeo, dA, max(smAdjDistance(best, jA), 0.0), sigma);
        float wI = w_IA;
        float wA = 1.0 - w_IA;
        float wB = 0.0;
        if (jB >= 0) {
            float w_IB = smGetWeight(bestGeo, dB, max(smAdjDistance(best, jB), 0.0), sigma);
            wI = min(wI, w_IB);
            wB = 1.0 - w_IB;
            // adjDistance is only needed for the jA-jB pair; if not stored in
            // the two slots, 0 skips the pair correction safely.
            float dAB = smAdjDistance(jA, jB);
            if (dAB > 0.0) {
                float w_AB = smGetWeight(dA, dB, dAB, sigma);
                wA = min(wA, w_AB);
                wB = min(wB, 1.0 - w_AB);
            }
        }
        float sum = wI + wA + wB;
        if (sum > 1.0e-5) {
            uv = (wI * uI + wA * uA + wB * uB) / sum;
            tBlend = (wI * tI + wA * tA + wB * tB) / sum;
            overlap = (wI > 0.5 ? 1.0 : 0.0) + (wA > 0.1 ? 1.0 : 0.0) +
                      (wB > 0.1 ? 1.0 : 0.0);
        }
    }
    vec3 n = smNormalizeOr(geomN, vec3(0.0, 1.0, 0.0));
    vec3 T = smProjectTangent(tBlend, n);
    vec3 B = cross(n, T);
    float tl = length(T);
    if (tl < 1.0e-5) {
        vec3 e1 = smSeedE1(best);
        T = smNormalizeOr(smProjectTangent(e1, n), vec3(1.0, 0.0, 0.0));
        B = cross(n, T);
    } else {
        T /= tl;
        B = smNormalizeOr(B, cross(n, T));
    }
    res.uv = uv;
    res.tangent = T;
    res.bitangent = B;
    res.normal = n;
    res.seedPos = smSeedPos(best);
    res.valid = 1.0;
    res.fallback = 0.0;
    res.invalid = 0.0;
    res.seedId = float(best);
    res.steps = bestLM.steps;
    res.curvature = bestLM.curvature;
    res.overlapWeight = overlap;
    smStatAdd(SM_STAT_VALID_HITS, 1u);
    return res;
}

// ── Algorithm C: Smoothed Geodesic Splines chart evaluation ─────────────
vec4 smChartHeader(int chart, int word) {
    return mappingWords[ubo.mappingChartMeta.x +
                        uint(chart) * SM_CHART_HEADER_WORDS + uint(word)];
}

bool smEvalChartSpline(int chart, float r, float theta, out vec3 pos,
                       out vec3 dDr, out vec3 dDt) {
    pos = vec3(0.0);
    dDr = vec3(0.0);
    dDt = vec3(0.0);
    vec4 h0 = smChartHeader(chart, 0);
    vec4 h1 = smChartHeader(chart, 1);
    vec4 h2 = smChartHeader(chart, 2);
    vec4 h4 = smChartHeader(chart, 4);
    int K = int(round(h4.x));
    int segments = int(round(h4.y));
    float dr = h1.w;
    uint dataOffset = uint(h2.w + 0.5);
    if (K < 3 || K > int(SM_MAX_RADIAL_CURVES) || segments <= 0 ||
        segments > int(SM_MAX_RADIAL_STEPS) || dr <= 0.0 || isnan(r) ||
        isnan(theta))
        return false;
    if (r < -1.0e-4 || r > float(segments) * dr + 1.0e-3) return false;
    r = clamp(r, 0.0, float(segments) * dr);
    int q = int(floor(r / dr));
    q = clamp(q, 0, segments - 1);
    float localR = r - float(q) * dr;
    float dtheta = SM_TWO_PI / float(K);
    float wrapped = mod(theta, SM_TWO_PI);
    if (wrapped < 0.0) wrapped += SM_TWO_PI;
    int sector = int(floor(wrapped / dtheta));
    sector = ((sector % K) + K) % K;
    float t = wrapped - float(sector) * dtheta;
    uint cellBase = dataOffset +
                    (uint(q) * uint(K) + uint(sector)) * SM_CHART_CELL_WORDS;
    if (cellBase + SM_CHART_CELL_WORDS > mappingWords.length()) return false;
    vec3 val[4];
    vec3 der[4];
    for (int c = 0; c < 4; ++c) {
        uint b = cellBase + uint(c * 4);
        vec3 p0 = mappingWords[b + 0].xyz;
        vec3 p1 = mappingWords[b + 1].xyz;
        vec3 p2 = mappingWords[b + 2].xyz;
        vec3 p3 = mappingWords[b + 3].xyz;
        float t2 = t * t;
        float t3 = t2 * t;
        val[c] = p0 + p1 * t + p2 * t2 + p3 * t3;
        der[c] = p1 + 2.0 * p2 * t + 3.0 * p3 * t2;
    }
    float r2 = localR * localR;
    float r3 = r2 * localR;
    pos = val[0] + val[1] * localR + val[2] * r2 + val[3] * r3;
    dDr = val[1] + 2.0 * val[2] * localR + 3.0 * val[3] * r2;
    dDt = der[0] + der[1] * localR + der[2] * r2 + der[3] * r3;
    return !(isnan(pos.x) || isinf(pos.x) || isnan(pos.y) || isinf(pos.y) ||
             isnan(pos.z) || isinf(pos.z));
}

int smChartGridIndex(ivec3 cell) {
    uvec3 dim = ubo.mappingChartGridDim.yzw;
    if (dim.x == 0u || dim.y == 0u || dim.z == 0u) return -1;
    if (cell.x < 0 || cell.y < 0 || cell.z < 0 ||
        uint(cell.x) >= dim.x || uint(cell.y) >= dim.y || uint(cell.z) >= dim.z)
        return -1;
    uint idx = ubo.mappingChartGridDim.x + uint(cell.x) +
               dim.x * (uint(cell.y) + dim.y * uint(cell.z));
    if (idx >= mappingGrid.length()) return -1;
    return int(idx);
}

bool smInvertChart(int chart, vec3 pos, out float rOut, out float thetaOut,
                   out float residual, out float boundary, out float itersUsed) {
    rOut = 0.0;
    thetaOut = 0.0;
    residual = 1.0e30;
    boundary = 0.0;
    itersUsed = 0.0;
    vec4 h0 = smChartHeader(chart, 0);
    vec4 h1 = smChartHeader(chart, 1);
    vec4 h2 = smChartHeader(chart, 2);
    vec4 h4 = smChartHeader(chart, 4);
    vec3 origin = h0.xyz;
    float validity = h0.w;
    float dr = h1.w;
    int K = int(round(h4.x));
    int segments = int(round(h4.y));
    float maxRadius = h4.z;
    if (validity <= 0.0 || dr <= 0.0 || K < 3 || segments <= 0) return false;
    vec3 e1 = h2.xyz;
    vec3 n = smNormalizeOr(h1.xyz, vec3(0.0, 1.0, 0.0));
    vec3 e2 = cross(n, e1);
    vec3 rel = pos - origin;
    float u0 = dot(rel, e1);
    float v0 = dot(rel, e2);
    float r = clamp(sqrt(u0 * u0 + v0 * v0), 1.0e-4,
                    validity * 1.25 + 0.1);
    if (r > maxRadius * 1.5) return false;
    float theta = r > 1.0e-5 ? atan(v0, u0) : 0.0;
    int iters = clamp(int(round(ubo.mappingParams.z)), 1, 24);
    float tol = max(ubo.mappingParams.w, 1.0e-4);
    float maxR = float(segments) * dr;
    for (int it = 0; it < iters; ++it) {
        itersUsed = float(it + 1);
        vec3 s, dDr, dDt;
        if (!smEvalChartSpline(chart, clamp(r, 0.0, maxR), theta, s, dDr, dDt)) {
            smStatAdd(SM_STAT_CHART_REJECTS, 1u);
            return false;
        }
        smStatAdd(SM_STAT_CHART_EVALS, 1u);
        vec3 res = pos - s;
        float resLen = length(res);
        if (!(resLen < 1.0e29) || isnan(resLen)) return false;
        if (resLen <= tol) {
            if (r < -1.0e-3 || r > validity + tol * 2.0) {
                smStatAdd(SM_STAT_CHART_REJECTS, 1u);
                return false;
            }
            rOut = r;
            thetaOut = theta;
            residual = resLen;
            boundary = validity > 0.0 ? clamp(r / validity, 0.0, 2.0) : 0.0;
            smStatAdd(SM_STAT_INVERSE_ITERS, 1u);
            return true;
        }
        float a = dot(dDr, dDr);
        float b = dot(dDr, dDt);
        float c = dot(dDt, dDt);
        float det = a * c - b * b;
        if (!(det > 1.0e-10) || isnan(det) || isinf(det)) {
            smStatAdd(SM_STAT_CHART_REJECTS, 1u);
            return false;
        }
        float rhs1 = dot(dDr, res);
        float rhs2 = dot(dDt, res);
        float drStep = (rhs1 * c - rhs2 * b) / det;
        float dthStep = (a * rhs2 - b * rhs1) / det;
        if (isnan(drStep) || isinf(drStep) || isnan(dthStep) || isinf(dthStep))
            return false;
        drStep = clamp(drStep, -dr * 0.75, dr * 0.75);
        dthStep = clamp(dthStep, -1.0, 1.0);
        r = clamp(r + drStep, 0.0, maxR);
        theta = mod(theta + dthStep, SM_TWO_PI);
        if (theta < 0.0) theta += SM_TWO_PI;
    }
    vec3 s, dDr, dDt;
    if (!smEvalChartSpline(chart, clamp(r, 0.0, maxR), theta, s, dDr, dDt))
        return false;
    smStatAdd(SM_STAT_CHART_EVALS, 1u);
    float resLen = distance(pos, s);
    residual = resLen;
    if (!(resLen <= tol * 2.0) || r < -1.0e-3 ||
        r > validity + tol * 2.0) {
        smStatAdd(SM_STAT_CHART_REJECTS, 1u);
        return false;
    }
    rOut = r;
    thetaOut = theta;
    boundary = validity > 0.0 ? clamp(r / validity, 0.0, 2.0) : 0.0;
    return true;
}

SurfaceMappingResult surfaceMappingChart(vec3 pos, vec3 geomN) {
    SurfaceMappingResult res = smEmptyResult(2u);
    uint chartCount = min(ubo.mappingFlags.w, SM_MAX_CHARTS);
    if (chartCount == 0u) {
        smStatAdd(SM_STAT_INVALID_HITS, 1u);
        smStatAdd(SM_STAT_FALLBACK_HITS, 1u);
        return res;
    }
    float cellSize = max(ubo.mappingChartGridMin.w, 1.0e-3);
    ivec3 baseCell = ivec3(floor((pos - ubo.mappingChartGridMin.xyz) / cellSize));
    float blend = max(ubo.mappingParams.y, 1.0e-4);
    int chartGridRange = (ubo.mappingParams.y < -1.0) ? 0 : 1;
    int chartCellGuard = clamp(int(ubo.mappingParams.z * 4.0 + 0.5), 4, 64);
    vec3 n = smNormalizeOr(geomN, vec3(0.0, 1.0, 0.0));
    vec2 uvSum = vec2(0.0);
    vec3 tSum = vec3(0.0);
    vec3 bSum = vec3(0.0);
    float wSum = 0.0;
    float bestW = -1.0;
    int bestChart = -1;
    float bestBoundary = 0.0;
    vec3 bestOrigin = vec3(0.0);
    float totalSteps = 0.0;
    float overlapCount = 0.0;
    float totalCandidateCharts = 0.0;

    for (int dz = -chartGridRange; dz <= chartGridRange; ++dz)
        for (int dy = -chartGridRange; dy <= chartGridRange; ++dy)
            for (int dx = -chartGridRange; dx <= chartGridRange; ++dx) {
                int gi = smChartGridIndex(baseCell + ivec3(dx, dy, dz));
                if (gi < 0) continue;
                uint slot = mappingGrid[gi];
                for (int guard = 0; guard < chartCellGuard && slot != SM_EMPTY_GRID; ++guard) {
                    if (slot >= chartCount) break;
                    int chart = int(slot);
                    vec4 h0 = smChartHeader(chart, 0);
                    vec4 h1 = smChartHeader(chart, 1);
                    vec4 h2 = smChartHeader(chart, 2);
                    vec4 h3 = smChartHeader(chart, 3);
                    vec3 origin = h0.xyz;
                    float validity = h0.w;
                    float originDist = distance(pos, origin);
                    if (originDist <= validity + 0.1) {
                        ++totalCandidateCharts;
                        smStatAdd(SM_STAT_OVERLAP_CANDIDATES, 1u);
                        float r, theta, residual, boundary, itersUsed;
                        if (smInvertChart(chart, pos, r, theta, residual,
                                          boundary, itersUsed)) {
                            totalSteps += itersUsed;
                            smStatAdd(SM_STAT_INVERSE_VALID, 1u);
                            vec3 s, dDr, dDt;
                            if (smEvalChartSpline(chart, r, theta, s, dDr, dDt)) {
                                smStatAdd(SM_STAT_CHART_EVALS, 1u);
                                vec2 localUV = vec2(r * cos(theta), r * sin(theta));
                                float c = h3.x;
                                float sn = h3.y;
                                vec2 aligned = vec2(c * localUV.x - sn * localUV.y + h3.z,
                                                    sn * localUV.x + c * localUV.y + h3.w);
                                float w = 1.0;
                                if (blend > 0.0) {
                                    w = 1.0 - smoothstep(max(validity - blend, 0.0),
                                                         validity, r);
                                }
                                w = max(w, 1.0e-4);
                                vec3 dSdu = h2.xyz;
                                vec3 dSdv = h2.xyz;
                                float rSafe = max(r, 1.0e-4);
                                float ct = cos(theta);
                                float st = sin(theta);
                                dSdu = ct * dDr - (st / rSafe) * dDt;
                                dSdv = st * dDr + (ct / rSafe) * dDt;
                                if (r < 1.0e-3) {
                                    dSdu = h2.xyz;
                                    dSdv = cross(h1.xyz, h2.xyz);
                                }
                                vec3 T = c * dSdu - sn * dSdv;
                                vec3 B = sn * dSdu + c * dSdv;
                                uvSum += aligned * w;
                                tSum += T * w;
                                bSum += B * w;
                                wSum += w;
                                ++overlapCount;
                                if (w > bestW) {
                                    bestW = w;
                                    bestChart = chart;
                                    bestBoundary = boundary;
                                    bestOrigin = origin;
                                }
                            }
                        }
                    }
                    float nextF = smChartHeader(chart, 4).w;
                    if (nextF < 0.0) break;
                    slot = uint(nextF + 0.5);
                }
            }
    if (wSum <= 0.0 || bestChart < 0) {
        smStatAdd(SM_STAT_INVALID_HITS, 1u);
        smStatAdd(SM_STAT_FALLBACK_HITS, 1u);
        return res;
    }
    uvSum /= wSum;
    vec3 T = smProjectTangent(tSum / wSum, n);
    float tl = length(T);
    if (tl < 1.0e-5) {
        vec4 h2 = smChartHeader(bestChart, 2);
        T = smNormalizeOr(smProjectTangent(h2.xyz, n), vec3(1.0, 0.0, 0.0));
    } else {
        T /= tl;
    }
    // Individual chart frames are right-handed (T x B = n), so the
    // normalised weighted tangent defines the matching bitangent.
    vec3 B = smNormalizeOr(cross(n, T), vec3(0.0, 0.0, 1.0));
    res.uv = uvSum;
    res.tangent = T;
    res.bitangent = B;
    res.normal = n;
    res.chartOrigin = bestOrigin;
    res.valid = 1.0;
    res.fallback = 0.0;
    res.invalid = 0.0;
    res.chartId = float(bestChart);
    res.chartBoundary = bestBoundary;
    res.overlapWeight = overlapCount;
    res.steps = totalSteps;
    res.distortion = totalCandidateCharts;
    smStatAdd(SM_STAT_VALID_HITS, 1u);
    return res;
}

// ── Raw evaluator + per-hit cache ───────────────────────────────────────
// Mode is resolved per material contribution; both tables can be published at
// once (seed data at mappingSeedMeta.x, chart headers at mappingChartMeta.x).
SurfaceMappingResult surfaceMappingEvaluateRaw(vec3 pos, vec3 geomN, uint mode) {
    if (mode == 1u) return surfaceMappingSeed(pos, geomN);
    if (mode == 2u) return surfaceMappingChart(pos, geomN);
    return smTriplanarResult();
}

#ifndef SURFACE_MAPPING_RAW_ONLY
bool gSurfaceMapPrepared = false;
bool gSurfaceMapSeedReady = false;
bool gSurfaceMapChartReady = false;
vec3 gSurfaceMapPos = vec3(0.0);
vec3 gSurfaceMapNormal = vec3(0.0, 1.0, 0.0);
SurfaceMappingResult gSurfaceMapSeed;
SurfaceMappingResult gSurfaceMapChart;
uint gSurfaceMapTextureFetchCount = 0u;

// Start one fragment's mapping cache. `modeMask` is the union of mode bits
// (1u << mode) required by the hit's material contributions; only those
// non-triplanar algorithms are evaluated, each through the single raw
// evaluator call site below.
void surfaceMappingPrepare(vec3 pos, vec3 geomN, uint modeMask) {
    gSurfaceMapPrepared = true;
    gSurfaceMapSeedReady = false;
    gSurfaceMapChartReady = false;
    gSurfaceMapPos = pos;
    gSurfaceMapNormal = geomN;
    for (uint m = 1u; m <= 2u; ++m) {
        if ((modeMask & (1u << m)) == 0u) continue;
        SurfaceMappingResult r = surfaceMappingEvaluateRaw(pos, geomN, m);
        if (m == 1u) {
            gSurfaceMapSeed = r;
            gSurfaceMapSeedReady = true;
        } else {
            gSurfaceMapChart = r;
            gSurfaceMapChartReady = true;
        }
    }
}

SurfaceMappingResult surfaceMappingGetForMode(uint mode) {
    if (!gSurfaceMapPrepared) return smEmptyResult(mode);
    if (mode == 1u) {
        return gSurfaceMapSeedReady ? gSurfaceMapSeed : smEmptyResult(1u);
    }
    if (mode == 2u) {
        return gSurfaceMapChartReady ? gSurfaceMapChart : smEmptyResult(2u);
    }
    return smTriplanarResult();
}

SurfaceMappingResult surfaceMappingGetForMaterial(int brush) {
    return surfaceMappingGetForMode(surfaceMappingModeForMaterial(brush));
}

bool surfaceMappingSelectedForMode(uint mode) {
    return surfaceMappingModeSelected(mode);
}
bool surfaceMappingSelectedForMaterial(int brush) {
    return surfaceMappingSelectedForMode(
        surfaceMappingModeForMaterial(brush));
}
bool surfaceMappingActiveForMode(uint mode) {
    if (!gSurfaceMapPrepared || !surfaceMappingModeSelected(mode))
        return false;
    return surfaceMappingGetForMode(mode).valid > 0.5;
}
bool surfaceMappingActiveForMaterial(int brush) {
    return surfaceMappingActiveForMode(surfaceMappingModeForMaterial(brush));
}

// Legacy global-mode accessors kept for callers that explicitly query the
// global default rather than a material contribution.
bool surfaceMappingSelected() {
    return gSurfaceMapPrepared &&
           surfaceMappingSelectedForMode(min(ubo.mappingFlags.x, 2u));
}
bool surfaceMappingActive() {
    return gSurfaceMapPrepared &&
           surfaceMappingActiveForMode(min(ubo.mappingFlags.x, 2u));
}
SurfaceMappingResult surfaceMappingGet() {
    return surfaceMappingGetForMode(min(ubo.mappingFlags.x, 2u));
}

void surfaceMappingCountFetch(uint n) { gSurfaceMapTextureFetchCount += n; }
vec3 surfaceMappingProjectTangent(vec3 v, vec3 n) { return smProjectTangent(v, n); }
vec3 surfaceMappingHashColor(float id) {
    float h = fract(id * 0.61803398875 + 0.13);
    return clamp(abs(fract(vec3(h) + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0,
                 0.0, 1.0);
}

#else
// Trace/telemetry passes only need the raw displacement evaluator; keep tiny
// stubs for the cached/debug entry points referenced by shared headers so
// the hot traversal module does not duplicate the shading call graph.
bool gSurfaceMapPrepared = false;
SurfaceMappingResult gSurfaceMap;
uint gSurfaceMapTextureFetchCount = 0u;
void surfaceMappingPrepare(vec3 pos, vec3 geomN, uint modeMask) {
    gSurfaceMapPrepared = true;
    gSurfaceMapTextureFetchCount = 0u;
    gSurfaceMap = smEmptyResult(0u);
}
SurfaceMappingResult surfaceMappingGetForMode(uint mode) {
    return smEmptyResult(mode);
}
SurfaceMappingResult surfaceMappingGetForMaterial(int brush) {
    return smEmptyResult(0u);
}
bool surfaceMappingSelectedForMode(uint mode) { return false; }
bool surfaceMappingSelectedForMaterial(int brush) { return false; }
bool surfaceMappingActiveForMode(uint mode) { return false; }
bool surfaceMappingActiveForMaterial(int brush) { return false; }
bool surfaceMappingSelected() { return false; }
bool surfaceMappingActive() { return false; }
SurfaceMappingResult surfaceMappingGet() { return gSurfaceMap; }
void surfaceMappingCountFetch(uint n) { gSurfaceMapTextureFetchCount += n; }
vec3 surfaceMappingProjectTangent(vec3 v, vec3 n) { return smProjectTangent(v, n); }
vec3 surfaceMappingHashColor(float id) { return vec3(0.5); }
#endif

// Direct point evaluation for displacement / shadow field sampling: never
// mutates the per-hit shading cache.
SurfaceMappingResult surfaceMappingEvaluatePoint(vec3 pos, vec3 geomN, uint mode) {
    if (!surfaceMappingModeSelected(mode)) return smTriplanarResult();
    return surfaceMappingEvaluateRaw(pos, geomN, mode);
}

#ifndef SURFACE_MAPPING_RAW_ONLY
// Debug-only curvature estimate from the same SDF geometry (central gradient
// variation along a tangent direction); bounded to two SDF samples.
float surfaceMappingCurvatureEstimate(vec3 pos, vec3 tangent) {
    vec3 t = smNormalizeOr(tangent, vec3(1.0, 0.0, 0.0));
    float h = 0.1;
    vec3 g0, g1;
    float f0 = smSdfValueGradient(pos - t * h, g0);
    float f1 = smSdfValueGradient(pos + t * h, g1);
    if (f0 > 1.0e29 || f1 > 1.0e29) return 0.0;
    vec3 n0 = smNormalizeOr(g0, vec3(0.0, 1.0, 0.0));
    vec3 n1 = smNormalizeOr(g1, vec3(0.0, 1.0, 0.0));
    return clamp(length(n1 - n0) / (2.0 * h), 0.0, 8.0);
}
#endif

#else
// Traversal-only octree passes compile this tiny stub instead of the mapping
// evaluator; their displacement field uses the Triplanar fallback and they do
// not shade materials.
vec3 smProjectTangent(vec3 v, vec3 n) { return v - n * dot(v, n); }
SurfaceMappingResult gSurfaceMap;
SurfaceMappingResult surfaceMappingGet() { return gSurfaceMap; }
SurfaceMappingResult surfaceMappingGetForMode(uint mode) { return smEmptyResult(mode); }
SurfaceMappingResult surfaceMappingGetForMaterial(int brush) { return smEmptyResult(0u); }
bool surfaceMappingActiveForMode(uint mode) { return false; }
bool surfaceMappingActiveForMaterial(int brush) { return false; }
bool surfaceMappingActive() { return false; }
void surfaceMappingPrepare(vec3 pos, vec3 geomN, uint modeMask) { gSurfaceMap = smEmptyResult(0u); }
bool surfaceMappingSelectedForMode(uint mode) { return false; }
bool surfaceMappingSelectedForMaterial(int brush) { return false; }
bool surfaceMappingSelected() { return false; }
void surfaceMappingCountFetch(uint n) { }
vec3 surfaceMappingProjectTangent(vec3 v, vec3 n) { return smProjectTangent(v, n); }
vec3 surfaceMappingHashColor(float id) { return vec3(0.5); }
SurfaceMappingResult surfaceMappingEvaluatePoint(vec3 pos, vec3 geomN, uint mode) {
    return smEmptyResult(mode);
}
#endif // SURFACE_MAPPING_DISABLED

#endif // SURFACE_MAPPING_GLSL
