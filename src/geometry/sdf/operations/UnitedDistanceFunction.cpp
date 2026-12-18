#include "src/geometry/sdf/operations/UnitedDistanceFunction.hpp"

#include <algorithm>

namespace {
// Smallest sphere containing both operand bounds.
BoundingSphere unionSphere(const BoundingSphere& a, const BoundingSphere& b,
                           float extraBias) {
    const glm::vec3 delta = b.center - a.center;
    const float dist = glm::length(delta);
    if (dist + b.radius <= a.radius)
        return BoundingSphere(a.center, a.radius + extraBias);
    if (dist + a.radius <= b.radius)
        return BoundingSphere(b.center, b.radius + extraBias);
    const float radius = 0.5f * (dist + a.radius + b.radius);
    const glm::vec3 center = (dist > 1.0e-6f)
        ? a.center + delta * ((radius - a.radius) / dist)
        : a.center;
    return BoundingSphere(center, radius + extraBias);
}
} // namespace

UnitedDistanceFunction::UnitedDistanceFunction(const SignedDistanceFunction& a,
                                               const SignedDistanceFunction& b)
    : SignedDistanceFunction(), a_(a), b_(b) {
    m_sphere = getSphere(Transformation(), 0.0f);
    m_center = m_sphere.center;
}

float UnitedDistanceFunction::distance(const glm::vec3& p) const {
    return std::min(a_.distance(p), b_.distance(p));
}

ContainmentType UnitedDistanceFunction::check(const BoundingCube& cube) const {
    // An infinite operand can cross any cube: it never proves disjoint and it
    // never fills a cube on its own.
    const ContainmentType ca = a_.isInfinite()
        ? ContainmentType::Intersects : a_.check(cube);
    const ContainmentType cb = b_.isInfinite()
        ? ContainmentType::Intersects : b_.check(cube);
    if (ca == ContainmentType::Contains || cb == ContainmentType::Contains)
        return ContainmentType::Contains;
    if (ca == ContainmentType::Disjoint && cb == ContainmentType::Disjoint)
        return ContainmentType::Disjoint;
    return ContainmentType::Intersects;
}

bool UnitedDistanceFunction::isContained(const BoundingCube& cube) const {
    // The union fits only when both operands fit.
    return a_.isContained(cube) && b_.isContained(cube);
}

bool UnitedDistanceFunction::isInfinite() const {
    return a_.isInfinite() || b_.isInfinite();
}

glm::vec3 UnitedDistanceFunction::getCenter() const {
    return m_center;
}

BoundingSphere UnitedDistanceFunction::getSphere(const Transformation& model,
                                                 float bias) const {
    (void)model;
    return unionSphere(a_.getBoundingSphere(), b_.getBoundingSphere(), bias);
}
