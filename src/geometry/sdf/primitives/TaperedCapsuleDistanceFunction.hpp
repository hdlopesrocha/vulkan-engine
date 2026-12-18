#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/BoundingSphere.hpp"

class TaperedCapsuleDistanceFunction : public SignedDistanceFunction {
public:
    // Local-space capsule parameters. Treat them as read-only after
    // construction: the constructor derives the cached rotation/axis/scale
    // that distance() uses, and getSphere() reads these fields directly.
    glm::vec3 a;
    glm::vec3 b;
    float r1; // radius at point A
    float r2; // radius at point B
    TaperedCapsuleDistanceFunction(glm::vec3 a_ = glm::vec3(0.0f, -1.0f, 0.0f),
                                   glm::vec3 b_ = glm::vec3(0.0f, 1.0f, 0.0f),
                                   float r1_ = 0.5f, float r2_ = 0.25f,
                                   const Transformation &model = Transformation(), float bias = 0.0f);
    virtual ~TaperedCapsuleDistanceFunction() = default;
    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;

private:
    // Cached from the immutable model so the hot per-query path (the tree
    // union evaluates many capsule queries per octree cell) does not rebuild
    // the inverse rotation and the axis length every call.
    glm::quat m_inverseRotation;
    glm::vec3 m_axis;
    float m_axisLengthSquared = 0.0f;
    float m_minScale = 1.0f;
};
