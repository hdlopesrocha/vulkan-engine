#pragma once

#include <memory>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/core/math/geometry/Transformation.hpp"

#include "src/geometry/sdf/composition/BrushPrimitiveFactory.hpp"
#include "src/geometry/sdf/composition/CompositePrimitive.hpp"

// Owns one primitive SDF plus its optional effect wrapper. The effect classes
// hold a reference to the primitive function, so the base must outlive it;
// member declaration order guarantees the reverse destruction order.
class BrushSdfFunctionBundle {
public:
    BrushSdfFunctionBundle(const CompositePrimitive& primitive,
                           const Transformation& model, float minSize,
                           SvgShapeLoader loader = nullptr);

    bool valid() const { return function_ != nullptr; }
    SignedDistanceFunction& function() { return *function_; }
    const SignedDistanceFunction& function() const { return *function_; }

private:
    std::unique_ptr<SignedDistanceFunction> base_;
    std::unique_ptr<SignedDistanceFunction> effect_;
    SignedDistanceFunction* function_ = nullptr;
};
