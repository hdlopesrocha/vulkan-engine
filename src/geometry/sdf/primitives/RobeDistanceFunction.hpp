#pragma once

#include <glm/glm.hpp>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

// Flared, vertically folded robe volume for statue figures.
//
// Local space is normalized like the other primitives: Y spans [-0.5, 0.5]
// (the model's Y scale is the robe height) and the radius profile is defined
// between `bottomRadius`/`waistRadius`/`topRadius`. The model's Z scale makes
// the cross-section elliptical, while the radius carries `foldCount` sinusoidal
// flutes with a small vertical twist so the drapery reads as cloth rather than
// a smooth bell. The result is a conservative field: the fold slope scales the
// radial term down by its Lipschitz factor.
class RobeDistanceFunction : public SignedDistanceFunction {
public:
    RobeDistanceFunction(float bottomRadius_, float waistRadius_, float topRadius_,
                         float waistHeight_, float foldAmount_, int foldCount_,
                         float foldTwist_, const Transformation &model, float bias);

    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;

private:
    float bottomRadius;
    float waistRadius;
    float topRadius;
    float waistHeight; // normalized [0, 1] along the robe
    float foldAmount;  // radial fold amplitude as a fraction of the local radius
    int foldCount;
    float foldTwist;   // radians of fold phase over the full height
};
