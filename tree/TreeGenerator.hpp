#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <random>
#include <vector>

#include <stb/stb_perlin.h>

#include "AttractorField.hpp"
#include "TreeParameters.hpp"
#include "TreeNode.hpp"

namespace tree {

// One foliage volume attached to a branch segment. The axes are unit vectors
// in the generator's normalized space; halfX/halfY/halfZ are half extents.
struct FoliageCluster {
    glm::vec3 center{0.0f};
    glm::vec3 axisX{1.0f, 0.0f, 0.0f}; // along the branch
    glm::vec3 axisY{0.0f, 1.0f, 0.0f}; // across the leaf
    glm::vec3 axisZ{0.0f, 0.0f, 1.0f}; // leaf normal
    float     halfX = 0.1f;
    float     halfY = 0.06f;
    float     halfZ = 0.03f;
    float     tint = 0.5f; // 0..1 primary→secondary color blend
};

// Space-colonization generator (Runions et al. flavour).
//
// The tree starts as a short pre-grown trunk so the first attractors are
// reachable, then every node that still owns attractors grows one segment per
// iteration toward their average direction. Attractors die when a new node
// reaches their kill radius, which leaves neighbouring regions to other nodes
// and produces the branching crown.
//
// Nodes never move, so each attractor can cache its nearest node: only the
// nodes created by the previous iteration can become closer. That turns the
// association step into O(attractors × newNodes) instead of the naive
// O(attractors × nodes × iterations).
class TreeGenerator {
public:
    struct Stats {
        int nodes = 0;
        int segments = 0;
        int attractors = 0;
        int aliveAttractors = 0;
        int iterations = 0;
        int maxDepth = 0;
        int foliageClusters = 0;
        bool capped = false;
    };

    std::vector<TreeNode>       nodes;
    std::vector<FoliageCluster> foliage;
    AttractorField              field;
    TreeParameters              params;

    Stats generate() {
        nodes.clear();
        foliage.clear();
        childCount_.clear();
        if (field.points.empty()) {
            field.populate(params, static_cast<unsigned>(params.seed));
        }

        buildTrunk();
        cacheInitialNearest();

        int iterations = 0;
        bool capped = false;
        while (iterations < params.maxIterations) {
            if (nodes.size() >= static_cast<size_t>(params.maxNodes)) {
                capped = true;
                break;
            }
            if (!iterate()) break;
            ++iterations;
            if (field.aliveCount() == 0) break;
        }

        assignBranchOrders();
        assignRadii();
        placeFoliage();

        Stats stats;
        stats.nodes = static_cast<int>(nodes.size());
        stats.segments = std::max(0, stats.nodes - 1);
        stats.attractors = static_cast<int>(field.size());
        stats.aliveAttractors = static_cast<int>(field.aliveCount());
        stats.iterations = iterations;
        stats.foliageClusters = static_cast<int>(foliage.size());
        stats.capped = capped;
        for (const TreeNode& n : nodes) stats.maxDepth = std::max(stats.maxDepth, n.depth);
        return stats;
    }

private:
    // Straight-ish trunk from the root to just inside the crown. Without it
    // the root is farther from the crown than the influence radius and the
    // colonization would never start.
    void buildTrunk() {
        const float trunkHeight = std::max(
            params.segmentLength,
            params.crownCenterY - params.crownRadiusY * 0.9f);
        const int steps = std::max(
            1, static_cast<int>(std::ceil(trunkHeight / params.segmentLength)));

        nodes.push_back(TreeNode(glm::vec3(0.0f), params.rootRadius, -1, 0, 0));
        childCount_.push_back(0);

        const float phase = static_cast<float>(params.seed) * 0.017f;
        glm::vec3 pos(0.0f);
        for (int i = 1; i <= steps; ++i) {
            // A slight lean that alternates with height keeps the trunk from
            // reading as a perfect cylinder while staying deterministic.
            const float wobbleX = 0.10f * std::sin(static_cast<float>(i) * 0.55f + phase);
            const float wobbleZ = 0.10f * std::cos(static_cast<float>(i) * 0.43f + phase * 1.7f);
            const glm::vec3 dir = glm::normalize(glm::vec3(wobbleX, 1.0f, wobbleZ));
            pos += dir * params.segmentLength;
            const int parent = static_cast<int>(nodes.size()) - 1;
            nodes.push_back(TreeNode(pos, params.rootRadius, parent, i, 0));
            ++childCount_[static_cast<size_t>(parent)];
            childCount_.push_back(0);
        }
    }

