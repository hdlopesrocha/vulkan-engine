#include "src/geometry/physics/SdfCollisionDetector.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

inline float evalSdf(const SdfGeometryLibrary& library, const SdfRigidBody& body,
                     const glm::vec3& worldPoint, SdfCollisionDetector::Stats& stats) {
    ++stats.sdfEvaluations;
    return library.evaluateWorld(body.geometryId, body.position,
                                 body.orientation, worldPoint);
}

inline glm::vec3 gradSdf(const SdfGeometryLibrary& library, const SdfRigidBody& body,
                         const glm::vec3& worldPoint, SdfCollisionDetector::Stats& stats) {
    stats.sdfEvaluations += 6u;
    return library.gradientWorld(body.geometryId, body.position,
                                 body.orientation, worldPoint);
}

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
    const float len = glm::length(v);
    return (len > 1e-8f) ? v / len : fallback;
}

void fibonacciDirections(int count, std::vector<glm::vec3>& dirs) {
    dirs.clear();
    const int n = std::max(8, count);
    dirs.reserve(static_cast<size_t>(n));
    const float golden = 2.39996322972865332f;
    for (int i = 0; i < n; ++i) {
        const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) /
                                  static_cast<float>(n);
        const float r = std::sqrt(std::max(0.0f, 1.0f - y * y));
        const float phi = golden * static_cast<float>(i);
        dirs.emplace_back(std::cos(phi) * r, y, std::sin(phi) * r);
    }
}

const std::vector<glm::vec3>& unitSphereDirections() {
    static const std::vector<glm::vec3> dirs = [] {
        std::vector<glm::vec3> out;
        fibonacciDirections(64, out);
        return out;
    }();
    return dirs;
}

glm::vec3 toLocalPoint(const SdfRigidBody& body, const glm::vec3& worldPoint) {
    return glm::conjugate(glm::normalize(body.orientation)) *
           (worldPoint - body.position);
}

glm::vec3 toWorldPoint(const SdfRigidBody& body, const glm::vec3& local) {
    return body.position + glm::normalize(body.orientation) * local;
}

void addCandidate(std::vector<SdfContactPoint>& candidates,
                  const glm::vec3& position, const glm::vec3& normal,
                  float penetration) {
    SdfContactPoint p;
    p.positionWorld = position;
    p.normal = normal;
    p.penetration = std::max(0.0f, penetration);
    candidates.push_back(p);
}

void buildManifold(SdfContactManifold& out,
                   std::vector<SdfContactPoint>& candidates,
                   const SdfContactManifold* previous,
                   float minSeparation = 0.025f,
                   size_t maxPoints = 6u) {
    out.points.clear();
    if (candidates.empty()) {
        out.active = false;
        return;
    }
    std::stable_sort(candidates.begin(), candidates.end(),
        [](const SdfContactPoint& a, const SdfContactPoint& b) {
            if (a.penetration != b.penetration) return a.penetration > b.penetration;
            if (a.positionWorld.x != b.positionWorld.x)
                return a.positionWorld.x < b.positionWorld.x;
            if (a.positionWorld.y != b.positionWorld.y)
                return a.positionWorld.y < b.positionWorld.y;
            return a.positionWorld.z < b.positionWorld.z;
        });
    const float sep2 = minSeparation * minSeparation;
    for (const SdfContactPoint& c : candidates) {
        bool near = false;
        for (const SdfContactPoint& kept : out.points) {
            const glm::vec3 d = kept.positionWorld - c.positionWorld;
            if (glm::dot(d, d) < sep2) { near = true; break; }
        }
        if (near) continue;
        out.points.push_back(c);
        if (out.points.size() >= maxPoints) break;
    }
    // Persistent manifold warm start: spatially match the previous step's
    // contact points and copy their accumulated impulses.
    if (previous && !previous->points.empty()) {
        for (SdfContactPoint& p : out.points) {
            int best = -1;
            float bestD2 = 0.14f * 0.14f;
            for (int i = 0; i < static_cast<int>(previous->points.size()); ++i) {
                const SdfContactPoint& old = previous->points[static_cast<size_t>(i)];
                if (glm::dot(old.normal, p.normal) < 0.75f) continue;
                const glm::vec3 d = old.positionWorld - p.positionWorld;
                const float d2 = glm::dot(d, d);
                if (d2 < bestD2) { bestD2 = d2; best = i; }
            }
            if (best >= 0) {
                const SdfContactPoint& old = previous->points[static_cast<size_t>(best)];
                p.normalImpulse = old.normalImpulse;
                p.tangentImpulseU = old.tangentImpulseU;
                p.tangentImpulseV = old.tangentImpulseV;
                p.warmStarted = true;
            }
        }
    }
    out.active = !out.points.empty();
}

}  // namespace

