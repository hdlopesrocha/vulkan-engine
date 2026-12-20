#include "src/geometry/physics/SdfContactSolver.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace {

SdfRigidBody* findBody(std::unordered_map<uint32_t, SdfRigidBody*>& map, uint32_t id) {
    auto it = map.find(id);
    return it == map.end() ? nullptr : it->second;
}

void tangentBasis(const glm::vec3& n, glm::vec3& u, glm::vec3& v) {
    const glm::vec3 ref = (std::fabs(n.y) < 0.9f) ? glm::vec3(0.0f, 1.0f, 0.0f)
                                                  : glm::vec3(1.0f, 0.0f, 0.0f);
    u = glm::cross(n, ref);
    const float len = glm::length(u);
    u = (len > 1e-7f) ? u / len : glm::vec3(1.0f, 0.0f, 0.0f);
    v = glm::cross(n, u);
}

float effectiveMass(const SdfRigidBody& a, const SdfRigidBody& b,
                    const glm::vec3& rA, const glm::vec3& rB,
                    const glm::vec3& dir) {
    float k = 0.0f;
    if (a.isDynamic()) k += a.inverseMass;
    if (b.isDynamic()) k += b.inverseMass;
    if (a.isDynamic()) {
        const glm::mat3 iA = a.inverseWorldInertia();
        const glm::vec3 raxn = glm::cross(rA, dir);
        k += glm::dot(dir, glm::cross(iA * raxn, rA));
    }
    if (b.isDynamic()) {
        const glm::mat3 iB = b.inverseWorldInertia();
        const glm::vec3 rbxn = glm::cross(rB, dir);
        k += glm::dot(dir, glm::cross(iB * rbxn, rB));
    }
    return k;
}

void applyPairImpulse(SdfRigidBody& a, SdfRigidBody& b,
                      const glm::vec3& impulse, const glm::vec3& worldPoint) {
    if (b.isDynamic()) b.applyImpulse(impulse, worldPoint);
    if (a.isDynamic()) a.applyImpulse(-impulse, worldPoint);
}

glm::vec3 relativeVelocity(const SdfRigidBody& a, const SdfRigidBody& b,
                           const glm::vec3& point) {
    return b.pointVelocity(point) - a.pointVelocity(point);
}

}  // namespace

