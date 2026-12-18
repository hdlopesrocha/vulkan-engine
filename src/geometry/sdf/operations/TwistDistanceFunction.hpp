#pragma once

#include <glm/glm.hpp>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/core/math/geometry/Transformation.hpp"

// Twist deformation around an arbitrary local axis through the wrapped
// primitive's center. The axis defaults to local Y and is normalized at
// construction; a near-zero direction falls back to local Y. The query point is
// rotated by `twistRate * axial` around the axis before the base field is
// evaluated; the returned distance is divided by a conservative Lipschitz factor
// so the geometry remains safe for sphere tracing / octree refinement.
class TwistDistanceFunction : public SignedDistanceFunction {
public:
    TwistDistanceFunction(const SignedDistanceFunction &function, float twistRate,
                          const Transformation &model, float bias,
                          const glm::vec3 &axis = glm::vec3(0.0f, 1.0f, 0.0f));
    ~TwistDistanceFunction() override = default;

    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;
    ContainmentType check(const BoundingCube &cube) const override;
    bool isContained(const BoundingCube &cube) const override;
    glm::vec3 getCenter() const override { return m_center; }
    glm::vec3 getAxis() const { return m_axis; }

private:
    const SignedDistanceFunction &m_function;
    float m_twistRate = 0.0f;
    glm::vec3 m_axis;
};

