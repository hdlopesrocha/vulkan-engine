#pragma once

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

// Rounded box with an exact Euclidean SDF in the model's local space. The
// corner radius is clamped below the smallest half extent so the box never
// degenerates; the lab viewer uses it for its "Rounded Cube" and "Extend"
// shapes through the normal octree/raymarch path.
class RoundedBoxDistanceFunction : public SignedDistanceFunction {
public:
    RoundedBoxDistanceFunction(const Transformation& model, float radius,
                               float bias);
    ~RoundedBoxDistanceFunction() override = default;
    float distance(const glm::vec3& p) const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;

    float radius = 0.0f;
};
