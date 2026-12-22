#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"

#include <algorithm>

SphereDistanceFunction::SphereDistanceFunction(const Transformation &model, float bias)
    : SignedDistanceFunction(model.translate, model) {
    m_sphere = getSphere(model, bias);
}

float SphereDistanceFunction::distance(const glm::vec3 &p) const {
    glm::vec3 pos = p - m_model.translate;
    pos = glm::inverse(m_model.quaternion) * pos;

    glm::vec3 radii = m_model.scale;
    glm::vec3 q = glm::abs(pos) / radii;
    return (glm::length(q) - 1.0f) * glm::min(glm::min(radii.x, radii.y), radii.z);
}

BoundingSphere SphereDistanceFunction::getSphere(const Transformation &model, float bias) const {
    // Anisotropic ellipsoids are scaled independently on each axis: the
    // bounding sphere must use the largest semi-axis, not the isotropic
    // |scale| * sqrt(0.5) approximation (which under-covers elongated rocks
    // and can let Octree::shape() prune their tips).
    const glm::vec3 a = glm::abs(model.scale);
    const float radius = glm::max(a.x, glm::max(a.y, a.z)) + std::max(bias, 0.0f);
    return BoundingSphere(getCenter(), radius);
}

