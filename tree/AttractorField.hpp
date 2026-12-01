#pragma once

#include <glm/glm.hpp>

#include <random>
#include <vector>

#include "TreeNode.hpp"

namespace tree {

// Point cloud that steers the space-colonization growth. Points live in the
// generator's normalized space, with the root at the origin and +Y up.
class AttractorField {
public:
    std::vector<Attractor> points;

    void clear() { points.clear(); }

    // Ellipsoidal crown sampled uniformly by rejection. `count` is a target:
    // every accepted sample is kept, so the vector size matches it.
    void populateCrown(const glm::vec3& crownCenter, float radiusXZ,
                       float radiusY, int count, unsigned seed = 42u) {
        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
        points.clear();
        points.reserve(static_cast<size_t>(count));
        glm::vec3 radii(radiusXZ, radiusY, radiusXZ);
        for (int i = 0; i < count; ++i) {
            glm::vec3 p;
            // Rejection-sample the unit ball, then scale it into the crown
            // ellipsoid. Points below the crown centre are kept: the lower
            // half lets branches leave the trunk sideways instead of all
            // climbing to the top.
            do {
                p = glm::vec3(dist(rng), dist(rng), dist(rng));
            } while (glm::dot(p, p) > 1.0f);
            Attractor a;
            a.position = crownCenter + p * radii;
            a.nearest = 0; // the root is the only node at population time
            a.alive = true;
            points.push_back(a);
        }
    }

    size_t aliveCount() const {
        size_t n = 0;
        for (const Attractor& a : points) {
            if (a.alive) ++n;
        }
        return n;
    }

    size_t size() const { return points.size(); }
};

} // namespace tree
