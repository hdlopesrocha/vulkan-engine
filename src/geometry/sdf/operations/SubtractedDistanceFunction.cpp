#include "src/geometry/sdf/operations/SubtractedDistanceFunction.hpp"

#include <algorithm>

SubtractedDistanceFunction::SubtractedDistanceFunction(
        const SignedDistanceFunction& base, const SignedDistanceFunction& cut)
    : SignedDistanceFunction(), base_(base), cut_(cut) {
    // Subtraction cannot extend the base field, so its centre and conservative
    // bound are the base's ones. `getSphere()` also applies the caller's bias.
    m_center = base_.getCenter();
    m_sphere = getSphere(Transformation(), 0.0f);
}

float SubtractedDistanceFunction::distance(const glm::vec3& p) const {
    return std::max(base_.distance(p), -cut_.distance(p));
}

ContainmentType SubtractedDistanceFunction::check(const BoundingCube& cube) const {
    // An infinite operand can cross any cube, so it can neither prove disjoint
    // nor prove a fully filled cube on its own.
    const ContainmentType cb = base_.isInfinite()
        ? ContainmentType::Intersects : base_.check(cube);
    const ContainmentType cc = cut_.isInfinite()
        ? ContainmentType::Intersects : cut_.check(cube);

    // No base material in the cube, or the cut fills the whole cube: the
    // subtraction is empty there.
    if (cb == ContainmentType::Disjoint || cc == ContainmentType::Contains)
        return ContainmentType::Disjoint;
    // Base fills the cube and the cut does not reach it: the result still does.
    if (cb == ContainmentType::Contains && cc == ContainmentType::Disjoint)
        return ContainmentType::Contains;
    return ContainmentType::Intersects;
}

bool SubtractedDistanceFunction::isContained(const BoundingCube& cube) const {
    // The result is a subset of the base, so the base's bound is sufficient.
    return base_.isContained(cube);
}

bool SubtractedDistanceFunction::isInfinite() const {
    return base_.isInfinite();
}

glm::vec3 SubtractedDistanceFunction::getCenter() const {
    return m_center;
}

BoundingSphere SubtractedDistanceFunction::getSphere(const Transformation& model,
                                                     float bias) const {
    (void)model;
    BoundingSphere bound = base_.getBoundingSphere();
    bound.radius += bias;
    return bound;
}
