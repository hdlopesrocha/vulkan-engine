#include "src/core/planetary/PlanetaryRigidTransform.hpp"

#include <cmath>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

PlanetaryRigidTransform PlanetaryRigidTransform::identity() {
    return PlanetaryRigidTransform{};
}

PlanetaryRigidTransform PlanetaryRigidTransform::fromPositionRotation(
    const glm::dvec3& translation, const glm::dquat& rotation) {
    PlanetaryRigidTransform out;
    out.translation = translation;
    const double norm = glm::length(rotation);
    if (std::isfinite(norm) && norm > 1e-12) out.rotation = rotation / norm;
    else out.rotation = rotation;
    return out;
}

bool PlanetaryRigidTransform::isValid(double scaleTolerance) const {
    if (!std::isfinite(translation.x) || !std::isfinite(translation.y) ||
        !std::isfinite(translation.z))
        return false;
    if (!std::isfinite(rotation.w) || !std::isfinite(rotation.x) ||
        !std::isfinite(rotation.y) || !std::isfinite(rotation.z))
        return false;
    const double norm = std::sqrt(rotation.w * rotation.w + rotation.x * rotation.x +
                                  rotation.y * rotation.y + rotation.z * rotation.z);
    return std::isfinite(norm) && norm > 0.0 &&
           std::fabs(norm - 1.0) <= scaleTolerance;
}

PlanetaryRigidTransform PlanetaryRigidTransform::normalized() const {
    PlanetaryRigidTransform out = *this;
    const double norm = glm::length(rotation);
    if (std::isfinite(norm) && norm > 1e-12) out.rotation = rotation / norm;
    else out.rotation = glm::dquat(1.0, 0.0, 0.0, 0.0);
    return out;
}

PlanetaryRigidTransform PlanetaryRigidTransform::inverse() const {
    const glm::dquat inverseRotation = glm::conjugate(rotation);
    PlanetaryRigidTransform out;
    out.rotation = inverseRotation;
    out.translation = glm::rotate(inverseRotation, -translation);
    return out;
}

PlanetaryRigidTransform PlanetaryRigidTransform::operator*(
    const PlanetaryRigidTransform& rhs) const {
    PlanetaryRigidTransform out;
    out.rotation = glm::normalize(rotation * rhs.rotation);
    out.translation = translation + glm::rotate(rotation, rhs.translation);
    return out;
}

glm::dvec3 PlanetaryRigidTransform::transformPoint(
    const glm::dvec3& point) const {
    return translation + glm::rotate(rotation, point);
}

glm::dvec3 PlanetaryRigidTransform::transformDirection(
    const glm::dvec3& direction) const {
    return glm::rotate(rotation, direction);
}

glm::dquat PlanetaryRigidTransform::transformOrientation(
    const glm::dquat& orientation) const {
    return glm::normalize(rotation * orientation);
}

glm::dquat PlanetaryRigidTransform::inverseTransformOrientation(
    const glm::dquat& orientation) const {
    return glm::normalize(glm::conjugate(rotation) * orientation);
}
