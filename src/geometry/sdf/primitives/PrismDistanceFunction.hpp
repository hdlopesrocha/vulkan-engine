#pragma once

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

// Generic regular prism with `sides` (>= 3) sides in normalized local
// coordinates: a regular polygon in XY with circumradius `radius` (vertices at
// k * 2*pi/sides, first vertex on +X), extruded along local Z from -halfDepth
// to +halfDepth. The 2D regular-polygon distance is exact and evaluated in O(1)
// by symmetry folding; the model scale maps local coordinates to world units,
// with non-uniform scale accounted for by scaling the local distance by the
// smallest safe scale axis.
class PrismDistanceFunction : public SignedDistanceFunction {
public:
    int sides = 6;
    float radius = 1.0f;
    float halfDepth = 1.0f;

    PrismDistanceFunction(int sides_ = 6, float radius_ = 1.0f, float halfDepth_ = 1.0f,
                          const Transformation &model = Transformation(), float bias = 0.0f);
    virtual ~PrismDistanceFunction() = default;

    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;
};
