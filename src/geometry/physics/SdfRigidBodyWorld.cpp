#include "src/geometry/physics/SdfRigidBodyWorld.hpp"

#include <algorithm>
#include <cmath>

SdfRigidBodyWorld::SdfRigidBodyWorld() = default;

uint64_t SdfRigidBodyWorld::pairKey(uint32_t a, uint32_t b) {
    if (a > b) std::swap(a, b);
    return (static_cast<uint64_t>(a) << 32) | static_cast<uint64_t>(b);
}

void SdfRigidBodyWorld::clear() {
    library_.clear();
    bodies_.clear();
    nextBodyId_ = 1u;
    broadPhase_.clear();
    manfoldsById_.clear();
    stats_ = StepStats{};
}

void SdfRigidBodyWorld::updateWorldBoundsAll() {
    for (SdfRigidBody& b : bodies_)
        b.updateWorldBounds(library_);
}

uint32_t SdfRigidBodyWorld::addStaticBody(uint32_t geometryId,
                                          const glm::vec3& position,
                                          const glm::quat& orientation,
                                          float friction, float restitution,
                                          uint32_t group, uint32_t mask,
                                          bool isBrickWall) {
    SdfRigidBody b;
    b.id = nextBodyId_++;
    b.geometryId = geometryId;
    b.position = position;
    b.orientation = glm::normalize(orientation);
    b.friction = friction;
    b.restitution = restitution;
    b.isStatic = true;
    b.mass = 0.0f;
    b.inverseMass = 0.0f;
    b.inertiaLocal = glm::mat3(0.0f);
    b.inverseInertiaLocal = glm::mat3(0.0f);
    b.collisionGroup = group;
    b.collisionMask = mask;
    b.isBrickWall = isBrickWall;
    const SdfLocalGeometry& g = library_.get(geometryId);
    b.centerOfMassLocal = glm::vec3(0.0f);
    if (g.type != SdfLocalShapeType::Sphere && g.type != SdfLocalShapeType::Box) {
        const SdfGeometryLibrary::MassProperties mp =
            library_.computeMassProperties(geometryId, 1.0f, 12);
        if (mp.volume > 1e-8f) b.centerOfMassLocal = mp.centerOfMass;
    }
    b.updateWorldBounds(library_);
    bodies_.push_back(b);
    broadPhase_.insert(b.id, b.worldBoundsMin, b.worldBoundsMax, true);
    return b.id;
}

uint32_t SdfRigidBodyWorld::addKinematicBody(uint32_t geometryId,
                                             const glm::vec3& position,
                                             const glm::quat& orientation,
                                             float friction, float restitution,
                                             uint32_t group, uint32_t mask) {
    SdfRigidBody b;
    b.id = nextBodyId_++;
    b.geometryId = geometryId;
    b.position = position;
    b.orientation = glm::normalize(orientation);
    b.friction = friction;
    b.restitution = restitution;
    b.isKinematic = true;
    b.mass = 0.0f;
    b.inverseMass = 0.0f;
    b.inertiaLocal = glm::mat3(0.0f);
    b.inverseInertiaLocal = glm::mat3(0.0f);
    b.collisionGroup = group;
    b.collisionMask = mask;
    b.updateWorldBounds(library_);
    bodies_.push_back(b);
    broadPhase_.insert(b.id, b.worldBoundsMin, b.worldBoundsMax, false);
    return b.id;
}

uint32_t SdfRigidBodyWorld::addDynamicBody(uint32_t geometryId, float density,
                                           const glm::vec3& position,
                                           const glm::quat& orientation,
                                           const glm::vec3& linearVelocity,
                                           const glm::vec3& angularVelocity,
                                           float friction, float restitution,
                                           uint32_t group, uint32_t mask,
                                           int massResolution) {
    const SdfGeometryLibrary::MassProperties mp =
        library_.computeMassProperties(geometryId, density, massResolution);
    SdfRigidBody b;
    b.id = nextBodyId_++;
    b.geometryId = geometryId;
    b.position = position;
    b.orientation = glm::normalize(orientation);
    b.linearVelocity = linearVelocity;
    b.angularVelocity = angularVelocity;
    b.friction = friction;
    b.restitution = restitution;
    b.collisionGroup = group;
    b.collisionMask = mask;
    b.setMassProperties(mp, density);
    // For fragments the geometry local origin is already the COM; for generic
    // callers the local COM offset is retained. Keep position as the geometry
    // local origin to match rendering transforms.
    b.updateWorldBounds(library_);
    bodies_.push_back(b);
    broadPhase_.insert(b.id, b.worldBoundsMin, b.worldBoundsMax, false);
    return b.id;
}

