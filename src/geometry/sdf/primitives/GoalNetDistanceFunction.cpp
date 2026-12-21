#include "src/geometry/sdf/primitives/GoalNetDistanceFunction.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kMinExtent = 1.0e-4f;

glm::vec3 safeAbsScale(const glm::vec3& scale) {
    return glm::max(glm::abs(scale), glm::vec3(kMinExtent));
}

// Distance from `coordinate` to the nearest lattice line position of a finite
// uniform grid spanning [-half, +half] with both endpoints included. Values
// outside the span clamp to the end line (finite grid, no periodic copy).
float finiteLatticeDistance(float coordinate, float half, float spacing) {
    if (half <= kMinExtent) return std::abs(coordinate);
    const float span = 2.0f * half;
    const int count = std::max(
        2, static_cast<int>(std::lround(span / std::max(spacing, kMinExtent))) + 1);
    const float step = span / static_cast<float>(count - 1);
    const float f = (coordinate + half) / step;
    const int index = std::clamp(
        static_cast<int>(std::lround(f)), 0, count - 1);
    const float line = -half + static_cast<float>(index) * step;
    return std::abs(coordinate - line);
}

float cordDistance(float planeDistance, float perpendicularDistance,
                   float alongOutside, float radius) {
    const glm::vec3 d(planeDistance, perpendicularDistance, alongOutside);
    return glm::length(d) - radius;
}

} // namespace

GoalNetDistanceFunction::GoalNetDistanceFunction(
    const glm::vec3& halfExtents_, float cordRadius_, float cellSize_,
    const Transformation& model, float bias)
    : SignedDistanceFunction(model.translate, model) {
    halfExtents = glm::max(glm::abs(halfExtents_), glm::vec3(kMinExtent));
    cordRadius = std::max(cordRadius_, 0.0f);
    cellSize = std::max(cellSize_, kMinExtent);
    m_sphere = getSphere(model, bias);
    m_center = m_sphere.center;
}

float GoalNetDistanceFunction::distance(const glm::vec3& p) const {
    const glm::vec3 scale = safeAbsScale(m_model.scale);
    glm::vec3 q = glm::inverse(m_model.quaternion) * (p - m_model.translate);
    q /= scale;

    const float hx = halfExtents.x;
    const float hy = halfExtents.y;
    const float hz = halfExtents.z;

    const float xLattice = finiteLatticeDistance(q.x, hx, cellSize);
    const float yLattice = finiteLatticeDistance(q.y, hy, cellSize);
    const float zLattice = finiteLatticeDistance(q.z, hz, cellSize);
    const float xOutside = std::max(std::abs(q.x) - hx, 0.0f);
    const float yOutside = std::max(std::abs(q.y) - hy, 0.0f);
    const float zOutside = std::max(std::abs(q.z) - hz, 0.0f);

    float best = 1.0e6f;

    // Back face z = +hz: vertical cords (along Y at X lattice) and horizontal
    // cords (along X at Y lattice).
    {
        const float plane = std::abs(q.z - hz);
        best = std::min(best, cordDistance(plane, xLattice, yOutside, cordRadius));
        best = std::min(best, cordDistance(plane, yLattice, xOutside, cordRadius));
    }
    // Side faces x = +/-hx: vertical cords (along Y at Z lattice) and
    // horizontal cords (along Z at Y lattice).
    {
        const float plane = std::abs(std::abs(q.x) - hx);
        best = std::min(best, cordDistance(plane, zLattice, yOutside, cordRadius));
        best = std::min(best, cordDistance(plane, yLattice, zOutside, cordRadius));
    }
    // Top face y = +hy: cords along X at Z lattice and along Z at X lattice.
    {
        const float plane = std::abs(q.y - hy);
        best = std::min(best, cordDistance(plane, zLattice, xOutside, cordRadius));
        best = std::min(best, cordDistance(plane, xLattice, zOutside, cordRadius));
    }
    const float minScale = std::min(scale.x, std::min(scale.y, scale.z));
    return best * minScale;
}

BoundingSphere GoalNetDistanceFunction::getSphere(
    const Transformation& model, float bias) const {
    const glm::vec3 scale = safeAbsScale(model.scale);
    const float radius =
        glm::length(scale * (halfExtents + glm::vec3(cordRadius))) +
        std::max(bias, 0.0f);
    return BoundingSphere(model.translate, radius);
}
