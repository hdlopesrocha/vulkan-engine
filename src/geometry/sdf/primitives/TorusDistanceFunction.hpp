#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

class TorusDistanceFunction : public SignedDistanceFunction {
public:
    glm::vec2 radius;
    TorusDistanceFunction(glm::vec2 radius_, const Transformation &model, float bias);
    virtual ~TorusDistanceFunction() = default;
    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;
};
