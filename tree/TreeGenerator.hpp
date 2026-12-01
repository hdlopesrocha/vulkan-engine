#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

#include "AttractorField.hpp"
#include "TreeParameters.hpp"
#include "TreeNode.hpp"

namespace tree {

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
        bool capped = false;
    };

    std::vector<TreeNode> nodes;
    AttractorField        field;
    TreeParameters        params;

    Stats generate() {
        nodes.clear();
        if (field.points.empty()) {
            field.populateCrown(
                glm::vec3(0.0f, params.crownCenterY, 0.0f),
                params.crownRadiusXZ, params.crownRadiusY,
                params.attractorCount, static_cast<unsigned>(params.seed));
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

        Stats stats;
        stats.nodes = static_cast<int>(nodes.size());
        stats.segments = std::max(0, stats.nodes - 1);
        stats.attractors = static_cast<int>(field.size());
        stats.aliveAttractors = static_cast<int>(field.aliveCount());
        stats.iterations = iterations;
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

        nodes.push_back(TreeNode(glm::vec3(0.0f), params.rootRadius, -1, 0));

        const float phase = static_cast<float>(params.seed) * 0.017f;
        glm::vec3 pos(0.0f);
        for (int i = 1; i <= steps; ++i) {
            // A slight lean that alternates with height keeps the trunk from
            // reading as a perfect cylinder while staying deterministic.
            const float wobbleX = 0.10f * std::sin(static_cast<float>(i) * 0.55f + phase);
            const float wobbleZ = 0.10f * std::cos(static_cast<float>(i) * 0.43f + phase * 1.7f);
            const glm::vec3 dir = glm::normalize(glm::vec3(wobbleX, 1.0f, wobbleZ));
            pos += dir * params.segmentLength;
            const float radius = std::max(
                params.minRadius,
                params.rootRadius * std::pow(params.taper, static_cast<float>(i)));
            nodes.push_back(TreeNode(pos, radius, static_cast<int>(nodes.size()) - 1, i));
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
            const float radius = std::max(
                params.minRadius, nodes[i].radius * params.taper);
            const int index = static_cast<int>(nodes.size());
            nodes.push_back(TreeNode(pos, radius, static_cast<int>(i), nodes[i].depth + 1));
            newNodes_.push_back(static_cast<int>(index));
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

    std::vector<glm::vec3> directions_;
    std::vector<int>       counts_;
    std::vector<int>       newNodes_;
};

} // namespace tree
