#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// Double-precision rigid transform p_parent = translation + rotation * p_local.
// Rotation is a unit quaternion in double precision. No float conversion
// happens inside composition, inversion or point/direction transforms.
class PlanetaryRigidTransform {
public:
    glm::dvec3 translation{0.0};
    glm::dquat rotation{1.0, 0.0, 0.0, 0.0};

    static PlanetaryRigidTransform identity();
    static PlanetaryRigidTransform fromPositionRotation(
        const glm::dvec3& translation, const glm::dquat& rotation);

    bool isValid(double scaleTolerance = 1e-12) const;
    PlanetaryRigidTransform normalized() const;
    PlanetaryRigidTransform inverse() const;
    PlanetaryRigidTransform operator*(const PlanetaryRigidTransform& rhs) const;
    glm::dvec3 transformPoint(const glm::dvec3& point) const;
    glm::dvec3 transformDirection(const glm::dvec3& direction) const;
    glm::dquat transformOrientation(const glm::dquat& orientation) const;
    glm::dquat inverseTransformOrientation(const glm::dquat& orientation) const;
};
