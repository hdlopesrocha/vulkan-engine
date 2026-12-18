#include "src/geometry/sdf/primitives/ChainLinkDistanceFunction.hpp"

ChainLinkDistanceFunction::ChainLinkDistanceFunction(float halfStraight_, float bendRadius_,
                                                     float tubeRadius_,
                                                     const Transformation &model, float bias)
    : SignedDistanceFunction(model.translate, model),
      halfStraight(glm::max(halfStraight_, 0.0f)),
      bendRadius(glm::max(bendRadius_, 1e-4f)),
      tubeRadius(glm::max(tubeRadius_, 1e-4f)) {
    m_sphere = getSphere(model, bias);
}

float ChainLinkDistanceFunction::distance(const glm::vec3 &p) const {
    glm::vec3 pos = p - getCenter();
    pos = glm::inverse(m_model.quaternion) * pos;

    const glm::vec3 safeScale = glm::max(glm::abs(m_model.scale), glm::vec3(1e-4f));
    glm::vec3 q = pos / safeScale;

    // Distance to the stadium centerline in the local XY plane: fold Y at the
    // straight section's ends and measure to the circle of radius bendRadius.
    glm::vec2 qxy(q.x, glm::max(glm::abs(q.y) - halfStraight, 0.0f));
    const float radial = glm::length(qxy);
    const float localD = glm::length(glm::vec2(radial - bendRadius, q.z)) - tubeRadius;

    const float minScale = glm::min(glm::min(safeScale.x, safeScale.y), safeScale.z);
    return localD * minScale;
}

BoundingSphere ChainLinkDistanceFunction::getSphere(const Transformation &model, float bias) const {
    const float outerX = bendRadius + tubeRadius;
    const float outerY = halfStraight + bendRadius + tubeRadius;
    const float outerZ = tubeRadius;
    const float sx = glm::abs(model.scale.x) * outerX;
    const float sy = glm::abs(model.scale.y) * outerY;
    const float sz = glm::abs(model.scale.z) * outerZ;
    const float extent = glm::sqrt(sx * sx + sy * sy + sz * sz);
    return BoundingSphere(model.translate, extent + glm::max(bias, 0.0f));
}
