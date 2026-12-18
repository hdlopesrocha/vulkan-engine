#include "src/geometry/text/GlyphProfile2D.hpp"

#include <algorithm>

namespace text {

GlyphProfile2D::GlyphProfile2D(std::shared_ptr<const GlyphOutline> outline,
                               glm::vec2 outlineCenterEm)
    : m_outline(std::move(outline)), m_centerEm(outlineCenterEm) {
    if (m_outline) {
        m_halfExtentEm = glm::max(m_outline->halfExtent(), glm::vec2(0.0f));
    }
}

float GlyphProfile2D::distance(const glm::vec2& p) const {
    return m_outline ? m_outline->distance(p + m_centerEm) : 1.0e5f;
}

float GlyphProfile2D::maxRadius() const {
    return std::max(glm::length(m_halfExtentEm), 1.0e-4f);
}

} // namespace text
