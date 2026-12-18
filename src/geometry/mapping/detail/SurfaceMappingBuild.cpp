#include "src/geometry/mapping/detail/SurfaceMappingBuild.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <queue>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "src/geometry/mapping/SurfaceMappingGeodesic.hpp"
#include "src/geometry/mapping/SurfaceMappingSdf.hpp"
#include "src/core/settings/Settings.hpp"

namespace surface_mapping::detail {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

float wrapPi(float a) {
    a = std::fmod(a + kPi, kTwoPi);
    if (a < 0.0f) a += kTwoPi;
    return a - kPi;
}

glm::vec3 normalizeOr(const glm::vec3& v, const glm::vec3& fallback) {
    const float len = glm::length(v);
    if (!std::isfinite(len) || len < 1.0e-9f) return fallback;
    return v / len;
}

template <typename Fn>
void forCellsInRegion(const BuildRegion& region, float spacing, Fn&& fn) {
    if (!region.valid || spacing <= 1.0e-4f) return;
    const glm::ivec3 imin(
        static_cast<int>(std::ceil(region.min.x / spacing)),
        static_cast<int>(std::ceil(region.min.y / spacing)),
        static_cast<int>(std::ceil(region.min.z / spacing)));
    const glm::ivec3 imax(
        static_cast<int>(std::floor(region.max.x / spacing)),
        static_cast<int>(std::floor(region.max.y / spacing)),
        static_cast<int>(std::floor(region.max.z / spacing)));
    if (imin.x > imax.x || imin.y > imax.y || imin.z > imax.z) return;
    const int nx = imax.x - imin.x + 1;
    const int ny = imax.y - imin.y + 1;
    const int nz = imax.z - imin.z + 1;
    // Bound pathological root boxes; the manager already clips the working
    // region, this is a last-resort safety guard for direct callers.
    if (int64_t(nx) * int64_t(ny) * int64_t(nz) > 4'000'000) return;
    for (int z = imin.z; z <= imax.z; ++z)
        for (int y = imin.y; y <= imax.y; ++y)
            for (int x = imin.x; x <= imax.x; ++x) {
                const glm::ivec3 cell(x, y, z);
                const glm::vec3 p(static_cast<float>(x) * spacing,
                                  static_cast<float>(y) * spacing,
                                  static_cast<float>(z) * spacing);
                fn(cell, p);
            }
}

bool pointInBox(const glm::vec3& p, const glm::vec3& mn, const glm::vec3& mx,
                float margin = 0.0f) {
    return p.x >= mn.x - margin && p.x <= mx.x + margin &&
           p.y >= mn.y - margin && p.y <= mx.y + margin &&
           p.z >= mn.z - margin && p.z <= mx.z + margin;
}

float pointBoxDistance(const glm::vec3& p, const glm::vec3& mn,
                       const glm::vec3& mx) {
    const glm::vec3 d = glm::max(glm::max(mn - p, p - mx), glm::vec3(0.0f));
    return glm::length(d);
}

bool segmentBoxIntersects(const glm::vec3& a, const glm::vec3& b,
                          const glm::vec3& mn, const glm::vec3& mx) {
    const glm::vec3 bmin = glm::min(a, b);
    const glm::vec3 bmax = glm::max(a, b);
    return !(bmax.x < mn.x || bmin.x > mx.x || bmax.y < mn.y || bmin.y > mx.y ||
             bmax.z < mn.z || bmin.z > mx.z);
}

// Project a lattice point onto the SDF zero set with a bounded Newton solve.
bool projectLatticePoint(const SurfaceMappingSdf& sdf, const glm::vec3& lattice,
                         float spacing, glm::vec3& pos, glm::vec3& normal) {
    const float f = sdf.value(lattice);
    if (!std::isfinite(f)) return false;
    if (std::abs(f) > spacing * 0.85f) return false;
    const float tol = std::max(1.0e-3f, spacing * 1.0e-4f);
    glm::vec3 p(0.0f), n(0.0f);
    if (!SurfaceMappingGeodesic::projectOntoSurface(sdf, lattice, p, n, 8, tol))
        return false;
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
        return false;
    if (glm::length(p - lattice) > spacing * 1.5f) return false;
    pos = p;
    normal = n;
    return true;
}

float gridDistanceToCamera(const glm::vec3& p, const glm::vec3& cam) {
    return glm::length(p - cam);
}

void pruneSeeds(SeedCacheData& cache, const glm::vec3& camera) {
    if (cache.records.size() <= kMaxSeeds) return;
    std::vector<std::pair<float, uint64_t>> order;
    order.reserve(cache.records.size());
    for (const auto& entry : cache.records)
        order.emplace_back(gridDistanceToCamera(entry.second.pos, camera),
                           entry.first);
    std::sort(order.begin(), order.end(),
              [](const auto& a, const auto& b) {
                  if (a.first != b.first) return a.first < b.first;
                  return a.second < b.second;
              });
    std::unordered_set<uint64_t> keep;
    for (uint32_t i = 0; i < kMaxSeeds && i < order.size(); ++i)
        keep.insert(order[i].second);
    for (auto it = cache.records.begin(); it != cache.records.end();) {
        if (keep.find(it->first) == keep.end())
            it = cache.records.erase(it);
        else
            ++it;
    }
    cache.edges.erase(
        std::remove_if(cache.edges.begin(), cache.edges.end(),
                       [&](const SeedEdge& e) {
                           return keep.find(e.keyA) == keep.end() ||
                                  keep.find(e.keyB) == keep.end();
                       }),
        cache.edges.end());
}

void pruneCharts(ChartCacheData& cache, const glm::vec3& camera) {
    if (cache.records.size() <= kMaxCharts) return;
    std::vector<std::pair<float, uint64_t>> order;
    order.reserve(cache.records.size());
    for (const auto& entry : cache.records)
        order.emplace_back(gridDistanceToCamera(entry.second.origin, camera),
                           entry.first);
    std::sort(order.begin(), order.end(),
              [](const auto& a, const auto& b) {
                  if (a.first != b.first) return a.first < b.first;
                  return a.second < b.second;
              });
    std::unordered_set<uint64_t> keep;
    for (uint32_t i = 0; i < kMaxCharts && i < order.size(); ++i)
        keep.insert(order[i].second);
    for (auto it = cache.records.begin(); it != cache.records.end();) {
        if (keep.find(it->first) == keep.end())
            it = cache.records.erase(it);
        else
            ++it;
    }
}

struct HashCell {
    int x, y, z;
    bool operator==(const HashCell& o) const {
        return x == o.x && y == o.y && z == o.z;
    }
};
struct HashCellHasher {
    size_t operator()(const HashCell& c) const {
        size_t h = static_cast<size_t>(c.x) * 73856093u;
        h ^= static_cast<size_t>(c.y) * 19349663u;
        h ^= static_cast<size_t>(c.z) * 83492791u;
        return h;
    }
};

HashCell hashCellOf(const glm::vec3& p, float cellSize) {
    return HashCell{static_cast<int>(std::floor(p.x / cellSize)),
                    static_cast<int>(std::floor(p.y / cellSize)),
                    static_cast<int>(std::floor(p.z / cellSize))};
}

bool buildSeedEdge(const SurfaceMappingSdf& sdf, const SeedRecord& a,
                   const SeedRecord& b, const MappingBuildSettings& settings,
                   SeedEdge& edge) {
    const float maxWalk = std::max(settings.seedMaxPatchRadius, 0.5f);
    const int steps = std::clamp(settings.seedSteps, 1, 64);
    const float minWalk = std::max(0.05f, settings.seedSpacing * 0.003f);
    const SurfaceMappingGeodesic::Result ab = SurfaceMappingGeodesic::logMap(
        sdf, b.pos, a.pos, a.normal, a.e1Ref, maxWalk, steps,
        settings.seedCurvatureAware, 0.35f, minWalk);
    if (!ab.ok) return false;
    const SurfaceMappingGeodesic::Result ba = SurfaceMappingGeodesic::logMap(
        sdf, a.pos, b.pos, b.normal, b.e1Ref, maxWalk, steps,
        settings.seedCurvatureAware, 0.35f, minWalk);
    if (!ba.ok) return false;
    // ab.transport maps A's tangent frame onto the query (B) tangent plane.
    const glm::vec3 ta = normalizeOr(ab.transport * a.e1Ref, b.e1Ref);
    const glm::vec3 tb = normalizeOr(ba.transport * b.e1Ref, a.e1Ref);
    edge = SeedEdge{};
    edge.keyA = cellKey(a.cell);
    edge.keyB = cellKey(b.cell);
    edge.distAB = ab.distance;
    edge.distBA = ba.distance;
    edge.deltaAB = std::atan2(glm::dot(ta, b.e2Ref), glm::dot(ta, b.e1Ref));
    edge.deltaBA = std::atan2(glm::dot(tb, a.e2Ref), glm::dot(tb, a.e1Ref));
    edge.logAInBRef = ba.uv;
    edge.logBInARef = ab.uv;
    const float d = std::max(0.5f * (ab.distance + ba.distance), 0.1f);
    edge.weight = 1.0f / (d * d);
    return true;
}

glm::vec2 rotate2(const glm::vec2& v, float angle) {
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return glm::vec2(c * v.x - s * v.y, s * v.x + c * v.y);
}

// Build adjacency lists from edge set (top maxConnections per seed by
// geodesic distance).
void rebuildSeedAdjacency(SeedCacheData& cache, int maxConnections) {
    const int cap = std::clamp(maxConnections, 1, int(kMaxSeedConnections));
    for (auto& entry : cache.records) entry.second.neighbors.clear();
    std::unordered_map<uint64_t, std::vector<SeedNeighbor>> acc;
    for (const auto& e : cache.edges) {
        if (cache.records.find(e.keyA) == cache.records.end() ||
            cache.records.find(e.keyB) == cache.records.end())
            continue;
        const float d = 0.5f * (e.distAB + e.distBA);
        acc[e.keyA].push_back(SeedNeighbor{e.keyB, d});
        acc[e.keyB].push_back(SeedNeighbor{e.keyA, d});
    }
    for (auto& entry : cache.records) {
        auto it = acc.find(entry.first);
        if (it == acc.end()) continue;
        auto& list = it->second;
        std::sort(list.begin(), list.end(), [](const SeedNeighbor& a,
                                               const SeedNeighbor& b) {
            return a.distance < b.distance;
        });
        if (static_cast<int>(list.size()) > cap) list.resize(static_cast<size_t>(cap));
        entry.second.neighbors = std::move(list);
    }
}

// Periodic angular spline helper for the CPU chart alignment (same math as
// SurfaceMappingChartBuilder; duplicated here to avoid exposing internals).
bool evalChartTangent(const ChartRecord& chart, float r, float theta,
                      glm::vec3& pos, glm::vec3& ju, glm::vec3& jv) {
    glm::vec3 dr(0.0f), dt(0.0f);
    if (!evaluateChart(chart, r, theta, pos, &dr, &dt)) return false;
    const float c = std::cos(theta);
    const float s = std::sin(theta);
    if (r < 1.0e-4f) {
        ju = chart.e1;
        jv = chart.e2;
        return true;
    }
    ju = c * dr - (s / r) * dt;
    jv = s * dr + (c / r) * dt;
    const float lu = glm::length(ju);
    const float lv = glm::length(jv);
    if (!std::isfinite(lu) || !std::isfinite(lv) || lu < 1.0e-5f || lv < 1.0e-5f)
        return false;
    ju /= lu;
    jv /= lv;
    return true;
}

struct ChartAlignEdge {
    uint64_t keyA = 0;
    uint64_t keyB = 0;
    float delta = 0.0f; // psiB = psiA + delta
    float weight = 1.0f;
    std::vector<std::pair<glm::vec2, glm::vec2>> samples; // localA, localB
};

void solveComponentAnchors(
    const std::vector<uint64_t>& keys,
    const std::vector<ChartAlignEdge>& edges,
    const std::unordered_set<uint64_t>& fixed,
    std::unordered_set<uint64_t>& anchors) {
    std::unordered_map<uint64_t, int> index;
    for (size_t i = 0; i < keys.size(); ++i) index[keys[i]] = static_cast<int>(i);
    std::vector<int> parent(keys.size());
    for (size_t i = 0; i < parent.size(); ++i) parent[i] = static_cast<int>(i);
    auto find = [&](int a) {
        while (parent[a] != a) {
            parent[a] = parent[parent[a]];
            a = parent[a];
        }
        return a;
    };
    auto unite = [&](int a, int b) {
        a = find(a); b = find(b);
        if (a != b) parent[a] = b;
    };
    for (const auto& e : edges) {
        auto ia = index.find(e.keyA), ib = index.find(e.keyB);
        if (ia != index.end() && ib != index.end()) unite(ia->second, ib->second);
    }
    std::unordered_map<int, bool> hasFixed;
    for (size_t i = 0; i < keys.size(); ++i)
        if (fixed.find(keys[i]) != fixed.end()) hasFixed[find(static_cast<int>(i))] = true;
    std::unordered_map<int, uint64_t> bestAnchor;
    for (size_t i = 0; i < keys.size(); ++i) {
        const int r = find(static_cast<int>(i));
        if (hasFixed[r]) continue;
        auto it = bestAnchor.find(r);
        if (it == bestAnchor.end() || keys[i] < it->second)
            bestAnchor[r] = keys[i];
    }
    for (const auto& entry : bestAnchor) anchors.insert(entry.second);
}

// Generic periodic value solve (psi angles or t coordinates) using BFS init +
// Gauss-Seidel relaxation. Here we keep explicit implementations in the two
// solvers below because the edge equations differ.
void rebuildChartOverlapEdges(const ChartCacheData& cache,
                              const MappingBuildSettings& settings,
                              std::vector<ChartAlignEdge>& edges) {
    edges.clear();
    std::vector<uint64_t> keys;
    keys.reserve(cache.records.size());
    for (const auto& e : cache.records) keys.push_back(e.first);
    std::unordered_map<uint64_t, std::vector<uint64_t>> hashGrid;
    const float cellSize = std::max(settings.chart.maxRadius, 1.0f);
    auto cellOf = [&](const glm::vec3& p) -> uint64_t {
        const HashCell c = hashCellOf(p, cellSize);
        return (uint64_t(uint32_t(c.x)) << 42u) ^
               (uint64_t(uint32_t(c.y)) << 21u) ^ uint64_t(uint32_t(c.z));
    };
    for (uint64_t k : keys) {
        const ChartRecord& c = cache.records.at(k);
        hashGrid[cellOf(c.origin)].push_back(k);
    }
    const HashCell originCell{0, 0, 0};
    (void)originCell;
    std::set<std::pair<uint64_t, uint64_t>> pairSet;
    auto addEdgeForPair = [&](uint64_t ka, uint64_t kb) {
        if (ka == kb) return;
        if (ka > kb) std::swap(ka, kb);
        if (!pairSet.insert({ka, kb}).second) return;
        const ChartRecord& a = cache.records.at(ka);
        const ChartRecord& b = cache.records.at(kb);
        const float d = glm::length(a.origin - b.origin);
        if (d > a.validityRadius + b.validityRadius + 1.0e-3f) return;
        const int sampleAngles = std::clamp(
            int(std::round(float(std::min(a.radialCount, b.radialCount)) *
                           std::clamp(settings.chartSampleDensity, 0.25f, 4.0f))),
            4, 32);
        const float selTol = std::max(0.05f, 0.015f * a.validityRadius);
        std::vector<std::pair<glm::vec2, glm::vec2>> shared;
        float sinSum = 0.0f, cosSum = 0.0f;
        for (int ring = 0; ring < 2 && shared.size() < 16; ++ring) {
            const float rA = a.validityRadius * (ring == 0 ? 0.55f : 0.85f);
            if (rA <= 1.0e-4f) continue;
            for (int si = 0; si < sampleAngles && shared.size() < 16; ++si) {
                const float thetaA = kTwoPi * float(si) / float(sampleAngles) +
                                     (ring == 1 ? 0.5f * kTwoPi / float(sampleAngles) : 0.0f);
                glm::vec3 P(0.0f), juA(0.0f), jvA(0.0f);
                if (!evalChartTangent(a, rA, thetaA, P, juA, jvA)) continue;
                float rB = 0.0f, thetaB = 0.0f, resB = 0.0f;
                if (!invertChart(b, P, rB, thetaB, resB, 7, selTol)) continue;
                if (rB <= 0.01f || rB > b.validityRadius * 0.99f) continue;
                glm::vec3 P2(0.0f), juB(0.0f), jvB(0.0f);
                if (!evalChartTangent(b, rB, thetaB, P2, juB, jvB)) continue;
                const glm::vec3 N = normalizeOr(glm::cross(juA, jvA),
                                                normalizeOr(a.normal, glm::vec3(0.0f, 1.0f, 0.0f)));
                const glm::vec3 nB = normalizeOr(glm::cross(juB, jvB), N);
                // Ju_i and Ju_j live in the same tangent plane at P; use the
                // chart A normal to measure their signed angle.
                (void)nB;
                const float sn = glm::dot(glm::cross(juA, juB), N);
                const float cs = glm::dot(juA, juB);
                const float dAngle = std::atan2(sn, cs);
                sinSum += std::sin(dAngle);
                cosSum += std::cos(dAngle);
                const float cA = std::cos(thetaA), sA = std::sin(thetaA);
                const float cB = std::cos(thetaB), sB = std::sin(thetaB);
                shared.emplace_back(glm::vec2(rA * cA, rA * sA),
                                    glm::vec2(rB * cB, rB * sB));
            }
        }
        if (shared.empty()) return;
        ChartAlignEdge e;
        e.keyA = ka;
        e.keyB = kb;
        // Signed angle from A's world tangent to B's world tangent.
        e.delta = std::atan2(sinSum, cosSum);
        e.weight = 1.0f / std::max(1.0f, d);
        e.samples = std::move(shared);
        edges.push_back(std::move(e));
    };

    for (uint64_t ka : keys) {
        const ChartRecord& a = cache.records.at(ka);
        const HashCell ca = hashCellOf(a.origin, cellSize);
        // Any chart whose origin can be within validityA+validityB <= 2*cellSize
        // needs a +/-2 cell search.
        for (int dz = -2; dz <= 2; ++dz)
            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx) {
                    const HashCell nc{ca.x + dx, ca.y + dy, ca.z + dz};
                    const uint64_t nk = (uint64_t(uint32_t(nc.x)) << 42u) ^
                                        (uint64_t(uint32_t(nc.y)) << 21u) ^
                                        uint64_t(uint32_t(nc.z));
                    auto it = hashGrid.find(nk);
                    if (it == hashGrid.end()) continue;
                    for (uint64_t kb : it->second) addEdgeForPair(ka, kb);
                }
    }
}

}  // namespace

