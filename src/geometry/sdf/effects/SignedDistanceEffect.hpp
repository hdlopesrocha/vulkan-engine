#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include <glm/glm.hpp>

class SignedDistanceEffect : public SignedDistanceFunction {
    protected:
    SignedDistanceFunction &function;
    BoundingSphere sphere;
    public:
    SignedDistanceEffect(SignedDistanceFunction &function_, const Transformation &model, float bias);
    ~SignedDistanceEffect();
    ContainmentType check(const BoundingCube &cube) const override;
    bool isContained(const BoundingCube &cube) const override;
    glm::vec3 getCenter() const override;
    // A displaced infinite field is still unbounded: Octree::expand must not
    // try to contain it in a finite root.
    bool isInfinite() const override { return function.isInfinite(); }
};
