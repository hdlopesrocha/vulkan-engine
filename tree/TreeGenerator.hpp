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

    // Place foliage volumes on the outer branches. Placement is driven by the
    // tree parameters (depth, density, envelope) and is deterministic for a
    // given seed.
    void placeFoliage() {
        const FoliageParameters& f = params.foliage;
        if (!f.enabled || f.maxClusters <= 0 || nodes.size() < 2) return;

        int maxDepth = 0;
        for (const TreeNode& n : nodes) maxDepth = std::max(maxDepth, n.depth);
        const float minDepth = f.minDepthFraction * static_cast<float>(maxDepth);

        std::mt19937 rng(static_cast<unsigned>(f.seed) * 747796405u ^
                         static_cast<unsigned>(params.seed));
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);

        for (size_t i = 1; i < nodes.size(); ++i) {
            if (static_cast<int>(foliage.size()) >= f.maxClusters) break;
            const TreeNode& child = nodes[i];
            if (child.parent < 0) continue;
            if (static_cast<float>(child.depth) < minDepth) continue;
            if (unit(rng) > f.density) continue;

            const TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
            const glm::vec3 dir = child.position - parent.position;
            const float len2 = glm::dot(dir, dir);
            if (len2 <= 1e-10f) continue;
            const glm::vec3 axisX = dir / std::sqrt(len2);

            const float t = 0.15f + 0.8f * unit(rng);
            glm::vec3 center = parent.position + dir * t;
            if (f.surfaceOnly &&
                crownSurfaceMetric(center) < f.surfaceThreshold) {
                continue;
            }

            // Stable frame around the branch. The leaf's long axis follows
            // the branch; the other two axes are rotated randomly around it.
            const glm::vec3 reference =
                std::abs(axisX.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
            const glm::vec3 side0 = glm::normalize(glm::cross(axisX, reference));
            const glm::vec3 normal0 = glm::normalize(glm::cross(side0, axisX));
            const float spin = unit(rng) * 6.28318530718f;
            const glm::vec3 axisY = side0 * std::cos(spin) + normal0 * std::sin(spin);
            const glm::vec3 axisZ = glm::normalize(glm::cross(axisX, axisY));

            const glm::vec3 radial = glm::vec3(center.x, 0.0f, center.z);
            const float radialLen = glm::length(radial);
            if (radialLen > 1e-5f) {
                center += (radial / radialLen) * (f.size * f.outwardOffset);
            }
            center += axisY * ((unit(rng) * 2.0f - 1.0f) * f.size * 0.25f);
            center += axisZ * ((unit(rng) * 2.0f - 1.0f) * f.size * 0.25f);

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
            foliage.push_back(cluster);
        }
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