void solveSeedAlignment(SeedCacheData& cache,
                        const std::vector<uint64_t>& fixedKeyList,
                        const MappingBuildSettings& settings) {
    (void)settings;
    if (cache.records.empty()) return;
    std::unordered_set<uint64_t> fixed(fixedKeyList.begin(), fixedKeyList.end());
    std::vector<uint64_t> keys;
    keys.reserve(cache.records.size());
    for (const auto& e : cache.records) keys.push_back(e.first);
    std::unordered_map<uint64_t, int> index;
    index.reserve(keys.size() * 2);
    for (size_t i = 0; i < keys.size(); ++i) index[keys[i]] = static_cast<int>(i);

    // Edge incidence: directed constraints for each endpoint.
    struct Directed {
        int other;
        float delta; // phi_self = phi_other + delta
        float logAInB; // only meaningful for A->B offset constraint
        float weight;
        bool isA;
    };
    std::vector<std::vector<Directed>> incidence(keys.size());
    for (const auto& e : cache.edges) {
        auto ia = index.find(e.keyA), ib = index.find(e.keyB);
        if (ia == index.end() || ib == index.end()) continue;
        const int a = ia->second, b = ib->second;
        // phi_B = phi_A + deltaAB
        incidence[b].push_back(Directed{a, e.deltaAB, 0.0f, e.weight, false});
        incidence[a].push_back(Directed{b, e.deltaBA, 0.0f, e.weight, true});
    }

    // Anchor each seed-graph connected component: components touching an
    // incremental fixed seed keep those fixed; otherwise the deterministic
    // smallest cell key anchors the component's gauge (frame angle + UV
    // offset). Without this the free edges would not couple seed charts.
    std::unordered_set<uint64_t> anchors;
    {
        std::vector<int> parent(keys.size());
        for (size_t i = 0; i < parent.size(); ++i) parent[i] = int(i);
        auto findRoot = [&](int a) {
            while (parent[a] != a) {
                parent[a] = parent[parent[a]];
                a = parent[a];
            }
            return a;
        };
        auto unite = [&](int a, int b) {
            a = findRoot(a); b = findRoot(b);
            if (a != b) parent[a] = b;
        };
        for (const auto& e : cache.edges) {
            auto ia = index.find(e.keyA), ib = index.find(e.keyB);
            if (ia != index.end() && ib != index.end())
                unite(ia->second, ib->second);
        }
        std::unordered_map<int, bool> hasFixed;
        for (size_t i = 0; i < keys.size(); ++i)
            if (fixed.count(keys[i])) hasFixed[findRoot(int(i))] = true;
        std::unordered_map<int, uint64_t> bestAnchor;
        for (size_t i = 0; i < keys.size(); ++i) {
            const int root = findRoot(int(i));
            if (hasFixed[root]) continue;
            auto it = bestAnchor.find(root);
            if (it == bestAnchor.end() || keys[i] < it->second)
                bestAnchor[root] = keys[i];
        }
        for (const auto& entry : bestAnchor) anchors.insert(entry.second);
    }
    std::vector<bool> isFixed(keys.size(), false);
    for (size_t i = 0; i < keys.size(); ++i)
        if (fixed.count(keys[i]) || anchors.count(keys[i])) isFixed[i] = true;

    // Frame angles: BFS initialize unassigned values from fixed/anchors.
    std::vector<float> phi(keys.size(), 0.0f);
    std::vector<bool> assigned(keys.size(), false);
    std::queue<int> q;
    for (size_t i = 0; i < keys.size(); ++i) {
        phi[i] = cache.records.at(keys[i]).phi;
        if (isFixed[i]) {
            assigned[i] = true;
            q.push(static_cast<int>(i));
        }
    }
    std::vector<float> deltaToOther(keys.size(), 0.0f);
    while (!q.empty()) {
        const int k = q.front();
        q.pop();
        for (const Directed& d : incidence[k]) {
            if (assigned[d.other]) continue;
            phi[d.other] = wrapPi(phi[k] + d.delta);
            assigned[d.other] = true;
            q.push(d.other);
        }
    }
    for (size_t i = 0; i < phi.size(); ++i) phi[i] = wrapPi(phi[i]);

    for (int iter = 0; iter < 200; ++iter) {
        float maxDelta = 0.0f;
        for (size_t i = 0; i < keys.size(); ++i) {
            if (isFixed[i] || incidence[i].empty()) continue;
            float sum = 0.0f, wsum = 0.0f;
            for (const Directed& d : incidence[i]) {
                if (!assigned[d.other]) continue;
                float target = phi[d.other] + d.delta;
                target += kTwoPi * std::round((phi[i] - target) / kTwoPi);
                sum += d.weight * target;
                wsum += d.weight;
            }
            if (wsum <= 0.0f) continue;
            const float next = wrapPi(sum / wsum);
            const float diff = wrapPi(next - phi[i]);
            phi[i] = next;
            maxDelta = std::max(maxDelta, std::abs(diff));
        }
        if (maxDelta < 1.0e-5f) break;
    }

    // Choose e1 frames from the solved angles.
    for (size_t i = 0; i < keys.size(); ++i) {
        SeedRecord& rec = cache.records.at(keys[i]);
        rec.phi = phi[i];
        const float c = std::cos(phi[i]), s = std::sin(phi[i]);
        rec.e1 = normalizeOr(c * rec.e1Ref + s * rec.e2Ref, rec.e1Ref);
    }

    // Offsets: offset_A - offset_B = Rot(-phi_B) * logAInBRef.
    std::vector<glm::vec2> offset(keys.size(), glm::vec2(0.0f));
    for (size_t i = 0; i < keys.size(); ++i)
        offset[i] = cache.records.at(keys[i]).offset;
    assigned.assign(keys.size(), false);
    while (!q.empty()) q.pop();
    for (size_t i = 0; i < keys.size(); ++i) {
        if (isFixed[i]) {
            assigned[i] = true;
            q.push(static_cast<int>(i));
        }
    }
    auto edgeOffsetConstraint = [&](const SeedEdge& e) -> glm::vec2 {
        auto ib = index.find(e.keyB);
        if (ib == index.end()) return glm::vec2(0.0f);
        return rotate2(e.logAInBRef, -phi[ib->second]);
    };
    while (!q.empty()) {
        const int k = q.front();
        q.pop();
        for (const auto& e : cache.edges) {
            auto ia = index.find(e.keyA), ib = index.find(e.keyB);
            if (ia == index.end() || ib == index.end()) continue;
            const int a = ia->second, b = ib->second;
            if (a != k && b != k) continue;
            const int other = (a == k) ? b : a;
            if (assigned[other]) continue;
            const glm::vec2 c = edgeOffsetConstraint(e);
            if (k == a) { // offset_A = offset_B + c
                offset[b] = offset[a] - c;
            } else { // k == b: offset_B = offset_A - c
                offset[a] = offset[b] + c;
            }
            assigned[other] = true;
            q.push(other);
        }
    }
    for (int iter = 0; iter < 200; ++iter) {
        float maxDelta = 0.0f;
        for (const auto& e : cache.edges) {
            auto ia = index.find(e.keyA), ib = index.find(e.keyB);
            if (ia == index.end() || ib == index.end()) continue;
            const int a = ia->second, b = ib->second;
            const glm::vec2 c = edgeOffsetConstraint(e);
            if (!isFixed[a] && !isFixed[b]) {
                // Symmetric average update avoids a directional bias when both
                // endpoints are free.
                const glm::vec2 targetA = 0.5f * (offset[a] + (offset[b] + c));
                const glm::vec2 targetB = 0.5f * (offset[b] + (offset[a] - c));
                maxDelta = std::max(maxDelta, glm::length(targetA - offset[a]));
                maxDelta = std::max(maxDelta, glm::length(targetB - offset[b]));
                offset[a] = targetA;
                offset[b] = targetB;
            } else if (!isFixed[a]) {
                const glm::vec2 target = offset[b] + c;
                maxDelta = std::max(maxDelta, glm::length(target - offset[a]));
                offset[a] = target;
            } else if (!isFixed[b]) {
                const glm::vec2 target = offset[a] - c;
                maxDelta = std::max(maxDelta, glm::length(target - offset[b]));
                offset[b] = target;
            }
        }
        if (maxDelta < 1.0e-4f) break;
    }
    for (size_t i = 0; i < keys.size(); ++i) {
        SeedRecord& rec = cache.records.at(keys[i]);
        if (!isFixed[i]) rec.offset = offset[i];
        else if (fixed.count(keys[i]))
            rec.offset = offset[i];
        else
            rec.offset = offset[i];
    }
    (void)deltaToOther;
}

