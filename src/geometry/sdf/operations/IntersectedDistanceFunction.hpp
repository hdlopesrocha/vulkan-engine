#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/geometry/sdf/core/HeightFieldSurface.hpp"

// Hard intersection of two signed distance fields:
//   distance(p) = max(a.distance(p), b.distance(p)).
// The operands are referenced, not owned: the caller must keep them alive for
// the lifetime of this wrapper (the scene/brush apply path builds them inside
// the same synchronous call and applies immediately).
//
// Bounds come from the finite operand: intersecting with an infinite
// heightfield keeps the heightfield's column cache while the clip shape still
// supplies check()/isContained() for octree expansion and culling.
class IntersectedDistanceFunction : public SignedDistanceFunction, public HeightFieldSurface {
public:
    IntersectedDistanceFunction(const SignedDistanceFunction &a,
                                const SignedDistanceFunction &b);

    float distance(const glm::vec3 &p) const override;
    ContainmentType check(const BoundingCube &cube) const override;
    bool isContained(const BoundingCube &cube) const override;
    bool isInfinite() const override;
    glm::vec3 getCenter() const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;

    // Non-null only when exactly one operand is a heightfield; two heightfields
    // have no single column source and fall back to the general 3D cache.
    const HeightFieldSurface * heightFieldSurface() const override;
    HeightFieldColumn sampleColumn(float x, float z) const override;
    float distanceFromColumn(const glm::vec3 &p, const HeightFieldColumn &column) const override;

private:
    const SignedDistanceFunction &a_;
    const SignedDistanceFunction &b_;
    const HeightFieldSurface * columnSource_ = nullptr;
    const SignedDistanceFunction * clip_ = nullptr;
};
