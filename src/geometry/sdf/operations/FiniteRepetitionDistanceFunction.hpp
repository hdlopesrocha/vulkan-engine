#pragma once

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

// Finite repetition of a child signed-distance field on a bounded integer
// lattice.
//
// Cell (ix, iy, iz) with 0 <= i <= counts-1 repeats the child at
//   origin + (ix * spacing.x, iy * spacing.y, iz * spacing.z)
// in this field's local space. Unlike GPU domain repetition there is no
// modulo wrap-around: each axis is clamped to its finite range, zero-count
// axes contain no copies, and far outside the array the distance grows
// positively toward the nearest endpoint copy. The child is evaluated at the
// nearest cell and at immediate neighbour cells along repeated axes, so a
// child wider than the spacing still yields a conservative union bound.
//
// The result is min() over the finite copies (negative inside any copy,
// positive outside, conservative 1-Lipschitz). The bounding sphere encloses
// every copy's bound (finite and conservative). The model transform
// (translation, rotation, absolute scale) places and orients the whole array;
// the child is specified in the array's local coordinates. The child is
// referenced and must outlive this field.
class FiniteRepetitionDistanceFunction : public SignedDistanceFunction {
public:
    FiniteRepetitionDistanceFunction(const SignedDistanceFunction& child,
                                     const glm::ivec3& counts,
                                     const glm::vec3& spacing,
                                     const glm::vec3& origin = glm::vec3(0.0f),
                                     const Transformation& model = Transformation(),
                                     float bias = 0.0f);

    float distance(const glm::vec3& p) const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;
    bool isInfinite() const override { return false; }

    const glm::ivec3& counts() const { return counts_; }
    const glm::vec3& spacing() const { return spacing_; }
    const glm::vec3& origin() const { return origin_; }
    const SignedDistanceFunction& child() const { return child_; }

private:
    const SignedDistanceFunction& child_;
    glm::ivec3 counts_{1, 1, 1};
    glm::vec3 spacing_{1.0f, 1.0f, 1.0f};
    glm::vec3 origin_{0.0f};
    BoundingSphere localBounds_{};
    float minScale_ = 1.0f;
};