    void cacheInitialNearest() {
        for (Attractor& a : field.points) {
            float best = std::numeric_limits<float>::max();
            int bestIndex = 0;
            for (size_t i = 0; i < nodes.size(); ++i) {
                const glm::vec3 d = a.position - nodes[i].position;
                const float d2 = glm::dot(d, d);
                if (d2 < best) {
                    best = d2;
                    bestIndex = static_cast<int>(i);
                }
            }
            a.nearest = bestIndex;
        }
    }

    bool iterate() {
        const size_t oldCount = nodes.size();
        if (oldCount == 0 || field.aliveCount() == 0) return false;

        directions_.assign(oldCount, glm::vec3(0.0f));
        counts_.assign(oldCount, 0);

        const float influence2 = params.influenceRadius * params.influenceRadius;
        for (const Attractor& a : field.points) {
            if (!a.alive) continue;
            if (a.nearest < 0 || static_cast<size_t>(a.nearest) >= oldCount) continue;
            const glm::vec3 d = a.position - nodes[static_cast<size_t>(a.nearest)].position;
            const float d2 = glm::dot(d, d);
            if (d2 <= influence2) {
                if (d2 > 1e-12f) {
                    directions_[static_cast<size_t>(a.nearest)] += d / std::sqrt(d2);
                }
                ++counts_[static_cast<size_t>(a.nearest)];
            }
        }

        newNodes_.clear();
        for (size_t i = 0; i < oldCount; ++i) {
            if (counts_[i] == 0) continue;
            const float len2 = glm::dot(directions_[i], directions_[i]);
            if (len2 <= 1e-12f) continue;
            glm::vec3 dir = directions_[i] / std::sqrt(len2);
            // A touch of upward bias keeps low, sideways branches from
            // drooping below the trunk once the crown pulls them outward.
            dir = glm::normalize(dir + glm::vec3(0.0f, params.upwardBias, 0.0f));
            const glm::vec3 pos = nodes[i].position + dir * params.segmentLength;
            const int index = static_cast<int>(nodes.size());
            nodes.push_back(TreeNode(pos, params.rootRadius,
                                     static_cast<int>(i), nodes[i].depth + 1, 0));
            ++childCount_[i];
            childCount_.push_back(0);
            newNodes_.push_back(index);
        }
        if (newNodes_.empty()) return false;

        updateNearest();
        killAttractors();
        return true;
    }

    void updateNearest() {
        for (Attractor& a : field.points) {
            if (!a.alive) continue;
            if (a.nearest < 0) {
                a.nearest = newNodes_.front();
                continue;
            }
            const glm::vec3 current = a.position - nodes[static_cast<size_t>(a.nearest)].position;
            float best = glm::dot(current, current);
            for (int index : newNodes_) {
                const glm::vec3 d = a.position - nodes[static_cast<size_t>(index)].position;
                const float d2 = glm::dot(d, d);
                if (d2 < best) {
                    best = d2;
                    a.nearest = index;
                }
            }
        }
    }

    // Kill attractors within the kill radius of the grown *segment*, not just
    // its endpoint. A node that overshoots an attractor can otherwise bounce
    // back and forth around it forever (the endpoint never gets close enough
    // while the segment keeps crossing the point).
    void killAttractors() {
        for (Attractor& a : field.points) {
            if (!a.alive) continue;
            for (int index : newNodes_) {
                const TreeNode& child = nodes[static_cast<size_t>(index)];
                const TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
                if (distanceToSegment(a.position, parent.position, child.position) <=
                    params.killRadius) {
                    a.alive = false;
                    break;
                }
            }
        }
    }

    static float distanceToSegment(const glm::vec3& p, const glm::vec3& a,
                                   const glm::vec3& b) {
        const glm::vec3 ab = b - a;
        const float len2 = glm::dot(ab, ab);
        if (len2 <= 1e-12f) return glm::length(p - a);
        const float t = glm::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f);
        return glm::length(p - (a + ab * t));
    }

    // Branch order counts the forks along the path from the root: all
    // children of a forking node advance one order. Recomputed after growth
    // because the first child of a node is created before we know whether the
    // node will fork later.
    void assignBranchOrders() {
        if (nodes.empty()) return;
        nodes[0].branchOrder = 0;
        for (size_t i = 1; i < nodes.size(); ++i) {
            const int parent = nodes[i].parent;
            if (parent < 0) continue;
            nodes[i].branchOrder = nodes[static_cast<size_t>(parent)].branchOrder +
                (childCount_[static_cast<size_t>(parent)] > 1 ? 1 : 0);
        }
    }

