#pragma once

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

// Rounded-rectangle stadium roof canopy: a flat annulus between an outer and
// inner rounded rectangle, extruded to a finite slab thickness. The zero set
// is exact for the CSG ring/extrusion; the returned field is conservative and
// 1-Lipschitz, negative inside the slab and positive outside (including the
// central roof opening). Bounds are finite and conservative.
class StadiumRoofDistanceFunction : public SignedDistanceFunction {
public:
    glm::vec2 outerHalfExtents{1.0f, 1.0f};
    float outerCornerRadius = 0.0f;
    glm::vec2 innerHalfExtents{0.7f, 0.7f};
    float innerCornerRadius = 0.0f;
    float halfThickness = 0.25f;

    StadiumRoofDistanceFunction(const glm::vec2& outerHalfExtents_,
                                float outerCornerRadius_,
                                const glm::vec2& innerHalfExtents_,
                                float innerCornerRadius_,
                                float halfThickness_,
                                const Transformation& model = Transformation(),
                                float bias = 0.0f);

    float distance(const glm::vec3& p) const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;
};
