#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/text/GlyphContour.hpp"

// Vector outline of one glyph in em units, with the original line/quadratic/
// cubic segments preserved. distance() computes the accurate signed distance
// to those curves (nonzero winding, negative inside), and finalize() builds the
// tiny flattened winding cache used only for the inside/outside test.
namespace text {

class GlyphOutline {
public:
    std::vector<GlyphContour> contours;
    glm::vec2 min{0.0f};
    glm::vec2 max{0.0f};
    // Horizontal advance in em units (from the font metrics, not the outline).
    float advanceEm = 0.0f;

    bool empty() const { return contours.empty(); }
    glm::vec2 center() const { return (min + max) * 0.5f; }
    glm::vec2 halfExtent() const { return glm::max((max - min) * 0.5f, glm::vec2(0.0f)); }

    // Recomputes min/max from the curve control points (a conservative bound
    // for the curves themselves) and invalidates the winding cache.
    void updateBounds();
    // updateBounds() + flatten the contours used by windingNumber().
    void finalize();

    // Signed distance to the outline in em units. Negative inside.
    float distance(const glm::vec2& p) const;
    // Nonzero winding number (font fill rule).
    int windingNumber(const glm::vec2& p) const;

private:
    void ensureWinding() const;
    mutable std::vector<std::vector<glm::vec2>> m_windingContours;
    mutable bool m_windingDirty = true;
};

} // namespace text
