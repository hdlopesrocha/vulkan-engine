#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

class CapsuleDistanceFunction : public SignedDistanceFunction {
public:
    glm::vec3 a;
    glm::vec3 b;
    float radius;
    CapsuleDistanceFunction(glm::vec3 a_, glm::vec3 b_, float r, const Transformation &model, float bias);
    virtual ~CapsuleDistanceFunction() = default;
    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;
};
