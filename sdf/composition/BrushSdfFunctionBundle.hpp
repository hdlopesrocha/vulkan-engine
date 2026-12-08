#pragma once

#include <memory>

#include "../core/SignedDistanceFunction.hpp"
#include "../../math/geometry/Transformation.hpp"

#include "BrushPrimitiveFactory.hpp"
#include "CompositePrimitive.hpp"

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
