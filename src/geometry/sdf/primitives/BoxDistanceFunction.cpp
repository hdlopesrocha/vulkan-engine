#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"

#include <cstdint>

namespace {
glm::vec3 boxCornerSign(uint32_t i) {
    return glm::vec3((i & 4u) ? 1.0f : -1.0f,
                     (i & 2u) ? 1.0f : -1.0f,
                     (i & 1u) ? 1.0f : -1.0f);
}
} // namespace

BoxDistanceFunction::BoxDistanceFunction(const Transformation &model, float bias)
    : SignedDistanceFunction(model.translate, model) {
    m_sphere = getSphere(model, bias);
    const glm::vec3 halfExtent = glm::abs(model.scale);
    glm::vec3 worldHalf(0.0f);
    for (uint32_t i = 0u; i < 8u; ++i) {
        const glm::vec3 corner =
            model.quaternion * (boxCornerSign(i) * halfExtent);
        worldHalf = glm::max(worldHalf, glm::abs(corner));
    }
    m_bounds = BoundingBox(m_center - worldHalf, m_center + worldHalf);
}

float BoxDistanceFunction::boxDistance(const glm::vec3 &p, const glm::vec3 &len) {
    glm::vec3 q = glm::abs(p) - len;
    return glm::length(glm::max(q, glm::vec3(0.0f)))
         + glm::min(glm::max(q.x, glm::max(q.y, q.z)), 0.0f);
}

float BoxDistanceFunction::distance(const glm::vec3 &p) const {
    glm::vec3 pos = p - getCenter();
    pos = glm::inverse(m_model.quaternion) * pos;
    return boxDistance(pos, m_model.scale);
}

BoundingSphere BoxDistanceFunction::getSphere(const Transformation &model, float bias) const {
    return BoundingSphere(getCenter(), glm::length(model.scale) + bias);
}

ContainmentType BoxDistanceFunction::check(const BoundingCube &cube) const {
    const glm::vec3 halfExtent = glm::abs(m_model.scale);
    const glm::quat inverseRotation = glm::inverse(m_model.quaternion);
    bool allInside = true;
    for (uint32_t i = 0u; i < 8u && allInside; ++i) {
        const glm::vec3 local =
            inverseRotation * (cube.getCorner(i) - m_center);
        if (glm::any(glm::greaterThan(glm::abs(local), halfExtent))) {
            allInside = false;
        }
    }
    if (allInside) return ContainmentType::Contains;
    if (!m_bounds.intersects(cube)) return ContainmentType::Disjoint;
    return ContainmentType::Intersects;
}

bool BoxDistanceFunction::isContained(const BoundingCube &cube) const {
    const glm::vec3 halfExtent = glm::abs(m_model.scale);
    for (uint32_t i = 0u; i < 8u; ++i) {
        const glm::vec3 corner =
            m_center + m_model.quaternion * (boxCornerSign(i) * halfExtent);
        if (!cube.contains(corner)) return false;
    }
    return true;
}
