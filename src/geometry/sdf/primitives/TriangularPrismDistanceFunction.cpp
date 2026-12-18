#include "src/geometry/sdf/primitives/TriangularPrismDistanceFunction.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kMinExtent = 1.0e-4f;

// Exact 2D signed distance to a convex regular polygon centered at the origin
// with `sides` vertices at `firstAngle + k * 2*pi/sides` and circumradius
// `circumradius`. Inside, the distance is the deepest supporting-plane
// violation (negative); outside it is the minimum point-to-edge distance.
float regularPolygonDistance(const glm::vec2 &p, float circumradius, int sides, float firstAngle) {
    const float step = 6.28318530718f / static_cast<float>(sides);
    const float apothem = circumradius * std::cos(3.14159265359f / static_cast<float>(sides));

    float maxPlane = -1.0e30f;
    float minEdge = 1.0e30f;

    glm::vec2 prev = circumradius * glm::vec2(std::cos(firstAngle), std::sin(firstAngle));
    for (int k = 0; k < sides; ++k) {
        const float angle = firstAngle + static_cast<float>(k + 1) * step;
        const glm::vec2 next(circumradius * std::cos(angle), circumradius * std::sin(angle));

        // Outward normal of the CCW edge prev -> next.
        glm::vec2 edge = next - prev;
        const float edgeLength = glm::length(edge);
        glm::vec2 normal = edgeLength > 0.0f
            ? glm::vec2(edge.y, -edge.x) / edgeLength
            : glm::vec2(0.0f);

        // Signed distance to the edge's supporting line (negative inside).
        maxPlane = std::max(maxPlane, glm::dot(p, normal) - apothem);

        // Distance to the edge segment.
        const float edgeSq = glm::dot(edge, edge);
        const float t = edgeSq > 0.0f
            ? glm::clamp(glm::dot(p - prev, edge) / edgeSq, 0.0f, 1.0f)
            : 0.0f;
        minEdge = std::min(minEdge, glm::length(p - (prev + t * edge)));

        prev = next;
    }

    return maxPlane <= 0.0f ? maxPlane : minEdge;
}
} // namespace

TriangularPrismDistanceFunction::TriangularPrismDistanceFunction(
    float radius_, float halfDepth_, const Transformation &model, float bias)
    : SignedDistanceFunction(model.translate, model),
      radius(std::max(radius_, kMinExtent)),
      halfDepth(std::max(halfDepth_, kMinExtent)) {
    m_sphere = getSphere(model, bias);
}

float TriangularPrismDistanceFunction::distance(const glm::vec3 &p) const {
    const glm::vec3 absScale = glm::abs(m_model.scale);
    const glm::vec3 safeScale(
        std::max(absScale.x, kMinExtent),
        std::max(absScale.y, kMinExtent),
        std::max(absScale.z, kMinExtent));

    glm::vec3 local = glm::inverse(m_model.quaternion) * (p - getCenter());
    const glm::vec3 q = local / safeScale;

    // Equilateral triangle in XY with one vertex at +Y (90 degrees), so the
    // first vertex sits at pi/2 and edges follow every 120 degrees.
    const float d2 = regularPolygonDistance(
        glm::vec2(q.x, q.y), radius, 3, 1.57079632679f);
    const float dz = std::abs(q.z) - halfDepth;

    const glm::vec2 w(std::max(d2, 0.0f), std::max(dz, 0.0f));
    const float outside = glm::length(w);
    const float inside = std::min(std::max(d2, dz), 0.0f);
    const float d = outside + inside;

    const float minScale = std::min(std::min(safeScale.x, safeScale.y), safeScale.z);
    return d * minScale;
}

BoundingSphere TriangularPrismDistanceFunction::getSphere(
    const Transformation &model, float bias) const {
    const glm::vec3 absScale = glm::abs(model.scale);
    const float x = absScale.x * radius;
    const float y = absScale.y * radius;
    const float z = absScale.z * halfDepth;
    const float sphereRadius = std::sqrt(x * x + y * y + z * z) + std::max(bias, 0.0f);
    return BoundingSphere(model.translate, sphereRadius);
}
