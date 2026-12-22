#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"

#include <cmath>

TorusDistanceFunction::TorusDistanceFunction(glm::vec2 radius_, const Transformation &model, float bias)
    : SignedDistanceFunction(model.translate, model), radius(radius_) {
    m_sphere = getSphere(model, bias);
}

float TorusDistanceFunction::distance(const glm::vec3 &p) const {
    glm::vec3 pos = p - getCenter();
    pos = glm::inverse(m_model.quaternion) * pos;

    glm::vec3 q = pos / m_model.scale;
    glm::vec2 w = glm::vec2(glm::length(glm::vec2(q.x, q.z)) - radius.x, q.y);
    float d = glm::length(w) - radius.y;

    float minScale = glm::min(glm::min(m_model.scale.x, m_model.scale.y), m_model.scale.z);
    return d * minScale;
}

BoundingSphere TorusDistanceFunction::getSphere(const Transformation &model, float bias) const {
    // A torus extends (major + minor) radii from its centre; the isotropic
    // scale-only helper ignored the radii, so octree apply culled the whole
    // ring except a tiny sphere around the centre (this dropped the stadium
    // centre circle).
    const float maxScale = glm::max(glm::max(std::abs(model.scale.x),
                                             std::abs(model.scale.y)),
                                    std::abs(model.scale.z));
    return BoundingSphere(getCenter(),
                          (radius.x + radius.y) * maxScale + bias);
}