void SdfContactSolver::solve(std::vector<SdfRigidBody>& bodies,
                             std::vector<SdfContactManifold>& manifolds,
                             const SdfWallDestructionSettings::Physics& settings,
                             float dt, Stats& stats) {
    stats.manifoldCount = manifolds.size();
    stats.contactCount = 0;
    stats.iterationsRun = 0;
    stats.wakingEvents = 0;
    if (manifolds.empty() || dt <= 0.0f) return;

    std::unordered_map<uint32_t, SdfRigidBody*> map;
    map.reserve(bodies.size() * 2u + 4u);
    for (SdfRigidBody& b : bodies) map[b.id] = &b;

    // Wake bodies participating in active contacts with an awake neighbour or
    // meaningful relative velocity.
    for (SdfContactManifold& m : manifolds) {
        if (!m.active) continue;
        SdfRigidBody* a = findBody(map, m.bodyA);
        SdfRigidBody* b = findBody(map, m.bodyB);
        if (!a || !b) { m.active = false; continue; }
        if (a->isStatic && b->isStatic) { m.active = false; continue; }
        bool wake = false;
        for (const SdfContactPoint& p : m.points) {
            const glm::vec3 vRel = relativeVelocity(*a, *b, p.positionWorld);
            if (glm::dot(vRel, p.normal) < -0.02f ||
                p.penetration > settings.contactTolerance * 1.5f)
                wake = true;
        }
        if (wake) {
            if (a->isDynamic() && a->sleeping) { a->wake(); ++stats.wakingEvents; }
            if (b->isDynamic() && b->sleeping) { b->wake(); ++stats.wakingEvents; }
        }
        if ((a->sleeping || !a->isDynamic()) && (b->sleeping || !b->isDynamic())) {
            // Keep resting manifolds for warm starting but skip solving.
            m.active = true;
        }
    }

    const float beta = 0.12f;
    const float slop = std::max(settings.contactTolerance * 0.5f, 1e-4f);
    const float restitutionThreshold = 0.65f;
    const float maxBias = 2.5f;
    const int iterations = std::clamp(settings.solverIterations, 1, 32);

    // Warm start accumulated impulses.
    for (SdfContactManifold& m : manifolds) {
        if (!m.active) continue;
        SdfRigidBody* a = findBody(map, m.bodyA);
        SdfRigidBody* b = findBody(map, m.bodyB);
        if (!a || !b) continue;
        for (SdfContactPoint& p : m.points) {
            if (!p.warmStarted) continue;
            const glm::vec3 n = glm::normalize(p.normal);
            glm::vec3 u, v;
            tangentBasis(n, u, v);
            const glm::vec3 impulse = n * p.normalImpulse + u * p.tangentImpulseU +
                                      v * p.tangentImpulseV;
            if (glm::dot(impulse, impulse) > 1e-12f) {
                applyPairImpulse(*a, *b, impulse, p.positionWorld);
            }
        }
    }

    for (int iter = 0; iter < iterations; ++iter) {
        ++stats.iterationsRun;
        for (SdfContactManifold& m : manifolds) {
            if (!m.active) continue;
            SdfRigidBody* a = findBody(map, m.bodyA);
            SdfRigidBody* b = findBody(map, m.bodyB);
            if (!a || !b) continue;
            if ((a->sleeping || !a->isDynamic()) && (b->sleeping || !b->isDynamic()))
                continue;
            const float invMassSum =
                (a->isDynamic() ? a->inverseMass : 0.0f) +
                (b->isDynamic() ? b->inverseMass : 0.0f);
            if (invMassSum <= 1e-9f) continue;

            for (SdfContactPoint& p : m.points) {
                ++stats.contactCount;
                const glm::vec3 n = glm::normalize(p.normal);
                glm::vec3 u, v;
                tangentBasis(n, u, v);
                const glm::vec3 rA = p.positionWorld - a->centerOfMassWorld();
                const glm::vec3 rB = p.positionWorld - b->centerOfMassWorld();

                // Normal impulse.
                const float kn = std::max(effectiveMass(*a, *b, rA, rB, n), 1e-7f);
                glm::vec3 vRel = relativeVelocity(*a, *b, p.positionWorld);
                const float vn = glm::dot(vRel, n);
                const float bias = std::min(maxBias,
                    (beta / dt) * std::max(0.0f, p.penetration - slop));
                const float restitution = (vn < -restitutionThreshold)
                    ? -m.restitution * vn : 0.0f;
                const float target = std::max(bias, restitution);
                float lambda = (-(vn) + target) / kn;
                const float oldN = p.normalImpulse;
                p.normalImpulse = std::max(0.0f, oldN + lambda);
                lambda = p.normalImpulse - oldN;
                if (std::fabs(lambda) > 1e-12f)
                    applyPairImpulse(*a, *b, n * lambda, p.positionWorld);

                // Coulomb friction along two tangent directions. Static
                // friction is used at low slip, dynamic friction when sliding.
                vRel = relativeVelocity(*a, *b, p.positionWorld);
                const glm::vec3 vt = vRel - n * glm::dot(vRel, n);
                const float slip = glm::length(vt);
                // Per-pair Coulomb coefficient from the two bodies' material
                // friction (never the global default), with the global ratio
                // setting the static-to-kinetic drop.
                const float staticScale = std::max(settings.staticFriction, 1e-4f);
                const float dynamicRatio = std::clamp(
                    settings.dynamicFriction / staticScale, 0.0f, 1.0f);
                const float pairStatic = std::max(0.0f, m.friction);
                const float mu = (slip < 0.12f) ? pairStatic
                                                : pairStatic * dynamicRatio;
                const float maxFriction = std::max(0.0f, mu) * p.normalImpulse;
                const float ku = std::max(effectiveMass(*a, *b, rA, rB, u), 1e-7f);
                const float kv = std::max(effectiveMass(*a, *b, rA, rB, v), 1e-7f);
                float lu = -glm::dot(vRel, u) / ku;
                float lv = -glm::dot(vRel, v) / kv;
                const float oldU = p.tangentImpulseU;
                const float oldV = p.tangentImpulseV;
                p.tangentImpulseU = oldU + lu;
                p.tangentImpulseV = oldV + lv;
                const float mag = std::sqrt(p.tangentImpulseU * p.tangentImpulseU +
                                            p.tangentImpulseV * p.tangentImpulseV);
                if (mag > maxFriction && mag > 1e-12f) {
                    const float scale = maxFriction / mag;
                    p.tangentImpulseU *= scale;
                    p.tangentImpulseV *= scale;
                }
                lu = p.tangentImpulseU - oldU;
                lv = p.tangentImpulseV - oldV;
                if (std::fabs(lu) > 1e-12f || std::fabs(lv) > 1e-12f) {
                    applyPairImpulse(*a, *b, u * lu + v * lv, p.positionWorld);
                }
            }
        }
    }

    // Bounded positional correction (split from velocity impulses).
    const float correctionPercent = 0.22f;
    const float maxCorrection = 0.05f;
    for (SdfContactManifold& m : manifolds) {
        if (!m.active) continue;
        SdfRigidBody* a = findBody(map, m.bodyA);
        SdfRigidBody* b = findBody(map, m.bodyB);
        if (!a || !b) continue;
        if ((a->sleeping || !a->isDynamic()) && (b->sleeping || !b->isDynamic()))
            continue;
        for (const SdfContactPoint& p : m.points) {
            if (p.penetration <= slop) continue;
            const float invMassA = a->isDynamic() ? a->inverseMass : 0.0f;
            const float invMassB = b->isDynamic() ? b->inverseMass : 0.0f;
            const float sum = invMassA + invMassB;
            if (sum <= 1e-9f) continue;
            const float corr = std::min(maxCorrection,
                (p.penetration - slop) * correctionPercent) / sum;
            const glm::vec3 n = glm::normalize(p.normal);
            if (a->isDynamic()) a->position -= n * (corr * invMassA);
            if (b->isDynamic()) b->position += n * (corr * invMassB);
        }
    }
}
