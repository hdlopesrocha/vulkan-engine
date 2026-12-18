#include "src/geometry/text/GlyphDistanceFunction.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

namespace text {

GlyphDistanceFunction::GlyphDistanceFunction(
    std::shared_ptr<const GlyphOutline> outline,
    glm::vec2 outlineCenterEm,
    const Transformation& model,
    float halfDepthLocal,
    float bias)
    : SignedDistanceFunction(model.translate, model),
      m_outline(std::move(outline)),
      m_outlineCenterEm(outlineCenterEm),
      m_halfDepthLocal(std::max(halfDepthLocal, 0.0f)) {
    if (m_outline) {
        m_localHalfExtent = glm::max(m_outline->halfExtent(), glm::vec2(0.0f));
    }
    const glm::vec3 s = glm::max(glm::abs(model.scale), glm::vec3(1.0e-4f));
    const glm::mat3 r = glm::mat3_cast(model.quaternion);
    const glm::mat3 ar(glm::vec3(std::abs(r[0].x), std::abs(r[0].y), std::abs(r[0].z)),
                       glm::vec3(std::abs(r[1].x), std::abs(r[1].y), std::abs(r[1].z)),
                       glm::vec3(std::abs(r[2].x), std::abs(r[2].y), std::abs(r[2].z)));
    const glm::vec3 localHalf(m_localHalfExtent.x * s.x,
                              m_localHalfExtent.y * s.y,
                              m_halfDepthLocal * s.z);
    const glm::vec3 worldHalf = ar * localHalf;
    const glm::vec3 pad(glm::max(bias, 0.0f));
    m_bounds = BoundingBox(m_center - worldHalf - pad, m_center + worldHalf + pad);
    m_sphere = BoundingSphere(m_center, glm::length(worldHalf) + std::max(bias, 0.0f));
}

float GlyphDistanceFunction::distance(const glm::vec3& p) const {
    if (!m_outline) return 1.0e5f;
    const glm::vec3 s = glm::max(glm::abs(m_model.scale), glm::vec3(1.0e-4f));
    const glm::vec3 local = glm::inverse(m_model.quaternion) * (p - m_center);
    const glm::vec3 q = local / s;

    const float d2 = m_outline->distance(glm::vec2(q.x, q.y) + m_outlineCenterEm) *
                     std::min(s.x, s.y);
    const float dz = (std::abs(q.z) - m_halfDepthLocal) * s.z;
    const float outside = std::max(std::max(d2, dz), 0.0f);
    const float inside = std::min(std::max(d2, dz), 0.0f);
    return outside + inside;
}

ContainmentType GlyphDistanceFunction::check(const BoundingCube& cube) const {
    return m_bounds.test(cube);
}

bool GlyphDistanceFunction::isContained(const BoundingCube& cube) const {
    return cube.contains(m_bounds);
}

BoundingSphere GlyphDistanceFunction::getSphere(const Transformation&, float bias) const {
    return BoundingSphere(m_sphere.center, m_sphere.radius + std::max(bias, 0.0f));
}

} // namespace text
