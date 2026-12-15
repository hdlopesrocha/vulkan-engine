#pragma once

#include <memory>

#include <glm/glm.hpp>

#include "sdf/core/SignedDistance2D.hpp"
#include "text/GlyphOutline.hpp"

// 2D SignedDistance2D profile view of one finalized glyph outline, in em units
// centred on the outline's bounding-box centre. It lets the generic SDF revolve
// operation consume the same vector outline as other profiles: profile x is
// the radial coordinate (>= 0) and profile y is the axial coordinate, so a
// glyph symmetric across the vertical axis (for example X) sampled at x >= 0
// reproduces its right half around the axis. The outline is expected to be
// finalized (bounds + winding cache) before use; the profile only offsets and
// forwards distance queries and never replaces the outline with a mesh or a
// separate raster path.
namespace text {

class GlyphProfile2D : public SignedDistance2D {
public:
    GlyphProfile2D(std::shared_ptr<const GlyphOutline> outline,
                   glm::vec2 outlineCenterEm);
    float distance(const glm::vec2& p) const override;
    float maxRadius() const override;

    const std::shared_ptr<const GlyphOutline>& outline() const { return m_outline; }
    glm::vec2 centerEm() const { return m_centerEm; }
    glm::vec2 halfExtentEm() const { return m_halfExtentEm; }

private:
    std::shared_ptr<const GlyphOutline> m_outline;
    glm::vec2 m_centerEm{0.0f};
    glm::vec2 m_halfExtentEm{0.0f};
};

} // namespace text