uint32_t SdfRigidBodyWorld::addDynamicBodyWithMassProperties(
        uint32_t geometryId, float density,
        const SdfGeometryLibrary::MassProperties& massProps,
        const glm::vec3& position, const glm::quat& orientation,
        const glm::vec3& linearVelocity, const glm::vec3& angularVelocity,
        float friction, float restitution, uint32_t group, uint32_t mask) {
    SdfRigidBody b;
    b.id = nextBodyId_++;
    b.geometryId = geometryId;
    b.position = position;
    b.orientation = glm::normalize(orientation);
    b.linearVelocity = linearVelocity;
    b.angularVelocity = angularVelocity;
    b.friction = friction;
    b.restitution = restitution;
    b.collisionGroup = group;
    b.collisionMask = mask;
    b.setMassProperties(massProps, density);
    b.updateWorldBounds(library_);
    bodies_.push_back(b);
    broadPhase_.insert(b.id, b.worldBoundsMin, b.worldBoundsMax, false);
    return b.id;
}

bool SdfRigidBodyWorld::removeBody(uint32_t id) {
    auto it = std::remove_if(bodies_.begin(), bodies_.end(),
                             [id](const SdfRigidBody& b) { return b.id == id; });
    if (it == bodies_.end()) return false;
    bodies_.erase(it, bodies_.end());
    broadPhase_.remove(id);
    for (auto mit = manfoldsById_.begin(); mit != manfoldsById_.end(); ) {
        if (mit->second.bodyA == id || mit->second.bodyB == id)
            mit = manfoldsById_.erase(mit);
        else ++mit;
    }
    return true;
}

bool SdfRigidBodyWorld::makeDynamic(uint32_t id, float density,
                                    const SdfGeometryLibrary::MassProperties& massProps,
                                    const glm::vec3& linearVelocity,
                                    const glm::vec3& angularVelocity,
                                    uint32_t group, uint32_t mask) {
    SdfRigidBody* b = findBody(id);
    if (!b || b->geometryId == 0u) return false;
    b->isStatic = false;
    b->isKinematic = false;
    b->sleeping = false;
    b->sleepTimer = 0.0f;
    b->collisionGroup = group;
    b->collisionMask = mask;
    b->linearVelocity = linearVelocity;
    b->angularVelocity = angularVelocity;
    b->accumulatedForce = glm::vec3(0.0f);
    b->accumulatedTorque = glm::vec3(0.0f);
    b->setMassProperties(massProps, density);
    b->updateWorldBounds(library_);
    broadPhase_.update(b->id, b->worldBoundsMin, b->worldBoundsMax, false);
    return true;
}

SdfRigidBody* SdfRigidBodyWorld::findBody(uint32_t id) {
    for (SdfRigidBody& b : bodies_) if (b.id == id) return &b;
    return nullptr;
}

const SdfRigidBody* SdfRigidBodyWorld::findBody(uint32_t id) const {
    for (const SdfRigidBody& b : bodies_) if (b.id == id) return &b;
    return nullptr;
}

bool SdfRigidBodyWorld::replaceGeometry(uint32_t bodyId, uint32_t geometryId,
                                        float density) {
    SdfRigidBody* b = findBody(bodyId);
    if (!b || !library_.contains(geometryId)) return false;
    b->geometryId = geometryId;
    if (b->isDynamic() && density > 0.0f) {
        const SdfGeometryLibrary::MassProperties mp =
            library_.computeMassProperties(geometryId, density, 14);
        b->setMassProperties(mp, density);
    } else if (b->isDynamic()) {
        const SdfGeometryLibrary::MassProperties mp =
            library_.computeMassProperties(geometryId, b->density, 14);
        b->setMassProperties(mp, b->density);
    }
    b->updateWorldBounds(library_);
    broadPhase_.update(b->id, b->worldBoundsMin, b->worldBoundsMax, b->isStatic);
    return true;
}

void SdfRigidBodyWorld::setBodyTransform(uint32_t id, const glm::vec3& position,
                                         const glm::quat& orientation) {
    SdfRigidBody* b = findBody(id);
    if (!b) return;
    b->position = position;
    b->orientation = glm::normalize(orientation);
    b->updateWorldBounds(library_);
    broadPhase_.update(b->id, b->worldBoundsMin, b->worldBoundsMax, b->isStatic);
}

