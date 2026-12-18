#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

// Torus arc ("capped torus") lying in the local XZ plane around the local Y
// axis. The ring centerline is centered on the +X direction and sweeps phi in
// [-sweepAngle/2, +sweepAngle/2] radians measured from +X toward +Z (phi = 0
// points along +X). The tube has radius radius.y around the centerline of
// major radius radius.x; the two arc ends are rounded sweep-sphere caps.
// sweepAngle is clamped to [0, 2*pi]; a sweep of 2*pi is a full torus.
class CappedTorusDistanceFunction : public SignedDistanceFunction {
public:
    glm::vec2 radius;   // x = major radius, y = tube (minor) radius
    float sweepAngle;   // total arc sweep in radians, clamped to [0, 2*pi]
    CappedTorusDistanceFunction(glm::vec2 radius_ = glm::vec2(0.5f, 0.25f),
                                float sweepAngle_ = 3.14159265358979323846f,
                                const Transformation &model = Transformation(),
                                float bias = 0.0f);
    virtual ~CappedTorusDistanceFunction() = default;
    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;
};
