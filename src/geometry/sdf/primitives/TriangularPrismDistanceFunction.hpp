#pragma once

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

// Regular triangular prism in normalized local coordinates: an equilateral
// triangle in XY with circumradius `radius` (one vertex pointing +Y, vertices
// at 90/210/330 degrees), extruded along local Z from -halfDepth to +halfDepth.
// The model scale maps local coordinates to world units; non-uniform scale is
// accounted for by scaling the local distance by the smallest safe scale axis.
class TriangularPrismDistanceFunction : public SignedDistanceFunction {
public:
    float radius = 1.0f;
    float halfDepth = 1.0f;

    TriangularPrismDistanceFunction(float radius = 1.0f, float halfDepth = 1.0f,
                                    const Transformation &model = Transformation(),
                                    float bias = 0.0f);
    virtual ~TriangularPrismDistanceFunction() = default;

    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;
};
