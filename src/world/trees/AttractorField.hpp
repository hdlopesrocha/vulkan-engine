#pragma once

#include <cstddef>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/trees/Attractor.hpp"
#include "src/world/trees/AttractorDistribution.hpp"
#include "src/world/trees/AttractorDistributionParameters.hpp"
#include "src/world/trees/CrownShape.hpp"
#include "src/world/trees/TreeParameters.hpp"

namespace tree {

// Point cloud that steers tree growth. Points live in the generator's
// normalized space, with the root at the origin and +Y up.
//
// The original Volume/Shell path is preserved for legacy parameters; the
// extended population pipeline composes a modular base distribution,
// deterministic position displacement, composable masks and an independent
// density acceptance stage with optional average-density normalization.
class AttractorField {
public:
    struct Stats {
        int requested = 0;
        int candidates = 0;
        int accepted = 0;
        int rejectedByMask = 0;
        int rejectedByDensity = 0;
        int rejectedBySeparation = 0;
        int clusters = 0;
        float densityMean = 0.0f;
    };

    std::vector<Attractor> points;
    Stats lastStats;

    void clear() {
        points.clear();
        lastStats = Stats{};
    }

    // Fill the crown described by `params`. `seed` selects the deterministic
    // placement stream; noise fields have their own explicit seeds.
    void populate(const TreeParameters& params, unsigned seed = 42u);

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
    static float lateralFactor(CrownShape shape, float t);

    // Shared crown geometry helpers used by sampling, foliage placement and
    // the generator. They preserve the legacy formula when asymmetry and
    // envelope variation are zero.
    static glm::vec3 crownCenter(const TreeParameters& params);
    static float crownSurfaceMetric(const TreeParameters& params,
                                    const glm::vec3& p);
    static glm::vec3 crownOutwardDirection(const TreeParameters& params,
                                           const glm::vec3& p);
};

} // namespace tree
