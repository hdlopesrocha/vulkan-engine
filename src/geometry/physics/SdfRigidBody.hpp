#pragma once

#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/geometry/physics/SdfGeometryLibrary.hpp"

// One rigid body in the reusable SDF rigid-body world. The body references its
// immutable local SDF definition by geometryId; never copy SDF geometry into a
// body record. Position/orientation locate the geometry local frame in world
// space, while linear velocity is the centre-of-mass velocity.
struct SdfRigidBody {
    uint32_t id = 0u;
    uint32_t geometryId = 0u;

    glm::vec3 position = glm::vec3(0.0f);
    glm::quat orientation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    glm::vec3 linearVelocity = glm::vec3(0.0f);
    glm::vec3 angularVelocity = glm::vec3(0.0f);

    float mass = 1.0f;
    float inverseMass = 1.0f;
    glm::vec3 centerOfMassLocal = glm::vec3(0.0f);
    glm::mat3 inertiaLocal = glm::mat3(1.0f);
    glm::mat3 inverseInertiaLocal = glm::mat3(1.0f);
    glm::vec3 accumulatedForce = glm::vec3(0.0f);
    glm::vec3 accumulatedTorque = glm::vec3(0.0f);

    float density = 1000.0f;
    float friction = 0.6f;
    float restitution = 0.15f;

    glm::vec3 localBoundsMin = glm::vec3(-1.0f);
    glm::vec3 localBoundsMax = glm::vec3(1.0f);
    glm::vec3 worldBoundsMin = glm::vec3(-1.0f);
    glm::vec3 worldBoundsMax = glm::vec3(1.0f);

    bool isStatic = false;
    bool isKinematic = false;
    bool sleeping = false;
    float sleepTimer = 0.0f;
    // Collision filter groups/mask (bit i = group i).
    uint32_t collisionGroup = 1u;
    uint32_t collisionMask = 0xFFFFFFFFu;
    // Static wall body keeps its base geometry id so fracture cut can update it.
    bool isBrickWall = false;

    bool isDynamic() const { return !isStatic && !isKinematic; }
    glm::mat3 worldInertia() const;
    glm::mat3 inverseWorldInertia() const;
    glm::vec3 centerOfMassWorld() const;
    glm::vec3 pointVelocity(const glm::vec3& worldPoint) const;

    void setMassProperties(const SdfGeometryLibrary::MassProperties& props, float densityIn);
    void updateWorldBounds(const SdfGeometryLibrary& library);
    void applyImpulse(const glm::vec3& impulse, const glm::vec3& worldPoint);
    void applyCentralImpulse(const glm::vec3& impulse);
    void applyForce(const glm::vec3& force);
    void applyForceAtPoint(const glm::vec3& force, const glm::vec3& worldPoint);
    void applyTorque(const glm::vec3& torque);
    void wake();
    void integrateVelocities(float gravity, float dt);
    void integrateTransform(float dt);
    bool collidesWith(const SdfRigidBody& other) const;
};