void SdfRigidBodyWorld::setBodyVelocities(uint32_t id, const glm::vec3& linear,
                                          const glm::vec3& angular) {
    SdfRigidBody* b = findBody(id);
    if (!b) return;
    b->linearVelocity = linear;
    b->angularVelocity = angular;
}

void SdfRigidBodyWorld::setBodyCollisionFilter(uint32_t id, uint32_t group,
                                               uint32_t mask) {
    SdfRigidBody* b = findBody(id);
    if (!b) return;
    b->collisionGroup = group;
    b->collisionMask = mask;
}

void SdfRigidBodyWorld::updateBroadPhase() {
    updateWorldBoundsAll();
    for (const SdfRigidBody& b : bodies_)
        broadPhase_.update(b.id, b.worldBoundsMin, b.worldBoundsMax, b.isStatic);
}

void SdfRigidBodyWorld::step(float dt, const SdfWallDestructionSettings::Physics& settings) {
    stats_ = StepStats{};
    if (dt <= 0.0f || bodies_.empty()) return;
    const float h = dt;

    // Integrate velocities (semi-implicit Euler).
    for (SdfRigidBody& b : bodies_) {
        if (b.isDynamic() && !b.sleeping)
            b.integrateVelocities(settings.gravity, h);
    }

    // Continuous collision for dynamic spheres against static SDF bodies.
    if (settings.continuousCollision) {
        SdfCollisionDetector::Stats ccStats;
        for (SdfRigidBody& b : bodies_) {
            if (!b.isDynamic() || b.sleeping) continue;
            const SdfLocalGeometry& g = library_.get(b.geometryId);
            if (g.type != SdfLocalShapeType::Sphere) continue;
            const glm::vec3 displacement = b.linearVelocity * h;
            if (glm::dot(displacement, displacement) < 1e-10f) continue;
            const float speed = glm::length(b.linearVelocity);
            const float radius = g.radius;
            float earliestT = h + 1.0f;
            glm::vec3 earliestNormal(0.0f);
            uint32_t hitBodyId = 0u;
            for (const SdfRigidBody& other : bodies_) {
                if (other.id == b.id || !other.isStatic) continue;
                if (!b.collidesWith(other)) continue;
                // The cut brick-wall aperture is handled by accurate
                // surface-sample contacts below; its CSG complement distance
                // is not an exterior sphere-cast field near the open hole.
                if (other.isBrickWall) continue;
                const auto cast = SdfCollisionDetector::sphereCast(
                    b.centerOfMassWorld(), b.linearVelocity, radius, h, other,
                    library_, settings.contactTolerance);
                if (cast.hit && cast.toi < earliestT) {
                    earliestT = cast.toi;
                    earliestNormal = cast.normal;
                    hitBodyId = other.id;
                }
            }
            if (hitBodyId != 0u) {
                ++stats_.continuousHits;
                // A zero-time hit is a resting/overlapping contact that the
                // discrete solver resolves. Applying the impact-only
                // tangential damping here would bleed a rolling body's speed
                // every frame (the normal contact is already continuous).
                const bool restingContact = earliestT <= 1.0e-5f;
                b.position += b.linearVelocity * earliestT;
                const float vn = glm::dot(b.linearVelocity, earliestNormal);
                if (vn < 0.0f) {
                    // Restitution only above the bounce threshold; low-speed
                    // resting contacts must cancel the normal velocity so the
                    // body can settle and sleep instead of micro-bouncing.
                    const float e = (-vn > 0.5f)
                        ? std::clamp(b.restitution, 0.0f, 1.0f) : 0.0f;
                    const glm::vec3 vnVec = earliestNormal * vn;
                    const glm::vec3 vt = b.linearVelocity - vnVec;
                    const float mu = std::clamp(settings.dynamicFriction, 0.0f, 1.0f);
                    const float tangentKeep = restingContact ? 1.0f
                                                             : (1.0f - mu * 0.25f);
                    b.linearVelocity = vt * tangentKeep -
                                       earliestNormal * (vn * e);
                }
                // Leave the body at the conservative-advancement hit
                // position (at most the contact tolerance from the surface).
                // Pushing it further out drops it outside the contact band and
                // makes gravity re-accelerate it every other step, which
                // prevents the sleep timer from accumulating.
                b.orientation = glm::normalize(b.orientation);
                (void)speed;
            }
        }
    }

    // Integrate transforms.
    for (SdfRigidBody& b : bodies_) {
        if (b.isDynamic() && !b.sleeping)
            b.integrateTransform(h);
        b.updateWorldBounds(library_);
        broadPhase_.update(b.id, b.worldBoundsMin, b.worldBoundsMax, b.isStatic);
    }

    // Broad phase + SDF narrow phase contact manifolds.
    std::vector<std::pair<uint32_t, uint32_t>> pairs;
    broadPhase_.computePairs(pairs);
    stats_.broadPhaseCells = broadPhase_.occupiedCells();
    stats_.broadPhasePairs = pairs.size();

    std::vector<SdfContactManifold> currentManifolds;
    currentManifolds.reserve(pairs.size());
    for (const auto& [aId, bId] : pairs) {
        const SdfRigidBody* a = findBody(aId);
        const SdfRigidBody* b = findBody(bId);
        if (!a || !b) continue;
        if (a->isStatic && b->isStatic) continue;
        if (a->sleeping && b->sleeping) continue;
        if (a->isStatic && b->sleeping) continue;
        if (b->isStatic && a->sleeping) continue;
        const uint64_t key = pairKey(aId, bId);
        const SdfContactManifold* prev = nullptr;
        auto pit = manfoldsById_.find(key);
        if (pit != manfoldsById_.end()) prev = &pit->second;
        SdfContactManifold manifold;
        SdfCollisionDetector::Stats dstats;
        if (SdfCollisionDetector::detectPair(*a, *b, library_,
                                             settings.contactTolerance, manifold,
                                             prev, dstats)) {
            stats_.pairTests += dstats.pairTests;
            stats_.sdfEvaluations += dstats.sdfEvaluations;
            manifold.active = true;
            currentManifolds.push_back(std::move(manifold));
        } else {
            stats_.pairTests += dstats.pairTests;
            stats_.sdfEvaluations += dstats.sdfEvaluations;
        }
    }
    stats_.manifoldCount = currentManifolds.size();
    uint64_t contactTotal = 0;
    for (const SdfContactManifold& m : currentManifolds)
        contactTotal += m.points.size();
    stats_.contactPoints = contactTotal;

    SdfContactSolver::Stats sstats;
    SdfContactSolver::solve(bodies_, currentManifolds, settings, h, sstats);
    stats_.solverIterations = sstats.iterationsRun;
    stats_.wakingEvents = sstats.wakingEvents;

    // Preserve solved manifolds for next-frame warm starting.
    manfoldsById_.clear();
    for (SdfContactManifold& m : currentManifolds) {
        if (m.active && !m.points.empty())
            manfoldsById_[pairKey(m.bodyA, m.bodyB)] = std::move(m);
    }

    // Sleeping update after solving.
    const float linThr = std::max(settings.sleepingLinearThreshold, 1e-4f);
    const float angThr = std::max(settings.sleepingAngularThreshold, 1e-4f);
    for (SdfRigidBody& b : bodies_) {
        if (!b.isDynamic()) continue;
        if (b.sleeping) {
            ++stats_.sleepingBodies;
            continue;
        }
        const float lin = glm::length(b.linearVelocity);
        const float ang = glm::length(b.angularVelocity);
        if (lin < linThr && ang < angThr) {
            b.sleepTimer += h;
            if (b.sleepTimer >= settings.sleepTime) {
                b.sleeping = true;
                b.linearVelocity = glm::vec3(0.0f);
                b.angularVelocity = glm::vec3(0.0f);
                b.accumulatedForce = glm::vec3(0.0f);
                b.accumulatedTorque = glm::vec3(0.0f);
                ++stats_.sleepingBodies;
            }
        } else {
            b.sleepTimer = 0.0f;
        }
        b.updateWorldBounds(library_);
    }
}

void SdfRigidBodyWorld::restoreRaw(std::vector<SdfLocalGeometry> geometries,
                                   std::vector<SdfRigidBody> bodies,
                                   std::map<uint64_t, SdfContactManifold> manifolds,
                                   uint32_t nextBodyId) {
    library_.restoreRaw(std::move(geometries));
    bodies_ = std::move(bodies);
    manfoldsById_ = std::move(manifolds);
    nextBodyId_ = std::max(nextBodyId, 1u);
    broadPhase_.clear();
    for (SdfRigidBody& b : bodies_) {
        b.updateWorldBounds(library_);
        broadPhase_.insert(b.id, b.worldBoundsMin, b.worldBoundsMax, b.isStatic);
    }
}
