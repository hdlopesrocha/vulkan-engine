#pragma once

#include "src/geometry/sdf/composition/CompiledCompositeBrush.hpp"
#include "src/geometry/sdf/composition/CompositeBrushValidation.hpp"

// Safeguards are sized from actual buffer costs, not from an assumed tree
// shape: one instruction (20 B) + one stack slot per node. Deep nesting is
// supported up to this limit; the validator rejects anything beyond it.
inline constexpr uint32_t kMaxCompositeDepth = 64;
inline constexpr uint32_t kMaxCompositeSlots = 256;

CompositeBrushValidation validateCompositeBrush(const CompositeBrush& brush);
CompiledCompositeBrush compileCompositeBrush(const CompositeBrush& brush);
