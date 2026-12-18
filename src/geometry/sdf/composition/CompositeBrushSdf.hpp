#pragma once

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

#include "src/geometry/sdf/composition/BrushPrimitiveFactory.hpp"
#include "src/geometry/sdf/composition/CompositeBrushEvaluator.hpp"

// SignedDistanceFunction adapter so a recursive composition can be passed to
// the existing Octree::apply path wherever a single primitive brush was used.
class CompositeBrushSdf : public SignedDistanceFunction {
public:
    CompositeBrushSdf(const CompositeBrush& brush, SvgShapeLoader loader = nullptr);

    float distance(const glm::vec3& p) const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;
    const BoundingSphere& bounds() const { return evaluator_.bounds(); }

private:
    CompositeBrushEvaluator evaluator_;
};
