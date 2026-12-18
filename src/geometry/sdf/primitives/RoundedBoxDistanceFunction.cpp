#include "src/geometry/sdf/primitives/RoundedBoxDistanceFunction.hpp"

#include <algorithm>

RoundedBoxDistanceFunction::RoundedBoxDistanceFunction(
    const Transformation& model, float radius_, float bias)
    : SignedDistanceFunction(model.translate, model) {
    const float minExtent = std::min(model.scale.x,
                                     std::min(model.scale.y, model.scale.z));
    radius = std::clamp(radius_, 0.0f, std::max(minExtent * 0.95f, 0.0f));
    m_sphere = getSphere(model, bias);
}

float RoundedBoxDistanceFunction::distance(const glm::vec3& p) const {
    glm::vec3 pos = p - getCenter();
    pos = glm::inverse(m_model.quaternion) * pos;
    const glm::vec3 half =
        glm::max(m_model.scale - glm::vec3(radius), glm::vec3(1.0e-4f));
    const glm::vec3 q = glm::abs(pos) - half;
    const float outside = glm::length(glm::max(q, glm::vec3(0.0f)));
    const float inside = glm::min(glm::max(q.x, glm::max(q.y, q.z)), 0.0f);
    return outside + inside - radius;
}

BoundingSphere RoundedBoxDistanceFunction::getSphere(
    const Transformation& model, float bias) const {
    return BoundingSphere(getCenter(), glm::length(model.scale) + bias);
}
