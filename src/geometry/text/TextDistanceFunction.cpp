#include "src/geometry/text/TextDistanceFunction.hpp"

#include <algorithm>

namespace text {

TextDistanceFunction::TextDistanceFunction(
    std::vector<std::unique_ptr<GlyphDistanceFunction>> glyphs)
    : glyphs_(std::move(glyphs)) {
    std::vector<const SignedDistanceFunction*> fields;
    fields.reserve(glyphs_.size());
    for (const auto& glyph : glyphs_) {
        if (glyph) fields.push_back(glyph.get());
    }
    union_ = std::make_unique<MultiUnionDistanceFunction>(std::move(fields));
    m_center = union_->getCenter();
    m_sphere = union_->getSphere(Transformation(), 0.0f);

    // Tight bounds: union of the per-glyph world AABBs. Each glyph keeps its
    // own bounding volume, so spatial rejection never has to use the looser
    // circumscribed spheres.
    if (glyphs_.empty()) {
        m_bounds = BoundingBox(glm::vec3(0.0f), glm::vec3(0.0f));
    } else {
        glm::vec3 mn = glyphs_.front()->bounds().getMin();
        glm::vec3 mx = glyphs_.front()->bounds().getMax();
        for (const auto& glyph : glyphs_) {
            if (!glyph) continue;
            mn = glm::min(mn, glyph->bounds().getMin());
            mx = glm::max(mx, glyph->bounds().getMax());
        }
        m_bounds = BoundingBox(mn, mx);
    }
    m_center = m_bounds.getCenter();
    m_sphere = BoundingSphere(m_center, glm::length(m_bounds.getLength()) * 0.5f);
}

float TextDistanceFunction::distance(const glm::vec3& p) const {
    // The union evaluates the exact minimum over the glyphs (it prunes only
    // with each glyph's own AABB lower bound, which is value-exact for these
    // exact primitives).
    return union_->distance(p);
}

ContainmentType TextDistanceFunction::check(const BoundingCube& cube) const {
    bool intersects = false;
    for (const auto& glyph : glyphs_) {
        if (!glyph) continue;
        switch (glyph->bounds().test(cube)) {
            case ContainmentType::Contains: return ContainmentType::Contains;
            case ContainmentType::Intersects: intersects = true; break;
            case ContainmentType::Disjoint: break;
        }
    }
    return intersects ? ContainmentType::Intersects : ContainmentType::Disjoint;
}

bool TextDistanceFunction::isContained(const BoundingCube& cube) const {
    for (const auto& glyph : glyphs_) {
        if (!glyph || !cube.contains(glyph->bounds())) return false;
    }
    return true;
}

glm::vec3 TextDistanceFunction::getCenter() const { return m_center; }

BoundingSphere TextDistanceFunction::getSphere(const Transformation&, float bias) const {
    return BoundingSphere(m_sphere.center, m_sphere.radius + std::max(bias, 0.0f));
}

} // namespace text