void updateSeedCache(const SurfaceMappingSdf& sdf,
                     const MappingBuildSettings& settings,
                     const BuildRegion& workRegion, bool fullRebuild,
                     const glm::vec3& dirtyMin, const glm::vec3& dirtyMax,
                     uint64_t revision, SeedCacheData& cache) {
    const float spacing = std::max(settings.seedSpacing, 2.0f);
    const float maxWalk = std::max(settings.seedMaxPatchRadius, spacing);
    const glm::vec3 dirtyMargin(maxWalk * 0.35f + spacing * 0.8f);
    const glm::vec3 dmn = dirtyMin - dirtyMargin;
    const glm::vec3 dmx = dirtyMax + dirtyMargin;
    if (fullRebuild) {
        cache.records.clear();
        cache.edges.clear();
        cache.latticeCells.clear();
        cache.rejectedCandidates = 0;
    }

    std::unordered_set<uint64_t> fixedSet;
    std::unordered_set<uint64_t> droppedEdgeEndpoints;
    if (!fullRebuild) {
        for (const auto& entry : cache.records) {
            const SeedRecord& rec = entry.second;
            if (pointInBox(rec.pos, dmn, dmx))
                continue;
            fixedSet.insert(entry.first);
        }
        // Remove affected records.
        for (auto it = cache.records.begin(); it != cache.records.end();) {
            if (fixedSet.find(it->first) == fixedSet.end())
                it = cache.records.erase(it);
            else
                ++it;
        }
        // Remove edges touching removed seeds or crossing the dirty box.
        std::vector<SeedEdge> kept;
        kept.reserve(cache.edges.size());
        for (const SeedEdge& e : cache.edges) {
            auto ia = cache.records.find(e.keyA);
            auto ib = cache.records.find(e.keyB);
            if (ia == cache.records.end() || ib == cache.records.end()) continue;
            if (segmentBoxIntersects(ia->second.pos, ib->second.pos,
                                     dirtyMin - glm::vec3(spacing * 0.5f),
                                     dirtyMax + glm::vec3(spacing * 0.5f))) {
                droppedEdgeEndpoints.insert(e.keyA);
                droppedEdgeEndpoints.insert(e.keyB);
                continue;
            }
            kept.push_back(e);
        }
        cache.edges.swap(kept);
    }

    std::vector<uint64_t> fixedKeys;
    if (!fullRebuild)
        fixedKeys.assign(fixedSet.begin(), fixedSet.end());

    // Scan the affected lattice region (whole working region on full build).
    BuildRegion scan = workRegion;
    if (!fullRebuild) {
        scan.valid = true;
        scan.min = glm::max(workRegion.min, dirtyMin - glm::vec3(spacing * 1.25f));
        scan.max = glm::min(workRegion.max, dirtyMax + glm::vec3(spacing * 1.25f));
        if (scan.min.x > scan.max.x || scan.min.y > scan.max.y ||
            scan.min.z > scan.max.z)
            scan.valid = false;
    }
    std::vector<std::pair<uint64_t, SeedRecord>> seedCandidates;
    constexpr size_t kSeedCandidateLimit = 16384;
    if (scan.valid) {
        forCellsInRegion(scan, spacing, [&](const glm::ivec3& cell,
                                             const glm::vec3& lattice) {
            const uint64_t key = cellKey(cell);
            if (cache.records.find(key) != cache.records.end()) return;
            if (seedCandidates.size() >= kSeedCandidateLimit) {
                ++cache.rejectedCandidates;
                return;
            }
            glm::vec3 pos(0.0f), normal(0.0f);
            if (!projectLatticePoint(sdf, lattice, spacing, pos, normal)) {
                ++cache.rejectedCandidates;
                return;
            }
            if (!pointInBox(pos, workRegion.min, workRegion.max,
                            spacing * 0.5f)) {
                ++cache.rejectedCandidates;
                return;
            }
            SeedRecord rec;
            rec.cell = cell;
            rec.pos = pos;
            rec.normal = normal;
            SurfaceMappingGeodesic::tangentFrame(normal, rec.e1Ref, rec.e2Ref);
            rec.e1 = rec.e1Ref;
            rec.offset = glm::vec2(0.0f);
            rec.phi = 0.0f;
            rec.maxWalk = maxWalk;
            rec.valid = true;
            seedCandidates.emplace_back(key, rec);
        });
    }
    // Working-set placement: keep the seeds nearest the camera, with a
    // deterministic cell-key tie break. Camera motion alone never triggers a
    // rebuild; an edit while the camera moved refreshes the bounded working
    // set without changing unaffected fixed seeds' frames/offsets.
    std::sort(seedCandidates.begin(), seedCandidates.end(),
              [&](const auto& a, const auto& b) {
                  const float da = gridDistanceToCamera(a.second.pos,
                                                        settings.cameraPos);
                  const float db = gridDistanceToCamera(b.second.pos,
                                                        settings.cameraPos);
                  if (da != db) return da < db;
                  return a.first < b.first;
              });
    std::vector<uint64_t> newKeys;
    const size_t seedInsertLimit =
        fullRebuild ? size_t(kMaxSeeds) : size_t(kMaxSeeds) * 2u;
    for (const auto& candidate : seedCandidates) {
        if (cache.records.size() >= seedInsertLimit) {
            ++cache.rejectedCandidates;
            continue;
        }
        bool duplicate = false;
        for (const auto& entry : cache.records) {
            if (glm::length(entry.second.pos - candidate.second.pos) <
                spacing * 0.30f) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            ++cache.rejectedCandidates;
            continue;
        }
        cache.records.emplace(candidate.first, candidate.second);
        newKeys.push_back(candidate.first);
    }
    pruneSeeds(cache, settings.cameraPos);
    cache.acceptedCandidates = cache.records.size();

    // Rebuild edges for new seeds and for existing seeds that lost an edge.
    std::unordered_set<uint64_t> existingPairs;
    auto pairKey = [](uint64_t a, uint64_t b) {
        if (a > b) std::swap(a, b);
        return (a * 1099511628211ull) ^ b;
    };
    for (const auto& e : cache.edges)
        existingPairs.insert(pairKey(e.keyA, e.keyB));

    std::unordered_set<uint64_t> recompute;
    for (uint64_t k : newKeys) recompute.insert(k);
    if (!fullRebuild) {
        for (uint64_t k : droppedEdgeEndpoints) {
            if (cache.records.find(k) != cache.records.end()) recompute.insert(k);
        }
        for (auto& entry : cache.records) {
            if (pointInBox(entry.second.pos, dmn, dmx)) recompute.insert(entry.first);
        }
    } else {
        for (auto& entry : cache.records) recompute.insert(entry.first);
    }

    // Spatial hash over all current seeds.
    const float searchRadius = maxWalk;
    std::unordered_map<HashCell, std::vector<uint64_t>, HashCellHasher> grid;
    for (const auto& entry : cache.records)
        grid[hashCellOf(entry.second.pos, searchRadius)].push_back(entry.first);
    std::vector<uint64_t> sortedRecompute(recompute.begin(), recompute.end());
    std::sort(sortedRecompute.begin(), sortedRecompute.end());
    for (uint64_t ka : sortedRecompute) {
        auto ita = cache.records.find(ka);
        if (ita == cache.records.end()) continue;
        const HashCell ca = hashCellOf(ita->second.pos, searchRadius);
        std::vector<uint64_t> candidates;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const HashCell nc{ca.x + dx, ca.y + dy, ca.z + dz};
                    auto it = grid.find(nc);
                    if (it == grid.end()) continue;
                    for (uint64_t kb : it->second) {
                        if (kb == ka) continue;
                        if (existingPairs.count(pairKey(ka, kb))) continue;
                        const SeedRecord& a = ita->second;
                        const SeedRecord& b = cache.records.at(kb);
                        const float d = glm::length(a.pos - b.pos);
                        if (d > searchRadius || d < 0.25f) continue;
                        if (std::find(candidates.begin(), candidates.end(), kb) ==
                            candidates.end())
                            candidates.push_back(kb);
                    }
                }
        std::sort(candidates.begin(), candidates.end());
        for (uint64_t kb : candidates) {
            if (cache.edges.size() > 8192) break;
            if (existingPairs.count(pairKey(ka, kb))) continue;
            SeedEdge edge;
            if (!buildSeedEdge(sdf, cache.records.at(ka), cache.records.at(kb),
                               settings, edge))
                continue;
            cache.edges.push_back(edge);
            existingPairs.insert(pairKey(ka, kb));
        }
    }
    rebuildSeedAdjacency(cache, settings.seedMaxConnections);
    // Isolated seeds (typically lattice projections on a sharp edge/corner
    // that cannot connect to the face graph) would own a valid patch with an
    // independent gauge and create a seam against the face seeds. Drop them
    // so those hits use the nearest connected face seed instead.
    if (cache.records.size() > 1) {
        for (auto it = cache.records.begin(); it != cache.records.end();) {
            if (it->second.neighbors.empty()) {
                ++cache.rejectedCandidates;
                it = cache.records.erase(it);
            } else {
                ++it;
            }
        }
        newKeys.erase(std::remove_if(newKeys.begin(), newKeys.end(),
                                     [&](uint64_t k) {
                                         return cache.records.find(k) ==
                                                cache.records.end();
                                     }),
                      newKeys.end());
        fixedKeys.erase(std::remove_if(fixedKeys.begin(), fixedKeys.end(),
                                       [&](uint64_t k) {
                                           return cache.records.find(k) ==
                                                  cache.records.end();
                                       }),
                        fixedKeys.end());
        cache.acceptedCandidates = cache.records.size();
    }
    solveSeedAlignment(cache, fixedKeys, settings);
    cache.revision = revision;
}

