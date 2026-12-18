#pragma once

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

// Hard subtraction of two signed distance fields:
//   distance(p) = max(base.distance(p), -cut.distance(p)).
//
// The operands are referenced, not owned: the caller must keep them alive for
// the lifetime of this wrapper (the scene/brush apply path builds them inside
// the same synchronous call and applies immediately).
//
// The result is a subset of `base`: subtracting can only remove material, never
// add it. Its centre and conservative bounding sphere therefore come from
// `base`, and subtracting a finite cut from an infinite base stays infinite.
class SubtractedDistanceFunction : public SignedDistanceFunction {
public:
    SubtractedDistanceFunction(const SignedDistanceFunction& base,
                               const SignedDistanceFunction& cut);

    float distance(const glm::vec3& p) const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;
    bool isInfinite() const override;
    glm::vec3 getCenter() const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;

private:
    const SignedDistanceFunction& base_;
    const SignedDistanceFunction& cut_;
};
