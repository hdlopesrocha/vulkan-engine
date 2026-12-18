#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/BoundingSphere.hpp"

class SphereDistanceFunction : public SignedDistanceFunction {
public:
    SphereDistanceFunction(const Transformation &model, float bias);
    virtual ~SphereDistanceFunction() = default;
    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;
};