void solveChartAlignment(ChartCacheData& cache,
                         const std::vector<uint64_t>& fixedKeyList,
                         const MappingBuildSettings& settings) {
    if (cache.records.empty()) return;
    std::unordered_set<uint64_t> fixed(fixedKeyList.begin(), fixedKeyList.end());
    std::vector<uint64_t> keys;
    keys.reserve(cache.records.size());
    for (const auto& e : cache.records) keys.push_back(e.first);
    std::unordered_map<uint64_t, int> index;
    for (size_t i = 0; i < keys.size(); ++i) index[keys[i]] = static_cast<int>(i);

    std::vector<ChartAlignEdge> edges;
    rebuildChartOverlapEdges(cache, settings, edges);

    struct Directed {
        int other;
        float delta;
        float weight;
    };
    std::vector<std::vector<Directed>> incidence(keys.size());
    for (const auto& e : edges) {
        auto ia = index.find(e.keyA), ib = index.find(e.keyB);
        if (ia == index.end() || ib == index.end()) continue;
        // Local coordinates rotate by the inverse basis change; aligned UV
        // = R(psi) * localUV, so matching the world tangent frames gives
        // psiB = psiA + delta where delta is the signed angle from A's world
        // tangent to B's around the normal.
        incidence[ib->second].push_back(Directed{ia->second, e.delta, e.weight});
        incidence[ia->second].push_back(Directed{ib->second, -e.delta, e.weight});
    }
    std::unordered_set<uint64_t> anchors;
    solveComponentAnchors(keys, edges, fixed, anchors);
    std::vector<bool> isFixed(keys.size(), false);
    for (size_t i = 0; i < keys.size(); ++i)
        if (fixed.count(keys[i]) || anchors.count(keys[i])) isFixed[i] = true;

    // Current-transform angles from uvCos/uvSin for fixed charts.
    std::vector<float> psi(keys.size(), 0.0f);
    std::vector<glm::vec2> trans(keys.size(), glm::vec2(0.0f));
    for (size_t i = 0; i < keys.size(); ++i) {
        const ChartRecord& rec = cache.records.at(keys[i]);
        psi[i] = std::atan2(rec.uvSin, rec.uvCos);
        trans[i] = rec.uvOffset;
    }
    std::vector<bool> assigned(keys.size(), false);
    std::queue<int> q;
    for (size_t i = 0; i < keys.size(); ++i) {
        if (isFixed[i]) {
            assigned[i] = true;
            q.push(static_cast<int>(i));
        }
    }
    while (!q.empty()) {
        const int k = q.front();
        q.pop();
        for (const Directed& d : incidence[k]) {
            if (assigned[d.other]) continue;
            psi[d.other] = wrapPi(psi[k] + d.delta);
            assigned[d.other] = true;
            q.push(d.other);
        }
    }
    for (size_t i = 0; i < psi.size(); ++i) psi[i] = wrapPi(psi[i]);
    for (int iter = 0; iter < 200; ++iter) {
        float maxDelta = 0.0f;
        for (size_t i = 0; i < keys.size(); ++i) {
            if (isFixed[i] || incidence[i].empty()) continue;
            float sum = 0.0f, wsum = 0.0f;
            for (const Directed& d : incidence[i]) {
                if (!assigned[d.other]) continue;
                float target = psi[d.other] + d.delta;
                target += kTwoPi * std::round((psi[i] - target) / kTwoPi);
                sum += d.weight * target;
                wsum += d.weight;
            }
            if (wsum <= 0.0f) continue;
            const float next = wrapPi(sum / wsum);
            maxDelta = std::max(maxDelta, std::abs(wrapPi(next - psi[i])));
            psi[i] = next;
        }
        if (maxDelta < 1.0e-5f) break;
    }

    // Translation solve: t_A - t_B = avg(R(psi_B) lB - R(psi_A) lA).
    auto edgeTranslation = [&](const ChartAlignEdge& e, int ia, int ib) {
        glm::vec2 sum(0.0f);
        for (const auto& sample : e.samples) {
            const glm::vec2 ra = rotate2(sample.first, psi[ia]);
            const glm::vec2 rb = rotate2(sample.second, psi[ib]);
            sum += rb - ra;
        }
        if (e.samples.empty()) return glm::vec2(0.0f);
        return sum / float(e.samples.size());
    };
    assigned.assign(keys.size(), false);
    while (!q.empty()) q.pop();
    for (size_t i = 0; i < keys.size(); ++i) {
        if (isFixed[i]) {
            assigned[i] = true;
            q.push(static_cast<int>(i));
        }
    }
    while (!q.empty()) {
        const int k = q.front();
        q.pop();
        for (const auto& e : edges) {
            auto ia = index.find(e.keyA), ib = index.find(e.keyB);
            if (ia == index.end() || ib == index.end()) continue;
            const int a = ia->second, b = ib->second;
            if (a != k && b != k) continue;
            const int other = (a == k) ? b : a;
            if (assigned[other]) continue;
            const glm::vec2 c = edgeTranslation(e, ia->second, ib->second);
            if (k == a) trans[b] = trans[a] - c;
            else trans[a] = trans[b] + c;
            assigned[other] = true;
            q.push(other);
        }
    }
    for (int iter = 0; iter < 200; ++iter) {
        float maxDelta = 0.0f;
        for (const auto& e : edges) {
            auto ia = index.find(e.keyA), ib = index.find(e.keyB);
            if (ia == index.end() || ib == index.end()) continue;
            const int a = ia->second, b = ib->second;
            const glm::vec2 c = edgeTranslation(e, a, b);
            if (!isFixed[a] && !isFixed[b]) {
                const glm::vec2 ta = 0.5f * (trans[a] + (trans[b] + c));
                const glm::vec2 tb = 0.5f * (trans[b] + (trans[a] - c));
                maxDelta = std::max(maxDelta, glm::length(ta - trans[a]));
                maxDelta = std::max(maxDelta, glm::length(tb - trans[b]));
                trans[a] = ta;
                trans[b] = tb;
            } else if (!isFixed[a]) {
                const glm::vec2 ta = trans[b] + c;
                maxDelta = std::max(maxDelta, glm::length(ta - trans[a]));
                trans[a] = ta;
            } else if (!isFixed[b]) {
                const glm::vec2 tb = trans[a] - c;
                maxDelta = std::max(maxDelta, glm::length(tb - trans[b]));
                trans[b] = tb;
            }
        }
        if (maxDelta < 1.0e-4f) break;
    }
    for (size_t i = 0; i < keys.size(); ++i) {
        ChartRecord& rec = cache.records.at(keys[i]);
        if (fixed.count(keys[i])) continue;
        rec.uvCos = std::cos(psi[i]);
        rec.uvSin = std::sin(psi[i]);
        rec.uvOffset = trans[i];
    }
}

