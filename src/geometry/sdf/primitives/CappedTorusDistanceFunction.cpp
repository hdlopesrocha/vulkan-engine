#include "src/geometry/sdf/primitives/CappedTorusDistanceFunction.hpp"

CappedTorusDistanceFunction::CappedTorusDistanceFunction(glm::vec2 radius_, float sweepAngle_,
                                                         const Transformation &model, float bias)
    : SignedDistanceFunction(model.translate, model),
      radius(glm::max(radius_, glm::vec2(1e-4f))),
      sweepAngle(glm::clamp(sweepAngle_, 0.0f, 6.28318530717958647692f)) {
    m_sphere = getSphere(model, bias);
}

float CappedTorusDistanceFunction::distance(const glm::vec3 &p) const {
    glm::vec3 pos = p - getCenter();
    pos = glm::inverse(m_model.quaternion) * pos;

    const glm::vec3 safeScale = glm::max(glm::abs(m_model.scale), glm::vec3(1e-4f));
    glm::vec3 q = pos / safeScale;

    // Closest point on the swept arc centerline in the local XZ plane. Clamping
    // the azimuth to the arc's angular range yields rounded sweep-sphere caps
    // at both ends, and degenerates to the full torus when half-sweep is pi.
    const float theta = glm::atan(q.z, q.x);
    const float half = sweepAngle * 0.5f;
    const float phi = glm::clamp(theta, -half, half);
    const glm::vec3 centerPoint(radius.x * glm::cos(phi), 0.0f, radius.x * glm::sin(phi));
    const float localD = glm::length(q - centerPoint) - radius.y;

    const float minScale = glm::min(glm::min(safeScale.x, safeScale.y), safeScale.z);
    return localD * minScale;
}

BoundingSphere CappedTorusDistanceFunction::getSphere(const Transformation &model, float bias) const {
    const float outerRadius = radius.x + radius.y;
    const float radialScale = glm::max(glm::abs(model.scale.x), glm::abs(model.scale.z));
    const float verticalScale = glm::abs(model.scale.y);
    const float extent = glm::sqrt(
        (radialScale * outerRadius) * (radialScale * outerRadius) +
        (verticalScale * radius.y) * (verticalScale * radius.y));
    return BoundingSphere(getCenter(), extent + glm::max(bias, 0.0f));
}