    void assignRadii() {
        if (nodes.empty()) return;
        const float minR = std::max(params.minRadius, 1e-4f);
        const float rootR = std::max(params.rootRadius, minR);
        int maxDepth = 0;
        for (const TreeNode& n : nodes) maxDepth = std::max(maxDepth, n.depth);

        switch (params.taperFunction) {
            case TaperFunction::PipeModel:
            case TaperFunction::DaVinci: {
                // Pipe model: parent radius = (Σ child^k)^(1/k). Leaves get
                // the minimum radius, then the whole tree is rescaled so the
                // root matches rootRadius.
                const float k = params.taperFunction == TaperFunction::DaVinci
                                    ? 2.5f
                                    : std::max(params.pipeExponent, 1.01f);
                std::vector<float> sum(nodes.size(), 0.0f);
                std::vector<char> hasChild(nodes.size(), 0);
                for (size_t i = nodes.size(); i-- > 0;) {
                    TreeNode& n = nodes[i];
                    n.radius = hasChild[i] ? std::pow(sum[i], 1.0f / k)
                                           : std::max(minR, rootR * 0.12f);
                    if (n.parent >= 0) {
                        sum[static_cast<size_t>(n.parent)] +=
                            std::pow(std::max(n.radius, 0.0f), k);
                        hasChild[static_cast<size_t>(n.parent)] = 1;
                    }
                }
                const float scale = rootR / std::max(nodes[0].radius, 1e-5f);
                for (TreeNode& n : nodes) {
                    n.radius = std::max(minR, n.radius * scale);
                }
                break;
            }
            case TaperFunction::Exponential:
                for (TreeNode& n : nodes) {
                    n.radius = std::max(
                        minR, rootR * std::pow(std::max(params.taper, 0.001f),
                                               static_cast<float>(n.depth)));
                }
                break;
            case TaperFunction::Linear:
                for (TreeNode& n : nodes) {
                    const float factor = std::max(
                        0.0f, 1.0f - params.taperRate * static_cast<float>(n.depth));
                    n.radius = std::max(minR, rootR * factor);
                }
                break;
            case TaperFunction::Inverse:
                for (TreeNode& n : nodes) {
                    n.radius = std::max(
                        minR, rootR / (1.0f + params.taperRate *
                                                 static_cast<float>(n.depth)));
                }
                break;
            case TaperFunction::Sigmoid: {
                const float depthSpan = std::max(1.0f, static_cast<float>(maxDepth));
                for (TreeNode& n : nodes) {
                    // Smoothstep from the full root radius at depth 0 to the
                    // minimum at the deepest tips. taperRate shifts the knee
                    // toward the root (faster falloff) or the tips.
                    const float t = glm::clamp(
                        (static_cast<float>(n.depth) / depthSpan) *
                            (1.0f + params.taperRate * 2.0f), 0.0f, 1.0f);
                    const float s = t * t * (3.0f - 2.0f * t);
                    n.radius = rootR + (minR - rootR) * s;
                }
                break;
            }
            case TaperFunction::DiscretePerOrder:
                for (TreeNode& n : nodes) {
                    n.radius = std::max(
                        minR, rootR * std::pow(std::max(params.taper, 0.001f),
                                               static_cast<float>(n.branchOrder)));
                }
                break;
            default:
                for (TreeNode& n : nodes) n.radius = rootR;
                break;
        }
    }

    // Place foliage volumes on the outer branches. Candidates are ranked by a
    // depth/order/thickness weight, so the cluster budget spreads over the fine
    // outer twigs instead of following the growth order (which would fill the
    // first few limbs and stop). Placement is deterministic for a given seed.
    void placeFoliage() {
        const FoliageParameters& f = params.foliage;
        if (!f.enabled || f.maxClusters <= 0 || f.density <= 0.0f ||
            nodes.size() < 2) {
            return;
        }

        int maxDepth = 0;
        int maxOrder = 0;
        for (const TreeNode& n : nodes) {
            maxDepth = std::max(maxDepth, n.depth);
            maxOrder = std::max(maxOrder, n.branchOrder);
        }
        const float minDepth = glm::clamp(f.minDepthFraction, 0.0f, 1.0f) *
                               static_cast<float>(maxDepth);
        const float rootRadius = std::max(params.rootRadius, 1e-4f);
        const float minRadius = std::max(params.minRadius, 1e-5f);
        const float radiusSpan = std::max(rootRadius - minRadius, 1e-5f);

        std::mt19937 rng(static_cast<unsigned>(f.seed) * 747796405u ^
                         static_cast<unsigned>(params.seed));
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);