void updateChartCache(const SurfaceMappingSdf& sdf,
                      const MappingBuildSettings& settings,
                      const BuildRegion& workRegion, bool fullRebuild,
                      const glm::vec3& dirtyMin, const glm::vec3& dirtyMax,
                      uint64_t revision, ChartCacheData& cache) {
    const float spacing = std::max(settings.chartPlacementSpacing, 2.0f);
    const ChartBuildParams params = settings.chart;
    if (fullRebuild) {
        cache.records.clear();
        cache.latticeCells.clear();
        cache.rejectedCandidates = 0;
    }
    std::unordered_set<uint64_t> fixedSet;
    if (!fullRebuild) {
        for (const auto& entry : cache.records) {
            const ChartRecord& rec = entry.second;
            const float dist = pointBoxDistance(rec.origin, dirtyMin, dirtyMax);
            if (dist <= rec.validityRadius + spacing * 0.5f) continue;
            fixedSet.insert(entry.first);
        }
        for (auto it = cache.records.begin(); it != cache.records.end();) {
            if (fixedSet.find(it->first) == fixedSet.end())
                it = cache.records.erase(it);
            else
                ++it;
        }
    }
    std::vector<uint64_t> fixedKeys(fixedSet.begin(), fixedSet.end());

    BuildRegion scan = workRegion;
    if (!fullRebuild) {
        scan.valid = true;
        scan.min = glm::max(workRegion.min, dirtyMin - glm::vec3(spacing * 0.75f));
        scan.max = glm::min(workRegion.max, dirtyMax + glm::vec3(spacing * 0.75f));
        if (scan.min.x > scan.max.x || scan.min.y > scan.max.y ||
            scan.min.z > scan.max.z)
            scan.valid = false;
    }
    struct ChartCandidate {
        uint64_t key = 0;
        glm::ivec3 cell{0};
        glm::vec3 pos{0.0f};
        glm::vec3 normal{0.0f};
    };
    std::vector<ChartCandidate> chartCandidates;
    constexpr size_t kChartCandidateLimit = 8192;
    if (scan.valid) {
        forCellsInRegion(scan, spacing, [&](const glm::ivec3& cell,
                                             const glm::vec3& lattice) {
            const uint64_t key = cellKey(cell);
            if (cache.records.find(key) != cache.records.end()) return;
            if (chartCandidates.size() >= kChartCandidateLimit) {
                ++cache.rejectedCandidates;
                return;
            }
            glm::vec3 pos(0.0f), normal(0.0f);
            if (!projectLatticePoint(sdf, lattice, spacing, pos, normal)) {
                ++cache.rejectedCandidates;
                return;
            }
            if (!pointInBox(pos, workRegion.min, workRegion.max,
                            spacing * 0.5f)) {
                ++cache.rejectedCandidates;
                return;
            }
            chartCandidates.push_back(ChartCandidate{key, cell, pos, normal});
        });
    }
    // Project candidate origins cheaply first, then build charts nearest the
    // camera first so the bounded 1024-chart cache covers the visible working
    // set deterministically instead of an x/y/z scan-order prefix.
    std::sort(chartCandidates.begin(), chartCandidates.end(),
              [&](const ChartCandidate& a, const ChartCandidate& b) {
                  const float da = gridDistanceToCamera(a.pos, settings.cameraPos);
                  const float db = gridDistanceToCamera(b.pos, settings.cameraPos);
                  if (da != db) return da < db;
                  return a.key < b.key;
              });
    for (const ChartCandidate& candidate : chartCandidates) {
        if (cache.records.size() >= kMaxCharts) {
            ++cache.rejectedCandidates;
            continue;
        }
        bool duplicate = false;
        for (const auto& entry : cache.records) {
            if (glm::length(entry.second.origin - candidate.pos) <
                spacing * 0.30f) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            ++cache.rejectedCandidates;
            continue;
        }
        ChartRecord chart;
        if (!buildChart(sdf, candidate.pos, candidate.normal, params, chart)) {
            ++cache.rejectedCandidates;
            continue;
        }
        chart.cell = candidate.cell;
        cache.records.emplace(candidate.key, std::move(chart));
    }
    pruneCharts(cache, settings.cameraPos);
    cache.acceptedCandidates = cache.records.size();
    // Fixed charts were collected before pruning; drop keys that were pruned.
    fixedKeys.erase(std::remove_if(fixedKeys.begin(), fixedKeys.end(),
                                   [&](uint64_t k) {
                                       return cache.records.find(k) ==
                                              cache.records.end();
                                   }),
                    fixedKeys.end());
    solveChartAlignment(cache, fixedKeys, settings);
    cache.revision = revision;
}

