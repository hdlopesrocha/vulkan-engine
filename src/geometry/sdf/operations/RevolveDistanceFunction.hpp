#pragma once

#include <glm/glm.hpp>
#include <memory>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/geometry/sdf/core/SignedDistance2D.hpp"
#include "src/core/math/geometry/Transformation.hpp"

// Revolve a normalized 2D profile 360 degrees around an arbitrary local axis.
//
// The axis is a direction in the primitive's local model space (it rotates with
// model.quaternion) and defaults to local Y. It is normalized at construction;
// a near-zero axis falls back to local Y. Profile coordinates: x = radial
// distance from the axis, y = axial coordinate along it. The wrapper model maps
// them to world units (scale.x = radial profile coordinate, scale.y = axial
// profile coordinate, scale.z is unused for the revolved solid). The profile is
// expected to stay in the x >= 0 half-plane.
class RevolveDistanceFunction : public SignedDistanceFunction {
public:
    RevolveDistanceFunction(std::shared_ptr<const SignedDistance2D> profile,
                            const Transformation &model, float bias,
                            const glm::vec3 &axis = glm::vec3(0.0f, 1.0f, 0.0f));
    ~RevolveDistanceFunction() override = default;

    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;
    ContainmentType check(const BoundingCube &cube) const override;
    bool isContained(const BoundingCube &cube) const override;
    glm::vec3 getCenter() const override { return m_center; }
    glm::vec3 getAxis() const { return m_axis; }

private:
    std::shared_ptr<const SignedDistance2D> m_profile;
    glm::vec3 m_axis;
};

