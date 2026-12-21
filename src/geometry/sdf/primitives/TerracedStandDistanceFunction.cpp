#include "src/geometry/sdf/primitives/TerracedStandDistanceFunction.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/geometry/sdf/primitives/StadiumBowlDistanceFunction.hpp"

namespace {

constexpr float kMinExtent = 1.0e-4f;

glm::vec3 safeAbsScale(const glm::vec3& scale) {
    return glm::max(glm::abs(scale), glm::vec3(kMinExtent));
}

} // namespace

TerracedStandDistanceFunction::TerracedStandDistanceFunction(
    const glm::vec2& innerHalfExtents_, float innerCornerRadius_,
    int rowCount_, float treadDepth_, float rowHeight_, float baseHeight_,
    const Transformation& model, float bias)
    : SignedDistanceFunction(model.translate, model) {
    innerHalfExtents = glm::max(glm::abs(innerHalfExtents_),
                                glm::vec2(kMinExtent));
    innerCornerRadius = std::clamp(
        innerCornerRadius_, 0.0f,
        std::min(innerHalfExtents.x, innerHalfExtents.y));
    rowCount = std::clamp(rowCount_, 0, 256);
    treadDepth = std::max(treadDepth_, kMinExtent);
    rowHeight = std::max(rowHeight_, kMinExtent);
    baseHeight = baseHeight_;
    m_sphere = getSphere(model, bias);
    m_center = m_sphere.center;
}

float TerracedStandDistanceFunction::totalDepth() const {
    return static_cast<float>(rowCount) * treadDepth;
}

float TerracedStandDistanceFunction::topHeight() const {
    return baseHeight + static_cast<float>(rowCount) * rowHeight;
}

float TerracedStandDistanceFunction::distance(const glm::vec3& p) const {
    if (rowCount <= 0) return 1.0e6f;
    const glm::vec3 scale = safeAbsScale(m_model.scale);
    glm::vec3 local = glm::inverse(m_model.quaternion) * (p - m_model.translate);
    local /= scale;

    // Radial offset from the inner rounded-rectangle footprint. Negative in
    // the pitch-side void, zero at the first riser, increasing outward.
    const float q = StadiumBowlDistanceFunction::roundedBox2D(
        glm::vec2(local.x, local.z), innerHalfExtents, innerCornerRadius);
    const float y = local.y;

    float best = std::numeric_limits<float>::max();
    for (int row = 0; row < rowCount; ++row) {
        const float q0 = static_cast<float>(row) * treadDepth;
        const float q1 = q0 + treadDepth;
        const float top = baseHeight +
                          static_cast<float>(row + 1) * rowHeight;

        const float cx = 0.5f * (q0 + q1);
        const float hx = 0.5f * (q1 - q0);
        const float cy = 0.5f * (baseHeight + top);
        const float hy = 0.5f * (top - baseHeight);

        const float dx = std::abs(q - cx) - hx;
        const float dy = std::abs(y - cy) - hy;
        const float d = std::sqrt(std::max(dx, 0.0f) * std::max(dx, 0.0f) +
                                  std::max(dy, 0.0f) * std::max(dy, 0.0f)) +
                        std::min(std::max(dx, dy), 0.0f);
        best = std::min(best, d);
    }
    const float minScale = std::min(scale.x, std::min(scale.y, scale.z));
    return best * minScale;
}

BoundingSphere TerracedStandDistanceFunction::getSphere(
    const Transformation& model, float bias) const {
    const glm::vec3 scale = safeAbsScale(model.scale);
    const float depth = totalDepth();
    const float height = static_cast<float>(rowCount) * rowHeight;
    const glm::vec3 localExtent(innerHalfExtents.x + depth,
                                0.5f * std::max(height, 0.0f),
                                innerHalfExtents.y + depth);
    const glm::vec3 localCenter(0.0f, baseHeight + 0.5f * height, 0.0f);
    const glm::vec3 worldCenter =
        model.translate + model.quaternion * (scale * localCenter);
    const float radius = glm::length(scale * localExtent) +
                         std::max(bias, 0.0f);
    return BoundingSphere(worldCenter, radius);
}
