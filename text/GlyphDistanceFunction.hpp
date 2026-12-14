#pragma once

#include <memory>

#include <glm/glm.hpp>

#include "math/geometry/BoundingBox.hpp"
#include "math/geometry/Transformation.hpp"
#include "sdf/core/SignedDistanceFunction.hpp"
#include "text/GlyphOutline.hpp"

// CPU signed distance field of one extruded glyph. The 2D field is the exact
// distance to the original line/quadratic/cubic outline (negative inside,
// nonzero winding), and the 3D field uses the exact extruded-profile box
// combine:
//   d2   = outline distance in the local XY plane
//   dz   = |local z| - halfDepth
//   d    = max(d2, dz, 0) + min(max(d2, dz), 0)
// Extrusion runs along local Z, matching ExtrudeDistanceFunction and the text
// requirement that glyphs lie in XY. Local units are em; the model scale maps
// them to world metres.
//
// Each instance owns its own tight world AABB (rotated) and exposes it through
// bounds(); check()/isContained() use that AABB instead of the looser sphere so
// the octree and the text BVH reject glyphs independently.
namespace text {

class GlyphDistanceFunction : public SignedDistanceFunction {
public:
    GlyphDistanceFunction(std::shared_ptr<const GlyphOutline> outline,
                          glm::vec2 outlineCenterEm,
                          const Transformation& model,
                          float halfDepthLocal,
                          float bias = 0.0f);

    float distance(const glm::vec3& p) const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;

    const BoundingBox& bounds() const { return m_bounds; }
    const glm::vec2& localHalfExtent() const { return m_localHalfExtent; }
    float localHalfDepth() const { return m_halfDepthLocal; }
    const std::shared_ptr<const GlyphOutline>& outline() const { return m_outline; }
    glm::vec2 outlineCenterEm() const { return m_outlineCenterEm; }

private:
    std::shared_ptr<const GlyphOutline> m_outline;
    glm::vec2 m_outlineCenterEm{0.0f};
    glm::vec2 m_localHalfExtent{0.0f};
    float m_halfDepthLocal = 0.0f;
    BoundingBox m_bounds;
};

} // namespace text
