#include "src/geometry/sdf/primitives/PrismDistanceFunction.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kMinExtent = 1.0e-4f;
constexpr float kPi = 3.14159265359f;

// Exact 2D signed distance to a convex regular polygon centered at the origin
// with its first vertex on +X and circumradius `circumradius`, evaluated in
// O(1) by folding into the symmetric wedge around one edge normal (there is no
// per-edge loop). Inside the wedge the nearest feature is the edge plane; past
// the edge endpoints the nearest feature is a vertex corner.
float regularPolygonDistance(const glm::vec2 &p, float circumradius, int sides) {
    const float an = kPi / static_cast<float>(sides);
    const float period = 2.0f * an;

    // Rotate so the edge between vertices 0 and 1 lies at angle -an; its
    // outward normal is +X after the fold.
    const float c = std::cos(an);
    const float s = std::sin(an);
    const glm::vec2 p1(c * p.x + s * p.y, -s * p.x + c * p.y);

    const float theta = std::atan2(p1.y, p1.x);
    float wrapped = std::fmod(theta + an, period);
    if (wrapped < 0.0f) {
        wrapped += period;
    }
    const float phi = wrapped - an;

    // Fold the point into the canonical wedge by rebuilding it at angle phi.
    const float len = glm::length(p1);
    const glm::vec2 q2(len * std::cos(phi), len * std::sin(phi));

    const float apothem = circumradius * std::cos(an);
    const float halfEdge = circumradius * std::sin(an);

    if (q2.x <= apothem && std::abs(q2.y) <= halfEdge) {
        return q2.x - apothem;
    }

    const glm::vec2 w(std::max(q2.x - apothem, 0.0f),
                      std::max(std::abs(q2.y) - halfEdge, 0.0f));
    return glm::length(w);
}
} // namespace

PrismDistanceFunction::PrismDistanceFunction(
    int sides_, float radius_, float halfDepth_, const Transformation &model, float bias)
    : SignedDistanceFunction(model.translate, model),
      sides(std::max(sides_, 3)),
      radius(std::max(radius_, kMinExtent)),
      halfDepth(std::max(halfDepth_, kMinExtent)) {
    m_sphere = getSphere(model, bias);
}

float PrismDistanceFunction::distance(const glm::vec3 &p) const {
    const glm::vec3 absScale = glm::abs(m_model.scale);
    const glm::vec3 safeScale(
        std::max(absScale.x, kMinExtent),
        std::max(absScale.y, kMinExtent),
        std::max(absScale.z, kMinExtent));

    const glm::vec3 local = glm::inverse(m_model.quaternion) * (p - getCenter());
    const glm::vec3 q = local / safeScale;

    const float d2 = regularPolygonDistance(glm::vec2(q.x, q.y), radius, sides);
    const float dz = std::abs(q.z) - halfDepth;

    const glm::vec2 w(std::max(d2, 0.0f), std::max(dz, 0.0f));
    const float outside = glm::length(w);
    const float inside = std::min(std::max(d2, dz), 0.0f);
    const float d = outside + inside;

    const float minScale = std::min(std::min(safeScale.x, safeScale.y), safeScale.z);
    return d * minScale;
}

BoundingSphere PrismDistanceFunction::getSphere(
    const Transformation &model, float bias) const {
    const glm::vec3 absScale = glm::abs(model.scale);
    const float x = absScale.x * radius;
    const float y = absScale.y * radius;
    const float z = absScale.z * halfDepth;
    const float sphereRadius = std::sqrt(x * x + y * y + z * z) + std::max(bias, 0.0f);
    return BoundingSphere(model.translate, sphereRadius);
}
