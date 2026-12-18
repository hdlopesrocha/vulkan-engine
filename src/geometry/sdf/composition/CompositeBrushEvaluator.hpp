#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

#include "src/geometry/sdf/composition/BrushPrimitiveFactory.hpp"
#include "src/geometry/sdf/composition/BrushSdfFunctionBundle.hpp"
#include "src/geometry/sdf/composition/CompositeBrush.hpp"

// Recursive CPU evaluator. Every primitive is constructed once (with its
// existing SDF class and effect wrapper) and then sampled at each query point;
// nested operations are evaluated in operand order and folded with the same
// conventions as the existing GLSL combinators.
class CompositeBrushEvaluator {
public:
    CompositeBrushEvaluator(const CompositeBrush& brush,
                            SvgShapeLoader loader = nullptr);

    float evaluate(const glm::vec3& p) const;
    bool valid() const { return valid_; }
    const BoundingSphere& bounds() const { return bounds_; }

private:
    float evaluateOperand(const BrushOperand& operand, const glm::vec3& p,
                          uint32_t depth) const;

    const CompositeBrush& brush_;
    std::vector<BrushSdfFunctionBundle> functions_;
    BoundingSphere bounds_{};
    bool valid_ = false;
};