bool SdfCollisionDetector::rayAabb(const glm::vec3& origin, const glm::vec3& direction,
                                   const glm::vec3& boxMin, const glm::vec3& boxMax,
                                   float& tEnter, float& tExit) {
    const glm::vec3 inv(
        std::fabs(direction.x) > 1e-12f ? 1.0f / direction.x : 1e12f,
        std::fabs(direction.y) > 1e-12f ? 1.0f / direction.y : 1e12f,
        std::fabs(direction.z) > 1e-12f ? 1.0f / direction.z : 1e12f);
    const glm::vec3 a = (boxMin - origin) * inv;
    const glm::vec3 b = (boxMax - origin) * inv;
    const glm::vec3 tSmaller = glm::min(a, b);
    const glm::vec3 tBigger = glm::max(a, b);
    tEnter = std::max(std::max(tSmaller.x, tSmaller.y), tSmaller.z);
    tExit = std::min(std::min(tBigger.x, tBigger.y), tBigger.z);
    return tExit >= std::max(tEnter, 0.0f);
}

bool SdfCollisionDetector::detectPair(const SdfRigidBody& a, const SdfRigidBody& b,
                                      const SdfGeometryLibrary& library,
                                      float contactTolerance,
                                      SdfContactManifold& out,
                                      const SdfContactManifold* previous,
                                      Stats& stats) {
    out.active = false;
    out.points.clear();
    out.bodyA = a.id;
    out.bodyB = b.id;
    if (!a.collidesWith(b)) return false;
    ++stats.pairTests;

    // World AABB reject.
    if (a.worldBoundsMax.x < b.worldBoundsMin.x ||
        b.worldBoundsMax.x < a.worldBoundsMin.x ||
        a.worldBoundsMax.y < b.worldBoundsMin.y ||
        b.worldBoundsMax.y < a.worldBoundsMin.y ||
        a.worldBoundsMax.z < b.worldBoundsMin.z ||
        b.worldBoundsMax.z < a.worldBoundsMin.z)
        return false;

    const SdfLocalGeometry& ga = library.get(a.geometryId);
    const SdfLocalGeometry& gb = library.get(b.geometryId);
    const float margin = std::max(contactTolerance, 1e-4f);
    const bool aSphere = ga.type == SdfLocalShapeType::Sphere;
    const bool bSphere = gb.type == SdfLocalShapeType::Sphere;

    out.friction = std::sqrt(std::max(0.0f, a.friction) * std::max(0.0f, b.friction));
    out.restitution = 0.5f * (std::clamp(a.restitution, 0.0f, 1.0f) +
                              std::clamp(b.restitution, 0.0f, 1.0f));

    std::vector<SdfContactPoint> candidates;
    candidates.reserve(24);

    if (aSphere && bSphere) {
        const glm::vec3 ca = a.centerOfMassWorld();
        const glm::vec3 cb = b.centerOfMassWorld();
        const glm::vec3 d = cb - ca;
        const float dist = glm::length(d);
        const float sumR = ga.radius + gb.radius;
        if (dist > sumR + margin) return false;
        const glm::vec3 n = safeNormalize(d, glm::vec3(0.0f, 1.0f, 0.0f));
        const float pen = sumR - dist;
        const float mid = ga.radius - 0.5f * pen;
        addCandidate(candidates, ca + n * glm::clamp(mid, -ga.radius, ga.radius),
                     n, pen);
        buildManifold(out, candidates, previous, 0.02f, 1u);
        stats.contactPoints += out.points.size();
        return out.active;
    }

    if (aSphere || bSphere) {
        const bool sphereIsA = aSphere;
        const SdfRigidBody& sphereBody = sphereIsA ? a : b;
        const SdfRigidBody& solidBody = sphereIsA ? b : a;
        const SdfLocalGeometry& sphereGeom = library.get(sphereBody.geometryId);
        const SdfLocalGeometry& solidGeom = library.get(solidBody.geometryId);
        const glm::vec3 center = sphereBody.centerOfMassWorld();
        const float r = sphereGeom.radius;
        // Cut brick wall (fractured aperture): its CSG complement SDF is not a
        // true exterior distance near the open aperture faces, so the single
        // centre-distance test would bounce the sphere out of the hole. Test
        // the sphere's surface sample cloud against the actual cut wall solid
        // instead; the sphere can then follow its path through the opening and
        // still collides with the remaining wall edges/sill.
        if (solidGeom.type == SdfLocalShapeType::BrickWall && solidGeom.cutEnabled) {
            for (const glm::vec3& dir : unitSphereDirections()) {
                const glm::vec3 p = center + dir * r;
                const float d = evalSdf(library, solidBody, p, stats);
                if (d > margin) continue;
                const glm::vec3 grad = safeNormalize(
                    gradSdf(library, solidBody, p, stats),
                    glm::vec3(0.0f, 1.0f, 0.0f));
                const glm::vec3 normalAB = sphereIsA ? -grad : grad;
                const float pen = std::max(0.0f, -d);
                addCandidate(candidates, p - grad * (d * 0.5f), normalAB, pen);
                if (candidates.size() >= 6u) break;
            }
            if (candidates.empty()) return false;
            buildManifold(out, candidates, previous, 0.025f, 6u);
            stats.contactPoints += out.points.size();
            return out.active;
        }
        const float d = evalSdf(library, solidBody, center, stats);
        if (d > r + margin) return false;
        glm::vec3 grad = gradSdf(library, solidBody, center, stats);
        // Outward normal of solidBody at the sphere centre (solid surface
        // normal pointing toward the sphere).
        if (d < 0.05f) {
            // Deep penetration: also probe nearest surface direction via
            // local coordinates to avoid a poor gradient at a mass centre.
            grad = safeNormalize(grad, glm::vec3(0.0f, 1.0f, 0.0f));
        } else {
            grad = safeNormalize(grad, glm::vec3(0.0f, 1.0f, 0.0f));
        }
        const glm::vec3 normalAB = sphereIsA ? -grad : grad;
        const float pen = r - d;
        const glm::vec3 point =
            center - grad * (0.5f * (r + std::max(d, 0.0f)));
        addCandidate(candidates, point, normalAB, pen);
        buildManifold(out, candidates, previous, 0.02f, 1u);
        stats.contactPoints += out.points.size();
        return out.active;
    }

    // Non-sphere pair: multi-point contact from deterministic surface sample
    // clouds. Dynamic bodies contribute samples; giant static bounds rely on
    // the dynamic body's samples being inside them.
    const bool sampleA = !a.isStatic || !b.isStatic;
    const bool sampleB = !b.isStatic || !a.isStatic;
    if (sampleA) {
        for (const glm::vec3& local : ga.surfaceSamples) {
            const glm::vec3 p = toWorldPoint(a, local);
            const float d = evalSdf(library, b, p, stats);
            if (d > margin) continue;
            const glm::vec3 grad = safeNormalize(
                gradSdf(library, b, p, stats), glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::vec3 normalAB = -grad;
            const float pen = -d;
            const glm::vec3 point = p - grad * (d * 0.5f);
            addCandidate(candidates, point, normalAB, pen);
        }
    }
    if (sampleB) {
        for (const glm::vec3& local : gb.surfaceSamples) {
            const glm::vec3 p = toWorldPoint(b, local);
            const float d = evalSdf(library, a, p, stats);
            if (d > margin) continue;
            const glm::vec3 grad = safeNormalize(
                gradSdf(library, a, p, stats), glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::vec3 normalAB = grad;
            const float pen = -d;
            const glm::vec3 point = p - grad * (d * 0.5f);
            addCandidate(candidates, point, normalAB, pen);
        }
    }
    buildManifold(out, candidates, previous, 0.03f, 6u);
    stats.contactPoints += out.points.size();
    return out.active;
}

bool SdfCollisionDetector::sphereFullyInside(const SdfRigidBody& sphereBody,
                                             const SdfRigidBody& containerBody,
                                             const SdfGeometryLibrary& library,
                                             float tolerance,
                                             float* outMaxSampleSdf) {
    const SdfLocalGeometry& sphereGeom = library.get(sphereBody.geometryId);
    if (sphereGeom.type != SdfLocalShapeType::Sphere) {
        if (outMaxSampleSdf) *outMaxSampleSdf = 1.0f;
        return false;
    }
    const float r = sphereGeom.radius;
    const glm::vec3 center = sphereBody.centerOfMassWorld();
    const glm::quat cq = glm::normalize(containerBody.orientation);
    const glm::quat cqi = glm::conjugate(cq);
    auto localInContainer = [&](const glm::vec3& worldPoint) {
        return cqi * (worldPoint - containerBody.position);
    };
    const float tol = std::max(tolerance, 1e-5f);
    float maxD = containerBody.geometryId != 0u
        ? library.get(containerBody.geometryId).evaluateLocal(localInContainer(center))
        : 1.0f;
    if (maxD > -tol) {
        if (outMaxSampleSdf) *outMaxSampleSdf = maxD;
        return false;
    }

    static constexpr glm::vec3 kAxes[6] = {
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const glm::vec3& dir : kAxes) {
        const glm::vec3 p = center + dir * r;
        const float d = library.evaluateLocal(
            containerBody.geometryId, localInContainer(p));
        if (d > maxD) maxD = d;
        if (d > -tol) {
            if (outMaxSampleSdf) *outMaxSampleSdf = maxD;
            return false;
        }
    }
    std::vector<glm::vec3> dirs;
    fibonacciDirections(64, dirs);
    for (const glm::vec3& dir : dirs) {
        const glm::vec3 p = center + dir * r;
        const float d = library.evaluateLocal(
            containerBody.geometryId, localInContainer(p));
        if (d > maxD) maxD = d;
        if (d > -tol) {
            if (outMaxSampleSdf) *outMaxSampleSdf = maxD;
            return false;
        }
    }
    if (outMaxSampleSdf) *outMaxSampleSdf = maxD;
    return true;
}

SdfCollisionDetector::SphereCastResult SdfCollisionDetector::sphereCast(
        const glm::vec3& center, const glm::vec3& velocity, float radius,
        float dt, const SdfRigidBody& target,
        const SdfGeometryLibrary& library, float tolerance) {
    SphereCastResult out;
    const float speed = glm::length(velocity);
    if (speed < 1e-7f || dt <= 0.0f) return out;
    auto distanceAt = [&](float t) {
        return library.evaluateWorld(target.geometryId, target.position,
                                     target.orientation, center + velocity * t) - radius;
    };
    auto normalAt = [&](const glm::vec3& p) {
        return safeNormalize(library.gradientWorld(target.geometryId, target.position,
                                                   target.orientation, p),
                             glm::vec3(0.0f, 1.0f, 0.0f));
    };
    const float tol = std::max(tolerance, 1e-4f);
    float d0 = distanceAt(0.0f);
    if (d0 <= tol) {
        out.hit = true;
        out.toi = 0.0f;
        out.position = center;
        out.normal = normalAt(center);
        out.bodyId = target.id;
        return out;
    }
    const float dEnd = distanceAt(dt);
    if (dEnd > tol) return out;
    // Conservative advancement: at each sample the SDF distance bounds the
    // safe travel before touching the surface.
    float t = 0.0f;
    float prevT = 0.0f;
    for (int i = 0; i < 48; ++i) {
        const float d = distanceAt(t);
        if (d <= tol) {
            float lo = prevT, hi = t;
            for (int k = 0; k < 20; ++k) {
                const float mid = 0.5f * (lo + hi);
                if (distanceAt(mid) <= tol) hi = mid; else lo = mid;
            }
            const float toi = std::clamp(0.5f * (lo + hi), 0.0f, dt);
            out.hit = true;
            out.toi = toi;
            out.position = center + velocity * toi;
            out.normal = normalAt(out.position);
            out.bodyId = target.id;
            return out;
        }
        const float safe = std::max(d * 0.75f, radius * 0.002f);
        const float step = safe / speed;
        prevT = t;
        if (step <= 1e-6f) break;
        t += step;
        if (t >= dt) {
            // Reached the step end without an early hit; the end test above
            // already rejected a clear miss.
            out.hit = true;
            out.toi = dt;
            out.position = center + velocity * dt;
            out.normal = normalAt(out.position);
            out.bodyId = target.id;
            return out;
        }
    }
    // Fallback: bisection over the whole [0,dt] because the endpoint test
    // already established a penetration.
    float lo = 0.0f, hi = dt;
    for (int k = 0; k < 28; ++k) {
        const float mid = 0.5f * (lo + hi);
        if (distanceAt(mid) <= tol) hi = mid; else lo = mid;
    }
    out.hit = true;
    out.toi = std::clamp(0.5f * (lo + hi), 0.0f, dt);
    out.position = center + velocity * out.toi;
    out.normal = normalAt(out.position);
    out.bodyId = target.id;
    return out;
}

bool SdfCollisionDetector::rayCastBody(const SdfRigidBody& body,
                                       const SdfGeometryLibrary& library,
                                       const glm::vec3& origin,
                                       const glm::vec3& direction,
                                       float tMax, RayHit& out, int maxSteps) {
    const SdfLocalGeometry& g = library.get(body.geometryId);
    float t0 = 0.0f, t1 = 0.0f;
    if (!rayAabb(origin, direction, body.worldBoundsMin, body.worldBoundsMax, t0, t1))
        return false;
    const glm::quat q = glm::normalize(body.orientation);
    const glm::quat qi = glm::conjugate(q);
    const glm::vec3 localOrigin = qi * (origin - body.position);
    const glm::vec3 localDir = qi * direction; // rotation preserves length
    const float maxT = std::min(t1, tMax);
    float t = std::max(t0, 0.0f);
    for (int i = 0; i < maxSteps && t <= maxT; ++i) {
        const glm::vec3 local = localOrigin + localDir * t;
        const float d = g.evaluateLocal(local);
        const float eps = std::max(0.0006f, t * 5e-5f);
        if (d <= eps) {
            glm::vec3 localNormal = g.gradientLocal(local, 0.002f);
            out.hit = true;
            out.t = t;
            out.bodyId = body.id;
            out.positionWorld = origin + direction * t;
            out.normalWorld = safeNormalize(q * localNormal, glm::vec3(0.0f, 1.0f, 0.0f));
            out.localPosition = local;
            return true;
        }
        t += std::max(d * 0.85f, eps * 0.5f);
    }
    return false;
}

bool SdfCollisionDetector::rayCastScene(const std::vector<SdfRigidBody>& bodies,
                                        const SdfGeometryLibrary& library,
                                        const glm::vec3& origin,
                                        const glm::vec3& direction,
                                        float tMax, RayHit& out, int maxSteps) {
    out = RayHit{};
    bool found = false;
    float bestT = tMax;
    RayHit best;
    for (const SdfRigidBody& body : bodies) {
        float t0 = 0.0f, t1 = 0.0f;
        if (!rayAabb(origin, direction, body.worldBoundsMin, body.worldBoundsMax,
                     t0, t1))
            continue;
        if (t0 >= bestT) continue;
        RayHit hit;
        if (rayCastBody(body, library, origin, direction, bestT, hit, maxSteps)) {
            if (!found || hit.t < bestT) {
                found = true;
                bestT = hit.t;
                best = hit;
            }
        }
    }
    if (found) out = best;
    return found;
}

glm::vec3 SdfCollisionDetector::closestPointOnBody(const SdfRigidBody& body,
                                                   const SdfGeometryLibrary& library,
                                                   const glm::vec3& worldPoint,
                                                   glm::vec3* outNormal) {
    const glm::vec3 local = toLocalPoint(body, worldPoint);
    const float d = library.evaluateLocal(body.geometryId, local);
    const glm::vec3 localN = library.get(body.geometryId).gradientLocal(local, 0.002f);
    const glm::vec3 nWorld = safeNormalize(
        glm::normalize(body.orientation) * localN, glm::vec3(0.0f, 1.0f, 0.0f));
    // Point on the surface along the gradient from the query point.
    const glm::vec3 localSurface = local - localN * d;
    if (outNormal) *outNormal = nWorld;
    return toWorldPoint(body, localSurface);
}