namespace {

template <typename Map>
void computeGridExtents(const std::vector<glm::vec3>& positions,
                        float preferredCell, glm::vec3& outMin,
                        float& outCellSize, glm::uvec3& outDim) {
    outMin = glm::vec3(0.0f);
    outCellSize = std::max(preferredCell, 0.25f);
    outDim = glm::uvec3(0u);
    if (positions.empty()) return;
    glm::vec3 mn = positions.front();
    glm::vec3 mx = positions.front();
    for (const auto& p : positions) {
        mn = glm::min(mn, p);
        mx = glm::max(mx, p);
    }
    for (int attempt = 0; attempt < 24; ++attempt) {
        const glm::vec3 gridMin = mn - glm::vec3(outCellSize);
        glm::uvec3 dim;
        dim.x = static_cast<uint32_t>(
            std::floor((mx.x - gridMin.x) / outCellSize)) + 1u;
        dim.y = static_cast<uint32_t>(
            std::floor((mx.y - gridMin.y) / outCellSize)) + 1u;
        dim.z = static_cast<uint32_t>(
            std::floor((mx.z - gridMin.z) / outCellSize)) + 1u;
        dim.x = std::max(dim.x, 1u);
        dim.y = std::max(dim.y, 1u);
        dim.z = std::max(dim.z, 1u);
        const uint64_t total = uint64_t(dim.x) * uint64_t(dim.y) * uint64_t(dim.z);
        if (total <= kMaxGridCells && dim.x <= 192u && dim.y <= 192u &&
            dim.z <= 192u) {
            outMin = gridMin;
            outDim = dim;
            return;
        }
        outCellSize *= 1.5f;
    }
    outDim = glm::uvec3(1u, 1u, 1u);
    outMin = mn;
}

uint32_t gridCellIndex(const glm::vec3& p, const glm::vec3& gridMin,
                       float cellSize, const glm::uvec3& dim) {
    const int x = std::clamp(
        static_cast<int>(std::floor((p.x - gridMin.x) / cellSize)), 0,
        static_cast<int>(dim.x) - 1);
    const int y = std::clamp(
        static_cast<int>(std::floor((p.y - gridMin.y) / cellSize)), 0,
        static_cast<int>(dim.y) - 1);
    const int z = std::clamp(
        static_cast<int>(std::floor((p.z - gridMin.z) / cellSize)), 0,
        static_cast<int>(dim.z) - 1);
    return static_cast<uint32_t>(x) +
           dim.x * (static_cast<uint32_t>(y) + dim.y * static_cast<uint32_t>(z));
}

}  // namespace

