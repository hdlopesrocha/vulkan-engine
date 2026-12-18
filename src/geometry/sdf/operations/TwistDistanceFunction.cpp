#include "src/geometry/sdf/operations/TwistDistanceFunction.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

TwistDistanceFunction::TwistDistanceFunction(const SignedDistanceFunction &function,
                                             float twistRate,
                                             const Transformation &model, float bias,
                                             const glm::vec3 &axis)
    : SignedDistanceFunction(function.getCenter(), model),
      m_function(function),
      m_twistRate(twistRate) {
    // Normalize the local twist axis; a near-zero direction falls back to local
    // Y so the default construction path is preserved.
    const float axisLength = glm::length(axis);
    m_axis = axisLength > 1.0e-6f ? axis / axisLength : glm::vec3(0.0f, 1.0f, 0.0f);

    const BoundingSphere base = function.getBoundingSphere();
    m_sphere = BoundingSphere(base.center, base.radius + std::max(bias, 0.0f));
}

float TwistDistanceFunction::distance(const glm::vec3 &p) const {
    const glm::vec3 q = p - m_center;
    const float axial = glm::dot(q, m_axis);
    const float angle = m_twistRate * axial;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    // Rodrigues rotation by -angle around m_axis; for local Y this gives
    // (c*x - s*z, y, s*x + c*z).
    const glm::vec3 twisted =
        q * c - glm::cross(m_axis, q) * s + m_axis * axial * (1.0f - c);

    // The twist map has |dT/dp| <= 1 + |rate| * radialDistance. Dividing by
    // this bound keeps the field conservative for sphere tracing.
    const float radial = glm::length(q - m_axis * axial);
    const float lipschitz = std::max(1.0f + std::abs(m_twistRate) * radial, 1.0e-4f);
    return m_function.distance(m_center + twisted) / lipschitz;
}

BoundingSphere TwistDistanceFunction::getSphere(const Transformation &, float) const {
    return m_sphere;
}

ContainmentType TwistDistanceFunction::check(const BoundingCube &cube) const {
    return m_sphere.test(cube);
}

bool TwistDistanceFunction::isContained(const BoundingCube &cube) const {
    return cube.contains(m_sphere);
}

