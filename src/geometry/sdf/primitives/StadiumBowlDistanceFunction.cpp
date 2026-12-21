#include "src/geometry/sdf/primitives/StadiumBowlDistanceFunction.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kMinExtent = 1.0e-4f;

glm::vec3 safeAbsScale(const glm::vec3& scale) {
    return glm::max(glm::abs(scale), glm::vec3(kMinExtent));
}

} // namespace

StadiumBowlDistanceFunction::StadiumBowlDistanceFunction(
    const glm::vec2& outerHalfExtents_, float outerCornerRadius_,
    const glm::vec2& innerHalfExtents_, float innerCornerRadius_,
    float halfHeight_, const Transformation& model, float bias)
    : SignedDistanceFunction(model.translate, model) {
    outerHalfExtents = glm::max(glm::abs(outerHalfExtents_),
                                glm::vec2(kMinExtent));
    innerHalfExtents = glm::clamp(glm::abs(innerHalfExtents_),
                                  glm::vec2(0.0f), outerHalfExtents);
    outerCornerRadius = std::clamp(
        outerCornerRadius_, 0.0f,
        std::min(outerHalfExtents.x, outerHalfExtents.y));
    innerCornerRadius = std::clamp(
        innerCornerRadius_, 0.0f,
        std::min(innerHalfExtents.x, innerHalfExtents.y));
    halfHeight = std::max(std::abs(halfHeight_), kMinExtent);
    m_sphere = getSphere(model, bias);
    m_center = m_sphere.center;
}

float StadiumBowlDistanceFunction::roundedBox2D(const glm::vec2& p,
                                                const glm::vec2& halfExtents,
                                                float cornerRadius) {
    const glm::vec2 half = glm::max(glm::abs(halfExtents),
                                    glm::vec2(kMinExtent));
    const float radius = std::clamp(cornerRadius, 0.0f,
                                    std::min(half.x, half.y));
    const glm::vec2 q = glm::abs(p) - (half - glm::vec2(radius));
    const glm::vec2 outside = glm::max(q, glm::vec2(0.0f));
    const float inside = std::min(std::max(q.x, q.y), 0.0f);
    return glm::length(outside) + inside - radius;
}

float StadiumBowlDistanceFunction::distance(const glm::vec3& p) const {
    const glm::vec3 scale = safeAbsScale(m_model.scale);
    glm::vec3 local = glm::inverse(m_model.quaternion) * (p - m_model.translate);
    local /= scale;

    // 2D ring: outer rounded rectangle minus the inner rounded rectangle.
    const float dOuter = roundedBox2D(glm::vec2(local.x, local.z),
                                      outerHalfExtents, outerCornerRadius);
    const float dInner = roundedBox2D(glm::vec2(local.x, local.z),
                                      innerHalfExtents, innerCornerRadius);
    const float dRing = std::max(dOuter, -dInner);
    const float dVertical = std::abs(local.y) - halfHeight;

    // Standard extrusion of a 2D field: exact nearest-feature combination of
    // the radial field and the vertical interval, conservative and 1-Lipschitz
    // whenever dRing is 1-Lipschitz.
    const glm::vec2 w(dRing, dVertical);
    const float d = std::min(std::max(w.x, w.y), 0.0f) +
                    glm::length(glm::max(w, glm::vec2(0.0f)));
    const float minScale = std::min(scale.x, std::min(scale.y, scale.z));
    return d * minScale;
}

BoundingSphere StadiumBowlDistanceFunction::getSphere(
    const Transformation& model, float bias) const {
    const glm::vec3 scale = safeAbsScale(model.scale);
    const glm::vec3 localExtent(outerHalfExtents.x, halfHeight,
                                outerHalfExtents.y);
    const float radius = glm::length(scale * localExtent) +
                         std::max(bias, 0.0f);
    return BoundingSphere(model.translate, radius);
}
