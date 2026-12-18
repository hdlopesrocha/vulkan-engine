#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

// Stadium (racetrack) centerline lying in the local XY plane, swept by a tube
// of radius tubeRadius. The straight centerline segments run along local Y at
// x = +/-bendRadius from y = -halfStraight to y = +halfStraight; semicircular
// caps of radius bendRadius join them, centered at (0, +halfStraight, 0) and
// (0, -halfStraight, 0). The tube extends along local Z by +/-tubeRadius.
class ChainLinkDistanceFunction : public SignedDistanceFunction {
public:
    float halfStraight; // half length of the straight centerline section along local Y
    float bendRadius;   // radius of the semicircular end caps
    float tubeRadius;   // tube minor radius
    ChainLinkDistanceFunction(float halfStraight_ = 0.45f, float bendRadius_ = 0.30f,
                              float tubeRadius_ = 0.12f,
                              const Transformation &model = Transformation(), float bias = 0.0f);
    virtual ~ChainLinkDistanceFunction() = default;
    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;
};
