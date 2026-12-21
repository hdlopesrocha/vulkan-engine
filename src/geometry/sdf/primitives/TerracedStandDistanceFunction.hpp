#pragma once

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

// Finite terraced stadium stand ring.
//
// The stand starts at a rounded-rectangle inner footprint (`innerHalfExtents`,
// `innerCornerRadius`) and extends outward through `rowCount` finite steps.
// Every step row is a solid concrete block from `baseHeight` up to
// `baseHeight + (row + 1) * rowHeight`, spanning the radial offset interval
// [row * treadDepth, (row + 1) * treadDepth] from the inner footprint. The
// offset coordinate is the exact 2D signed distance to the inner rounded box:
// inside the footprint it is negative, outside it is the radial distance.
//
// Evaluation takes the minimum box distance over the finite row cross-section
// in (offset, y). The zero set is the exact union of the finite steps; the
// returned value is a conservative 1-Lipschitz bound because the rounded-box
// distance is 1-Lipschitz and the box union is 1-Lipschitz in (offset, y).
// There is no infinite periodic extension outside the finite rows. Local Y is
// measured from the model origin (place the model at the stand base centre).
class TerracedStandDistanceFunction : public SignedDistanceFunction {
public:
    glm::vec2 innerHalfExtents{1.0f, 1.0f};
    float innerCornerRadius = 0.0f;
    int rowCount = 8;
    float treadDepth = 1.0f;
    float rowHeight = 0.5f;
    float baseHeight = 0.0f;

    TerracedStandDistanceFunction(const glm::vec2& innerHalfExtents_,
                                  float innerCornerRadius_,
                                  int rowCount_,
                                  float treadDepth_,
                                  float rowHeight_,
                                  float baseHeight_ = 0.0f,
                                  const Transformation& model = Transformation(),
                                  float bias = 0.0f);

    float distance(const glm::vec3& p) const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;

    float totalDepth() const;
    float topHeight() const;
};
