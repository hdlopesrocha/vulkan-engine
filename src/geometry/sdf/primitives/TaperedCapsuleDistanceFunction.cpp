#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"

TaperedCapsuleDistanceFunction::TaperedCapsuleDistanceFunction(glm::vec3 a_, glm::vec3 b_, float r1_, float r2_,
                                                               const Transformation &model, float bias)
    : SignedDistanceFunction(0.5f*(a_+b_)+model.translate, model), a(a_), b(b_), r1(r1_), r2(r2_),
      m_inverseRotation(glm::inverse(model.quaternion)), m_axis(b_ - a_),
      m_axisLengthSquared(glm::dot(b_ - a_, b_ - a_)),
      m_minScale(glm::min(glm::min(model.scale.x, model.scale.y), model.scale.z)) {
    m_sphere = getSphere(model, bias);
}

float TaperedCapsuleDistanceFunction::distance(const glm::vec3 &p) const {
    glm::vec3 pos = p - m_model.translate;
    pos = m_inverseRotation * pos;
    glm::vec3 q = pos / m_model.scale;

    glm::vec3 pa = q - a;
    float h = glm::clamp(glm::dot(pa, m_axis) / m_axisLengthSquared, 0.0f, 1.0f);
    float r = glm::mix(r1, r2, h);
    float d = glm::length(pa - m_axis * h) - r;
    return d * m_minScale;
}

BoundingSphere TaperedCapsuleDistanceFunction::getSphere(const Transformation &model, float bias) const {
    float halfLen = glm::length(b - a) * 0.5f;
    float maxR = glm::max(r1, r2);
    glm::vec3 center = model.translate + model.quaternion * (model.scale * 0.5f * (a + b));
    return BoundingSphere(center, glm::length(model.scale) * (halfLen + maxR) + bias);
}