        struct Candidate {
            size_t node = 0;
            float  key = 0.0f;
        };

        // Collect first: the weighted key (Efraimidis-Spirakis sampling)
        // gives a stable random permutation in which peripheral twigs sort
        // first, without ever consuming the cluster budget in node order.
        std::vector<Candidate> candidates;
        candidates.reserve(nodes.size());
        for (size_t i = 1; i < nodes.size(); ++i) {
            const TreeNode& child = nodes[i];
            if (child.parent < 0) continue;
            if (static_cast<float>(child.depth) < minDepth) continue;
            if (child.branchOrder < f.minBranchOrder) continue;

            const TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
            const glm::vec3 dir = child.position - parent.position;
            if (glm::dot(dir, dir) <= 1e-10f) continue;

            // Even when branch order 0 is explicitly allowed, keep foliage off
            // the thickest part of the trunk. Later order-0 leader segments are
            // fine; this only rejects near-root radii.
            const float radiusT = glm::clamp(
                (child.radius - minRadius) / radiusSpan, 0.0f, 1.0f);
            if (f.minBranchOrder == 0 && child.branchOrder == 0 &&
                radiusT > 0.65f) {
                continue;
            }

            // Cheap surface pre-filter: the exact test runs again around the
            // final cluster centre (the outward offset moves it slightly).
            if (f.surfaceOnly) {
                const glm::vec3 mid = parent.position + dir * 0.5f;
                if (crownSurfaceMetric(mid) < f.surfaceThreshold - 0.08f) {
                    continue;
                }
            }

            float depthT = maxDepth > 0
                               ? static_cast<float>(child.depth) /
                                     static_cast<float>(maxDepth)
                               : 1.0f;
            depthT = glm::clamp(depthT, 0.0f, 1.0f);
            const float orderT = maxOrder > 0
                                     ? static_cast<float>(child.branchOrder) /
                                           static_cast<float>(maxOrder)
                                     : 1.0f;
            const float thin = 1.0f - radiusT;
            const float weight = (0.45f + 0.55f * depthT) *
                                 (0.60f + 0.40f * thin) *
                                 (0.80f + 0.20f * orderT);
            const float u = std::max(unit(rng), 1e-6f);
            const float key = std::pow(u, 1.0f / std::max(weight, 1e-3f));
            candidates.push_back({i, key});
        }
        if (candidates.empty()) return;

        std::sort(candidates.begin(), candidates.end(),
                  [](const Candidate& a, const Candidate& b) {
                      if (a.key != b.key) return a.key > b.key;
                      return a.node < b.node;
                  });

        const int target = std::min(
            f.maxClusters,
            std::max(1, static_cast<int>(std::lround(
                            f.density * static_cast<float>(candidates.size())))));
        const float spacing = f.size * 0.5f;
        const float spacing2 = spacing * spacing;
        std::vector<glm::vec3> accepted;
        accepted.reserve(static_cast<size_t>(target));

