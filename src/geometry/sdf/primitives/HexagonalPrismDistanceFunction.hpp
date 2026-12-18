#pragma once

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

// Regular hexagonal prism in normalized local coordinates: a regular hexagon
// in XY with circumradius `radius` (vertices at 0/60/120/180/240/300 degrees,
// flat top and bottom edges), extruded along local Z from -halfDepth to
// +halfDepth. The model scale maps local coordinates to world units;
// non-uniform scale is accounted for by scaling the local distance by the
// smallest safe scale axis.
class HexagonalPrismDistanceFunction : public SignedDistanceFunction {
public:
    float radius = 1.0f;
    float halfDepth = 1.0f;

    HexagonalPrismDistanceFunction(float radius = 1.0f, float halfDepth = 1.0f,
                                   const Transformation &model = Transformation(),
                                   float bias = 0.0f);
    virtual ~HexagonalPrismDistanceFunction() = default;

    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;
};
