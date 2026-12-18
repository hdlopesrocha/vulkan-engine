#pragma once

#include <memory>
#include <vector>

#include "src/geometry/sdf/operations/MultiUnionDistanceFunction.hpp"
#include "src/geometry/text/GlyphDistanceFunction.hpp"

// One logical text object whose glyphs stay independent SDF volumes. The class
// owns the glyph fields and builds a MultiUnionDistanceFunction over them, so
// distance queries see the exact minimum of overlapping glyphs while the BVH
// rejects glyphs whose own AABB cannot contribute. check()/isContained() use
// each glyph's tight world AABB directly.
namespace text {

class TextDistanceFunction : public SignedDistanceFunction {
public:
    explicit TextDistanceFunction(
        std::vector<std::unique_ptr<GlyphDistanceFunction>> glyphs);

    float distance(const glm::vec3& p) const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;
    glm::vec3 getCenter() const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;

    const std::vector<std::unique_ptr<GlyphDistanceFunction>>& glyphs() const {
        return glyphs_;
    }
    size_t glyphCount() const { return glyphs_.size(); }
    // Tight union of the glyph AABBs (MultiUnion's own bounds use the
    // circumscribed glyph spheres, so they are only a distance-query
    // acceleration structure).
    const BoundingBox& bounds() const { return m_bounds; }

private:
    std::vector<std::unique_ptr<GlyphDistanceFunction>> glyphs_;
    std::unique_ptr<MultiUnionDistanceFunction> union_;
    BoundingBox m_bounds;
};

} // namespace text
