#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#include "Attractor.hpp"
#include "AttractorDistribution.hpp"
#include "CrownShape.hpp"
#include "TreeParameters.hpp"

namespace tree {

// Point cloud that steers the space-colonization growth. Points live in the
// generator's normalized space, with the root at the origin and +Y up.
class AttractorField {
public:
    std::vector<Attractor> points;

    void clear() { points.clear(); }

    // Fill the crown described by `params`: the envelope shape (ellipsoid,
    // cylinder, cone, fan, ...) and the density distribution (volume or a
    // shell near the envelope). Every accepted sample is kept.
    void populate(const TreeParameters& params, unsigned seed = 42u) {
        points.clear();
        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);

        const int target = std::max(1, params.attractorCount);
        points.reserve(static_cast<size_t>(target));

        const glm::vec3 center(0.0f, params.crownCenterY, 0.0f);
        const float rxz = std::max(params.crownRadiusXZ, 1e-3f);
        const float ry = std::max(params.crownRadiusY, 1e-3f);
        const float flattenZ = std::clamp(params.crownFlattenZ, 0.02f, 1.0f);
        const bool box = params.crownShape == CrownShape::Box;
        const bool shell = params.crownDistribution ==
                           AttractorDistribution::Shell;
        const float shellInner = 1.0f -
            std::clamp(params.crownShellThickness, 0.0f, 0.95f);

        // Rejection sampling in the crown's bounding box: uniform volume
        // density, unlike sampling y and a disk independently (which biases
        // points toward the narrow ends of an ellipsoid).
        int attempts = target * 60;
        while (static_cast<int>(points.size()) < target && attempts-- > 0) {
            const float x = (unit(rng) * 2.0f - 1.0f) * rxz;
            const float y = (unit(rng) * 2.0f - 1.0f) * ry;
            const float z = (unit(rng) * 2.0f - 1.0f) * rxz * flattenZ;
            float metric = 0.0f;

            if (box) {
                metric = std::max({std::abs(x) / rxz, std::abs(y) / ry,
                                   std::abs(z) / (rxz * flattenZ)});
            } else {
                const float t = glm::clamp((y + ry) / (2.0f * ry), 0.0f, 1.0f);
                const float lateral = std::max(
                    lateralFactor(params.crownShape, t), 1e-3f);
                const float xr = x / (rxz * lateral);
                const float zr = z / (rxz * flattenZ * lateral);
                const float radial2 = xr * xr + zr * zr;
                if (radial2 > 1.0f) continue;
                // Envelope proximity: 1 on the lateral surface or the flat
                // top/bottom, 0 at the crown centre.
                metric = std::max(std::sqrt(radial2), std::abs(y) / ry);
            }

            if (shell && metric < shellInner) continue;

            Attractor a;
            a.position = center + glm::vec3(x, y, z);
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

    // Lateral envelope radius at normalized height t in [0,1], as a fraction
    // of the crown's XZ radius. The profiles are the classical tree-crown
    // silhouettes used by the paper's envelope examples.
    static float lateralFactor(CrownShape shape, float t) {
        switch (shape) {
            case CrownShape::Cylinder:
                return 1.0f;
            case CrownShape::Cone:
                return 1.0f - t;
            case CrownShape::InvertedCone:
                return t;
            case CrownShape::Teardrop:
                return std::pow(std::sin(glm::pi<float>() * t), 0.7f);
            case CrownShape::Umbrella:
                return std::pow(std::clamp(t, 0.0f, 1.0f), 0.45f);
            case CrownShape::Ellipsoid:
            case CrownShape::Sphere:
            case CrownShape::Fan:
            default: {
                const float d = 2.0f * t - 1.0f;
                return std::sqrt(std::max(0.0f, 1.0f - d * d));
            }
        }
    }
};

} // namespace tree
