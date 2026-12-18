#pragma once

#include "src/geometry/sdf/core/SignedDistance2D.hpp"

// Normalized 2D vesica piscis (lens) profile. The shape is the intersection of
// two circles of radius `radius` centered at (-offset, 0) and (+offset, 0).
// It is therefore oriented vertically: the lens is symmetric about both axes,
// with its height along Y (half-height sqrt(radius^2 - offset^2)) and its
// width along X (half-width radius - offset). Used by revolve/extrude solids;
// the wrapper model supplies the world size.
class Vesica2DDistanceFunction : public SignedDistance2D {
public:
    Vesica2DDistanceFunction(float radius = 1.0f, float offset = 0.5f);

    float distance(const glm::vec2 &p) const override;
    float maxRadius() const override;

    float radius() const;
    float offset() const;

private:
    float m_radius = 1.0f;
    float m_offset = 0.5f;
};