void packSeedMapping(const SeedCacheData& cache,
                     const MappingBuildSettings& settings,
                     GpuMappingTable& out) {
    out = GpuMappingTable{};
    out.maxConnections = static_cast<uint32_t>(
        std::clamp(settings.seedMaxConnections, 1, int(kMaxSeedConnections)));
    if (cache.records.empty()) return;
    std::vector<const SeedRecord*> records;
    records.reserve(cache.records.size());
    for (const auto& entry : cache.records)
        if (entry.second.valid) records.push_back(&entry.second);
    if (records.empty()) return;
    const size_t count = std::min(records.size(), size_t(kMaxSeeds));
    records.resize(count);
    std::unordered_map<uint64_t, int> keyToIndex;
    for (size_t i = 0; i < count; ++i)
        keyToIndex[cellKey(records[i]->cell)] = static_cast<int>(i);

    out.seedCount = static_cast<uint32_t>(count);
    out.seedDataWordOffset = 0;
    out.dataWords.resize(count * kSeedWords, glm::vec4(0.0f));

    std::vector<glm::vec3> positions;
    positions.reserve(count);
    for (const SeedRecord* rec : records) positions.push_back(rec->pos);
    glm::vec3 gridMin(0.0f);
    float cellSize = 1.0f;
    glm::uvec3 dim(0u);
    computeGridExtents<decltype(cache.records)>(
        positions, std::max(settings.seedMaxPatchRadius, settings.seedSpacing),
        gridMin, cellSize, dim);
    out.seedGridMin = gridMin;
    out.seedGridCellSize = cellSize;
    out.seedGridDim = glm::uvec4(0u, dim.x, dim.y, dim.z);
    const size_t gridCount = size_t(dim.x) * size_t(dim.y) * size_t(dim.z);
    out.gridWords.assign(gridCount, kEmptyGridSlot);

    for (size_t i = 0; i < count; ++i) {
        const SeedRecord& rec = *records[i];
        const size_t base = i * kSeedWords;
        out.dataWords[base + 0] = glm::vec4(rec.pos, rec.maxWalk);
        out.dataWords[base + 1] = glm::vec4(rec.e1, 1.0f);
        const float next = -1.0f;
        out.dataWords[base + 2] = glm::vec4(rec.offset.x, rec.offset.y, next, 0.0f);
        for (int slot = 0; slot < int(kMaxSeedConnections); ++slot) {
            glm::vec4 word(-1.0f, 0.0f, 0.0f, 0.0f);
            if (slot < static_cast<int>(rec.neighbors.size()) &&
                slot < static_cast<int>(out.maxConnections)) {
                auto it = keyToIndex.find(rec.neighbors[slot].key);
                if (it != keyToIndex.end())
                    word = glm::vec4(float(it->second),
                                     rec.neighbors[slot].distance, 0.0f, 0.0f);
            }
            out.dataWords[base + 3 + slot] = word;
        }
    }

    // Spatial grid linked lists: head index stored in grid buffer; next index
    // stored in seed word2.z as float.
    for (size_t i = 0; i < count; ++i) {
        const uint32_t cell = gridCellIndex(records[i]->pos, gridMin, cellSize, dim);
        const uint32_t prev = out.gridWords[cell];
        out.dataWords[i * kSeedWords + 2].z =
            (prev == kEmptyGridSlot) ? -1.0f : float(prev);
        out.gridWords[cell] = static_cast<uint32_t>(i);
    }
}

