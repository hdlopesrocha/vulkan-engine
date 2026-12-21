#include "src/geometry/sdf/primitives/StadiumRoofDistanceFunction.hpp"

#include <algorithm>
#include <cmath>

#include "src/geometry/sdf/primitives/StadiumBowlDistanceFunction.hpp"

namespace {

constexpr float kMinExtent = 1.0e-4f;

glm::vec3 safeAbsScale(const glm::vec3& scale) {
    return glm::max(glm::abs(scale), glm::vec3(kMinExtent));
}

} // namespace

StadiumRoofDistanceFunction::StadiumRoofDistanceFunction(
    const glm::vec2& outerHalfExtents_, float outerCornerRadius_,
    const glm::vec2& innerHalfExtents_, float innerCornerRadius_,
    float halfThickness_, const Transformation& model, float bias)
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
    halfThickness = std::max(std::abs(halfThickness_), kMinExtent);
    m_sphere = getSphere(model, bias);
    m_center = m_sphere.center;
}

float StadiumRoofDistanceFunction::distance(const glm::vec3& p) const {
    const glm::vec3 scale = safeAbsScale(m_model.scale);
    glm::vec3 local = glm::inverse(m_model.quaternion) * (p - m_model.translate);
    local /= scale;

    const float dOuter = StadiumBowlDistanceFunction::roundedBox2D(
        glm::vec2(local.x, local.z), outerHalfExtents, outerCornerRadius);
    const float dInner = StadiumBowlDistanceFunction::roundedBox2D(
        glm::vec2(local.x, local.z), innerHalfExtents, innerCornerRadius);
    const float dRing = std::max(dOuter, -dInner);
    const float dVertical = std::abs(local.y) - halfThickness;
    const glm::vec2 w(dRing, dVertical);
    const float d = std::min(std::max(w.x, w.y), 0.0f) +
                    glm::length(glm::max(w, glm::vec2(0.0f)));
    const float minScale = std::min(scale.x, std::min(scale.y, scale.z));
    return d * minScale;
}

BoundingSphere StadiumRoofDistanceFunction::getSphere(
    const Transformation& model, float bias) const {
    const glm::vec3 scale = safeAbsScale(model.scale);
    const glm::vec3 localExtent(outerHalfExtents.x, halfThickness,
                                outerHalfExtents.y);
    return BoundingSphere(model.translate,
                          glm::length(scale * localExtent) +
                              std::max(bias, 0.0f));
}