        for (const Candidate& candidate : candidates) {
            if (static_cast<int>(foliage.size()) >= target) break;

            const TreeNode& child = nodes[candidate.node];
            const TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
            const glm::vec3 dir = child.position - parent.position;
            const float len2 = glm::dot(dir, dir);
            if (len2 <= 1e-10f) continue;
            const glm::vec3 axisX = dir / std::sqrt(len2);

            const float t = 0.15f + 0.8f * unit(rng);
            glm::vec3 center = parent.position + dir * t;

            // Face the cluster away from the crown centre: this keeps the
            // normal on the outside of the canopy in fan/umbrella crowns too,
            // where a purely radial XZ offset would push foliage out of the
            // supporting plane.
            const glm::vec3 outward = crownOutwardDirection(center);
            center += outward * (f.size * f.outwardOffset);

            // Stable frame around the branch. The long axis follows the
            // branch; the leaf face is biased outward with a moderate random
            // spin so the clusters do not look like a regular shell.
            glm::vec3 faceNormal =
                outward - axisX * glm::dot(outward, axisX);
            if (glm::dot(faceNormal, faceNormal) <= 1e-6f) {
                const glm::vec3 reference =
                    std::abs(axisX.y) > 0.9f ? glm::vec3(1, 0, 0)
                                             : glm::vec3(0, 1, 0);
                faceNormal = reference - axisX * glm::dot(reference, axisX);
            }
            faceNormal = glm::normalize(faceNormal);
            const glm::vec3 side0 = glm::normalize(glm::cross(faceNormal, axisX));
            const float spin = (unit(rng) * 2.0f - 1.0f) * 0.65f;
            const glm::vec3 axisY =
                side0 * std::cos(spin) + faceNormal * std::sin(spin);
            const glm::vec3 axisZ = glm::normalize(glm::cross(axisX, axisY));

            center += axisY * ((unit(rng) * 2.0f - 1.0f) * f.size * 0.25f);
            center += axisZ * ((unit(rng) * 2.0f - 1.0f) * f.size * 0.25f);

            if (f.surfaceOnly &&
                crownSurfaceMetric(center) < f.surfaceThreshold) {
                continue;
            }

            bool tooClose = false;
            for (const glm::vec3& other : accepted) {
                if (glm::dot(center - other, center - other) < spacing2) {
                    tooClose = true;
                    break;
                }
            }
            if (tooClose) continue;

            const float scale = f.size *
                (1.0f + (unit(rng) * 2.0f - 1.0f) * f.sizeJitter);

            FoliageCluster cluster;
            cluster.center = center;
            cluster.axisX = axisX;
            cluster.axisY = axisY;
            cluster.axisZ = axisZ;
            cluster.halfX = scale * f.lengthScale;
            cluster.halfY = scale * f.widthScale;
            cluster.halfZ = std::max(scale * f.thickness, params.minRadius * 0.5f);
            const float n = stb_perlin_noise3(
                center.x * f.colorNoiseFrequency,
                center.y * f.colorNoiseFrequency,
                center.z * f.colorNoiseFrequency, 0, 0, 0);
            cluster.tint = glm::clamp(0.5f + 0.5f * n, 0.0f, 1.0f);
            accepted.push_back(center);
            foliage.push_back(cluster);
        }
    }

    // Outward normal of the crown envelope at p, used to offset and orient the
    // foliage. The ellipsoid gradient is exact for ellipsoid-like crowns and a
    // useful approximation for the profile shapes; the radial XZ/up fallbacks
    // keep it finite at the crown centre.
    glm::vec3 crownOutwardDirection(const glm::vec3& p) const {
        const glm::vec3 d =
            p - glm::vec3(0.0f, params.crownCenterY, 0.0f);
        const float rxz = std::max(params.crownRadiusXZ, 1e-4f);
        const float ry = std::max(params.crownRadiusY, 1e-4f);
        const float rz = std::max(
            rxz * glm::clamp(params.crownFlattenZ, 0.02f, 1.0f), 1e-4f);
        glm::vec3 n(d.x / (rxz * rxz), d.y / (ry * ry), d.z / (rz * rz));
        float len2 = glm::dot(n, n);
        if (len2 <= 1e-8f) {
            n = glm::vec3(p.x, 0.0f, p.z);
            len2 = glm::dot(n, n);
        }
        if (len2 <= 1e-8f) return glm::vec3(0.0f, 1.0f, 0.0f);
        return n / std::sqrt(len2);
    }

    // Cheap 0..1 proximity to the crown envelope, used by the "surface only"
    // foliage option. Mirrors AttractorField's envelope metric.
    float crownSurfaceMetric(const glm::vec3& p) const {
        const glm::vec3 d = p - glm::vec3(0.0f, params.crownCenterY, 0.0f);
        const float rxz = std::max(params.crownRadiusXZ, 1e-4f);
        const float ry = std::max(params.crownRadiusY, 1e-4f);
        const float fz = std::max(params.crownFlattenZ, 0.02f);
        const float t = glm::clamp((d.y + ry) / (2.0f * ry), 0.0f, 1.0f);
        const float lateral = AttractorField::lateralFactor(params.crownShape, t);
        const float maxR = rxz * std::max(lateral, 1e-4f);
        const float dz = d.z / fz;
        return std::max(std::sqrt(d.x * d.x + dz * dz) / maxR,
                        std::abs(d.y) / ry);
    }

    std::vector<glm::vec3> directions_;
    std::vector<int>       counts_;
    std::vector<int>       newNodes_;
    std::vector<int>       childCount_;
};

} // namespace tree