void packChartMapping(const ChartCacheData& cache,
                      const MappingBuildSettings& settings,
                      GpuMappingTable& out) {
    out = GpuMappingTable{};
    (void)settings;
    std::vector<const ChartRecord*> records;
    records.reserve(cache.records.size());
    for (const auto& entry : cache.records)
        if (entry.second.valid && entry.second.radialSegments > 0 &&
            !entry.second.data.empty())
            records.push_back(&entry.second);
    if (records.empty()) return;
    if (records.size() > kMaxCharts) records.resize(kMaxCharts);
    const size_t count = records.size();
    out.chartCount = static_cast<uint32_t>(count);
    const size_t headerWords = count * kChartHeaderWords;
    out.dataWords.assign(headerWords, glm::vec4(0.0f));

    std::vector<glm::vec3> origins;
    origins.reserve(count);
    for (const ChartRecord* rec : records) origins.push_back(rec->origin);
    glm::vec3 gridMin(0.0f);
    float cellSize = 1.0f;
    glm::uvec3 dim(0u);
    computeGridExtents<decltype(cache.records)>(
        origins, std::max(settings.chart.maxRadius, 1.0f), gridMin, cellSize,
        dim);
    out.chartGridMin = gridMin;
    out.chartGridCellSize = cellSize;
    out.chartGridDim = glm::uvec4(0u, dim.x, dim.y, dim.z);
    const size_t gridCount = size_t(dim.x) * size_t(dim.y) * size_t(dim.z);
    out.gridWords.assign(gridCount, kEmptyGridSlot);

    for (size_t i = 0; i < count; ++i) {
        const ChartRecord& rec = *records[i];
        const size_t dataOffset = out.dataWords.size();
        out.dataWords.insert(out.dataWords.end(), rec.data.begin(), rec.data.end());
        const size_t base = i * kChartHeaderWords;
        out.dataWords[base + 0] = glm::vec4(rec.origin, rec.validityRadius);
        out.dataWords[base + 1] = glm::vec4(rec.normal, rec.radialStep);
        out.dataWords[base + 2] = glm::vec4(rec.e1, float(dataOffset));
        out.dataWords[base + 3] =
            glm::vec4(rec.uvCos, rec.uvSin, rec.uvOffset.x, rec.uvOffset.y);
        out.dataWords[base + 4] =
            glm::vec4(float(rec.radialCount), float(rec.radialSegments),
                      rec.maxRadius, -1.0f);
    }
    out.chartHeaderWordOffset = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t cell =
            gridCellIndex(records[i]->origin, gridMin, cellSize, dim);
        const uint32_t prev = out.gridWords[cell];
        out.dataWords[i * kChartHeaderWords + 4].w =
            (prev == kEmptyGridSlot) ? -1.0f : float(prev);
        out.gridWords[cell] = static_cast<uint32_t>(i);
    }
}

void combineGpuMappingTables(const GpuMappingTable& seed,
                             const GpuMappingTable& chart,
                             GpuMappingTable& out) {
    out = GpuMappingTable{};
    // Seed records and grid are packed at offset 0 by packSeedMapping.
    out.seedCount = seed.seedCount;
    out.seedGridMin = seed.seedGridMin;
    out.seedGridCellSize = seed.seedGridCellSize;
    out.seedGridDim = seed.seedGridDim;
    out.seedGridDim.x = 0u;
    out.seedDataWordOffset = 0u;
    out.maxConnections = seed.maxConnections;
    out.dataWords = seed.dataWords;
    out.gridWords = seed.gridWords;

    const uint32_t chartDataBase =
        static_cast<uint32_t>(out.dataWords.size());
    const uint32_t chartGridBase =
        static_cast<uint32_t>(out.gridWords.size());
    out.dataWords.insert(out.dataWords.end(), chart.dataWords.begin(),
                         chart.dataWords.end());
    out.gridWords.insert(out.gridWords.end(), chart.gridWords.begin(),
                         chart.gridWords.end());

    out.chartCount = chart.chartCount;
    out.chartGridMin = chart.chartGridMin;
    out.chartGridCellSize = chart.chartGridCellSize;
    out.chartGridDim = chart.chartGridDim;
    out.chartGridDim.x = chartGridBase;
    out.chartHeaderWordOffset = chartDataBase;

    // Header word 2.w stores the absolute cell offset inside the chart table;
    // rebase it to the combined dataWords array.
    for (uint32_t i = 0; i < chart.chartCount; ++i) {
        const size_t headerBase =
            size_t(chartDataBase) + size_t(i) * kChartHeaderWords;
        if (headerBase + 2u >= out.dataWords.size()) break;
        glm::vec4& header2 = out.dataWords[headerBase + 2u];
        if (header2.w >= 0.0f) header2.w += float(chartDataBase);
    }
}

}  // namespace surface_mapping::detail
