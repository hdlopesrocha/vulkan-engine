#include "src/geometry/sdf/operations/IntersectedDistanceFunction.hpp"

#include <algorithm>

namespace {
glm::vec3 intersectionCenter(const SignedDistanceFunction &a, const SignedDistanceFunction &b) {
    if (a.isInfinite()) return b.getCenter();
    if (b.isInfinite()) return a.getCenter();
    return 0.5f * (a.getCenter() + b.getCenter());
}
} // namespace

IntersectedDistanceFunction::IntersectedDistanceFunction(
        const SignedDistanceFunction &a, const SignedDistanceFunction &b)
    : SignedDistanceFunction(), a_(a), b_(b) {
    m_center = intersectionCenter(a_, b_);
    m_sphere = getSphere(Transformation(), 0.0f);

    // Exactly one heightfield operand: cache its column and apply the other
    // operand's y-dependent distance on top. Nested intersections forward
    // through their own heightFieldSurface() capability, so chains work.
    const HeightFieldSurface *aColumn = a_.heightFieldSurface();
    const HeightFieldSurface *bColumn = b_.heightFieldSurface();
    if (aColumn && !bColumn) {
        columnSource_ = aColumn;
        clip_ = &b_;
    } else if (!aColumn && bColumn) {
        columnSource_ = bColumn;
        clip_ = &a_;
    }
}

float IntersectedDistanceFunction::distance(const glm::vec3 &p) const {
    return std::max(a_.distance(p), b_.distance(p));
}

ContainmentType IntersectedDistanceFunction::check(const BoundingCube &cube) const {
    // An infinite operand can cross any cube: it never proves disjoint and it
    // never contains a finite cube on its own.
    const ContainmentType ca = a_.isInfinite() ? ContainmentType::Intersects : a_.check(cube);
    const ContainmentType cb = b_.isInfinite() ? ContainmentType::Intersects : b_.check(cube);
    if (ca == ContainmentType::Disjoint || cb == ContainmentType::Disjoint) {
        return ContainmentType::Disjoint;
    }
    if (ca == ContainmentType::Contains && cb == ContainmentType::Contains) {
        return ContainmentType::Contains;
    }
    return ContainmentType::Intersects;
}

bool IntersectedDistanceFunction::isContained(const BoundingCube &cube) const {
    return (a_.isInfinite() || a_.isContained(cube))
        && (b_.isInfinite() || b_.isContained(cube));
}

bool IntersectedDistanceFunction::isInfinite() const {
    return a_.isInfinite() && b_.isInfinite();
}

glm::vec3 IntersectedDistanceFunction::getCenter() const {
    return m_center;
}

BoundingSphere IntersectedDistanceFunction::getSphere(const Transformation &model, float bias) const {
    (void)model;
    // The intersection is contained in either operand, so the smaller finite
    // bounding sphere is a conservative bound. An infinite operand has no
    // usable sphere; the other one bounds the result.
    BoundingSphere bound;
    if (a_.isInfinite()) {
        bound = b_.getBoundingSphere();
    } else if (b_.isInfinite()) {
        bound = a_.getBoundingSphere();
    } else {
        const BoundingSphere &sa = a_.getBoundingSphere();
        const BoundingSphere &sb = b_.getBoundingSphere();
        bound = (sa.radius <= sb.radius) ? sa : sb;
    }
    bound.radius += bias;
    return bound;
}

const HeightFieldSurface * IntersectedDistanceFunction::heightFieldSurface() const {
    return columnSource_ ? this : nullptr;
}

HeightFieldColumn IntersectedDistanceFunction::sampleColumn(float x, float z) const {
    return columnSource_->sampleColumn(x, z);
}

float IntersectedDistanceFunction::distanceFromColumn(const glm::vec3 &p, const HeightFieldColumn &column) const {
    return std::max(columnSource_->distanceFromColumn(p, column), clip_->distance(p));
}
