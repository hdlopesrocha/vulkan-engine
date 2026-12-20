#include "src/geometry/physics/SdfRigidBody.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

glm::vec3 rotate(const glm::quat& q, const glm::vec3& v) {
    return q * v;
}

}  // namespace

glm::mat3 SdfRigidBody::worldInertia() const {
    if (isStatic || isKinematic || inverseMass <= 0.0f) return glm::mat3(0.0f);
    const glm::mat3 r = glm::mat3_cast(glm::normalize(orientation));
    return r * inertiaLocal * glm::transpose(r);
}

glm::mat3 SdfRigidBody::inverseWorldInertia() const {
    if (isStatic || isKinematic || inverseMass <= 0.0f) return glm::mat3(0.0f);
    const glm::mat3 r = glm::mat3_cast(glm::normalize(orientation));
    return r * inverseInertiaLocal * glm::transpose(r);
}

glm::vec3 SdfRigidBody::centerOfMassWorld() const {
    return position + rotate(glm::normalize(orientation), centerOfMassLocal);
}

glm::vec3 SdfRigidBody::pointVelocity(const glm::vec3& worldPoint) const {
    if (isStatic) return glm::vec3(0.0f);
    if (isKinematic) return linearVelocity;
    return linearVelocity + glm::cross(angularVelocity, worldPoint - centerOfMassWorld());
}

void SdfRigidBody::setMassProperties(const SdfGeometryLibrary::MassProperties& props,
                                     float densityIn) {
    density = std::max(0.0f, densityIn);
    centerOfMassLocal = props.centerOfMass;
    if (isStatic || isKinematic) {
        mass = 0.0f;
        inverseMass = 0.0f;
        inertiaLocal = glm::mat3(0.0f);
        inverseInertiaLocal = glm::mat3(0.0f);
        return;
    }
    mass = std::max(props.mass, 1e-5f);
    inverseMass = 1.0f / mass;
    inertiaLocal = props.inertia;
    inverseInertiaLocal = props.inverseInertia;
    if (!(std::isfinite(inverseInertiaLocal[0][0]) &&
          std::isfinite(inverseInertiaLocal[1][1]) &&
          std::isfinite(inverseInertiaLocal[2][2]))) {
        inverseInertiaLocal = glm::mat3(1.0f / std::max(mass, 1e-5f));
    }
}

void SdfRigidBody::updateWorldBounds(const SdfGeometryLibrary& library) {
    const SdfLocalGeometry& g = library.get(geometryId);
    localBoundsMin = g.localMin;
    localBoundsMax = g.localMax;
    const glm::quat q = glm::normalize(orientation);
    const glm::vec3 c[8] = {
        glm::vec3(g.localMin.x, g.localMin.y, g.localMin.z),
        glm::vec3(g.localMax.x, g.localMin.y, g.localMin.z),
        glm::vec3(g.localMin.x, g.localMax.y, g.localMin.z),
        glm::vec3(g.localMax.x, g.localMax.y, g.localMin.z),
        glm::vec3(g.localMin.x, g.localMin.y, g.localMax.z),
        glm::vec3(g.localMax.x, g.localMin.y, g.localMax.z),
        glm::vec3(g.localMin.x, g.localMax.y, g.localMax.z),
        glm::vec3(g.localMax.x, g.localMax.y, g.localMax.z)};
    glm::vec3 mn(std::numeric_limits<float>::max());
    glm::vec3 mx(std::numeric_limits<float>::lowest());
    for (const glm::vec3& corner : c) {
        const glm::vec3 w = position + rotate(q, corner);
        mn = glm::min(mn, w);
        mx = glm::max(mx, w);
    }
    const float pad = 0.004f;
    worldBoundsMin = mn - glm::vec3(pad);
    worldBoundsMax = mx + glm::vec3(pad);
}

void SdfRigidBody::applyImpulse(const glm::vec3& impulse, const glm::vec3& worldPoint) {
    if (!isDynamic()) return;
    linearVelocity += impulse * inverseMass;
    const glm::vec3 r = worldPoint - centerOfMassWorld();
    angularVelocity += inverseWorldInertia() * glm::cross(r, impulse);
    angularVelocity = glm::clamp(angularVelocity, glm::vec3(-120.0f), glm::vec3(120.0f));
}

void SdfRigidBody::applyCentralImpulse(const glm::vec3& impulse) {
    if (!isDynamic()) return;
    linearVelocity += impulse * inverseMass;
}

void SdfRigidBody::applyForce(const glm::vec3& force) {
    if (!isDynamic()) return;
    accumulatedForce += force;
}

void SdfRigidBody::applyForceAtPoint(const glm::vec3& force, const glm::vec3& worldPoint) {
    if (!isDynamic()) return;
    accumulatedForce += force;
    accumulatedTorque += glm::cross(worldPoint - centerOfMassWorld(), force);
}

void SdfRigidBody::applyTorque(const glm::vec3& torque) {
    if (!isDynamic()) return;
    accumulatedTorque += torque;
}

void SdfRigidBody::wake() {
    if (!isDynamic()) return;
    sleeping = false;
    sleepTimer = 0.0f;
}

void SdfRigidBody::integrateVelocities(float gravity, float dt) {
    if (!isDynamic()) return;
    if (sleeping) return;
    const float h = std::max(0.0f, dt);
    linearVelocity += (glm::vec3(0.0f, -std::max(0.0f, gravity), 0.0f) +
                       accumulatedForce * inverseMass) * h;
    const glm::mat3 invI = inverseWorldInertia();
    const glm::mat3 iWorld = worldInertia();
    const glm::vec3 gyro = glm::cross(angularVelocity, iWorld * angularVelocity);
    angularVelocity += invI * (accumulatedTorque - gyro) * h;
    // Light deterministic damping; ground/friction contacts provide the
    // physical dissipation, this only removes numerical drift in free flight.
    linearVelocity *= std::max(0.0f, 1.0f - 0.015f * h);
    angularVelocity *= std::max(0.0f, 1.0f - 0.035f * h);
    accumulatedForce = glm::vec3(0.0f);
    accumulatedTorque = glm::vec3(0.0f);
}

void SdfRigidBody::integrateTransform(float dt) {
    if (!isDynamic() || sleeping) return;
    const float h = std::max(0.0f, dt);
    position += linearVelocity * h;
    const glm::quat q = glm::normalize(orientation);
    const glm::vec3 w = angularVelocity;
    const float wlen = glm::length(w);
    if (wlen > 1e-9f) {
        const glm::quat dq = glm::angleAxis(wlen * h, w / wlen);
        orientation = glm::normalize(dq * q);
    } else {
        orientation = q;
    }
}

bool SdfRigidBody::collidesWith(const SdfRigidBody& other) const {
    if (isStatic && other.isStatic) return false;
    if ((collisionGroup & other.collisionMask) == 0u) return false;
    if ((other.collisionGroup & collisionMask) == 0u) return false;
    return true;
}
