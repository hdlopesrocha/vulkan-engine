#include "src/geometry/sdf/primitives/CrenellatedWallDistanceFunction.hpp"

#include <algorithm>
#include <cmath>

namespace {

float boxDistance(const glm::vec3 &p, const glm::vec3 &half) {
    const glm::vec3 q = glm::abs(p) - half;
    return glm::length(glm::max(q, glm::vec3(0.0f))) +
           std::min(std::max(q.x, std::max(q.y, q.z)), 0.0f);
}

}  // namespace

CrenellatedWallDistanceFunction::CrenellatedWallDistanceFunction(
    const Transformation &model, float bias, float length, float height,
    float thickness, float merlonHeight, float merlonWidth, float merlonGap,
    bool parapetOnPositiveZ, float innerParapetHeight)
    : SignedDistanceFunction(model.translate, model),
      m_length(std::max(length, 0.1f)),
      m_height(std::max(height, 0.1f)),
      m_thickness(std::max(thickness, 0.1f)),
      m_merlonHeight(std::max(merlonHeight, 0.0f)),
      m_merlonWidth(std::max(merlonWidth, 0.1f)),
      m_merlonGap(std::max(merlonGap, 0.05f)),
      m_innerParapetHeight(std::max(innerParapetHeight, 0.0f)),
      m_parapetOnPositiveZ(parapetOnPositiveZ) {
    // Keep at least one merlon and never let a merlon be wider than the wall.
    m_merlonWidth = std::min(m_merlonWidth, m_length);
    const float pitch = m_merlonWidth + m_merlonGap;
    m_merlonCount = std::max(
        1, static_cast<int>(std::floor((m_length + m_merlonGap) / pitch)));
    const float used = static_cast<float>(m_merlonCount) * m_merlonWidth +
                       static_cast<float>(m_merlonCount - 1) * m_merlonGap;
    m_firstMerlonX = -0.5f * used + 0.5f * m_merlonWidth;

    m_sphere = getSphere(model, bias);
}

float CrenellatedWallDistanceFunction::distance(const glm::vec3 &p) const {
    glm::vec3 pos = p - getCenter();
    pos = glm::inverse(m_model.quaternion) * pos;
    const glm::vec3 scale = glm::abs(m_model.scale);
    const glm::vec3 q = pos / scale;

    // Wall body: base on y = 0, top face at y = height.
    float dist = boxDistance(q - glm::vec3(0.0f, 0.5f * m_height, 0.0f),
                             glm::vec3(0.5f * m_length, 0.5f * m_height,
                                       0.5f * m_thickness));

    // Merlon row on the outer edge. The parapet is a little thinner than the
    // wall so the wall-walk keeps a full-width surface behind it.
    const float side = m_parapetOnPositiveZ ? 1.0f : -1.0f;
    const float parapetThickness =
        std::clamp(0.55f * m_thickness, 0.35f, 0.9f);
    const float merlonZ =
        side * (0.5f * m_thickness - 0.5f * parapetThickness);
    const float merlonY = m_height + 0.5f * m_merlonHeight;
    for (int i = 0; i < m_merlonCount; ++i) {
        const float x = m_firstMerlonX +
                        static_cast<float>(i) * (m_merlonWidth + m_merlonGap);
        const float d = boxDistance(q - glm::vec3(x, merlonY, merlonZ),
                                    glm::vec3(0.5f * m_merlonWidth,
                                              0.5f * m_merlonHeight,
                                              0.5f * parapetThickness));
        dist = std::min(dist, d);
    }

    // Low parapet on the courtyard side of the walk, so the top reads as a
    // wall-walk rather than a thin blade.
    if (m_innerParapetHeight > 0.0f) {
        const float innerThickness =
            std::clamp(0.18f * m_thickness, 0.2f, 0.35f);
        const float innerZ =
            -side * (0.5f * m_thickness - 0.5f * innerThickness);
        const float d = boxDistance(
            q - glm::vec3(0.0f, m_height + 0.5f * m_innerParapetHeight, innerZ),
            glm::vec3(0.5f * m_length, 0.5f * m_innerParapetHeight,
                      0.5f * innerThickness));
        dist = std::min(dist, d);
    }

    const float minScale = std::min(std::min(scale.x, scale.y), scale.z);
    return dist * minScale;
}

BoundingSphere CrenellatedWallDistanceFunction::getSphere(
    const Transformation &model, float bias) const {
    // Conservative bounds of the body plus merlons in local space, then rotated
    // and uniformly scaled. The merlon row is inside the body footprint. The
    // sphere is centred at mid-height so the octree does not over-test cells
    // below the wall base.
    const float top = m_height + m_merlonHeight;
    const glm::vec3 localCenter(0.0f, 0.5f * top, 0.0f);
    const glm::vec3 center =
        model.translate + model.quaternion * (localCenter * model.scale);
    const glm::vec3 half(0.5f * m_length, 0.5f * top, 0.5f * m_thickness);
    const glm::vec3 scale = glm::abs(model.scale);
    return BoundingSphere(center, glm::length(half * scale) + bias);
}
