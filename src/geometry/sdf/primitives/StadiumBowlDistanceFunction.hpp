#pragma once

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

// Rounded-rectangle stadium bowl / facade ring.
//
// Geometry: a ring between two concentric rounded rectangles in the local XZ
// plane, extruded from -halfHeight to +halfHeight along local Y. The 2D
// rounded-box distance is exact; the ring difference max(outer, -inner) and
// the extrusion are conservative 1-Lipschitz CSG combinations, so the result
// is negative inside the solid wall, positive outside (including the open
// interior) and safe for sphere tracing / octree classification.
//
// Model scale maps local units to world units; the returned distance is
// multiplied by the smallest absolute scale component (conservative for
// non-uniform scale). Bounds are finite and conservative.
class StadiumBowlDistanceFunction : public SignedDistanceFunction {
public:
    glm::vec2 outerHalfExtents{1.0f, 1.0f};
    float outerCornerRadius = 0.0f;
    glm::vec2 innerHalfExtents{0.75f, 0.75f};
    float innerCornerRadius = 0.0f;
    float halfHeight = 0.5f;

    StadiumBowlDistanceFunction(const glm::vec2& outerHalfExtents_,
                                float outerCornerRadius_,
                                const glm::vec2& innerHalfExtents_,
                                float innerCornerRadius_,
                                float halfHeight_,
                                const Transformation& model = Transformation(),
                                float bias = 0.0f);

    float distance(const glm::vec3& p) const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;

    // Exact 2D signed distance to an axis-aligned rounded rectangle centred
    // on the origin in XZ (negative inside). Shared by the bowl, roof and
    // terraced-stand fields.
    static float roundedBox2D(const glm::vec2& p, const glm::vec2& halfExtents,
                              float cornerRadius);
};
