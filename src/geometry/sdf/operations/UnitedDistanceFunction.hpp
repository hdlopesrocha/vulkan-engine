#pragma once

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

// Hard union of two signed distance fields:
//   distance(p) = min(a.distance(p), b.distance(p)).
//
// The operands are referenced, not owned: the caller must keep them alive for
// the lifetime of this wrapper (the scene/brush apply path builds them inside
// the same synchronous call and applies immediately).
//
// The result contains both operands, so its centre and conservative bounding
// sphere enclose both operand bounds, and it is infinite when either operand
// is infinite.
class UnitedDistanceFunction : public SignedDistanceFunction {
public:
    UnitedDistanceFunction(const SignedDistanceFunction& a,
                           const SignedDistanceFunction& b);

    float distance(const glm::vec3& p) const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;
    bool isInfinite() const override;
    glm::vec3 getCenter() const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;

private:
    const SignedDistanceFunction& a_;
    const SignedDistanceFunction& b_;
};
