#pragma once

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

// Finite football goal net: a union of thin capsules forming a cord grid on
// the back, two side and top faces of a rectangular goal volume.
//
// Local geometry is centred on the model origin with half extents
// (halfWidth along X, halfHeight along Y, halfDepth along Z). The front face
// at z = -halfDepth is open. Cords lie on z = +halfDepth, x = +/-halfWidth and
// y = +halfHeight; each face has both perpendicular cord directions with
// finite lattice endpoints clamped to the face bounds (no wrap-around).
// Cord radius and spacing are local units; the returned conservative distance
// is negative inside any cord and positive in the open net cells and outside
// the volume. Bounds enclose the full goal box plus cord radius and are finite.
class GoalNetDistanceFunction : public SignedDistanceFunction {
public:
    glm::vec3 halfExtents{1.0f, 0.5f, 0.5f};
    float cordRadius = 0.02f;
    float cellSize = 0.25f;

    GoalNetDistanceFunction(const glm::vec3& halfExtents_,
                            float cordRadius_,
                            float cellSize_,
                            const Transformation& model = Transformation(),
                            float bias = 0.0f);

    float distance(const glm::vec3& p) const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;
};
