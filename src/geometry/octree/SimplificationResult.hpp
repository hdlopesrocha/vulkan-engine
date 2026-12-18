#pragma once

#include "src/geometry/octree/BrushTally.hpp"

// Result of attempting to simplify eight child nodes into their parent.
// `isSimplified` indicates whether simplification succeeded. `brushTally` is
// always filled (even when simplification is rejected): the parent's material
// aggregation is independent of the collapse decision.
struct SimplificationResult {
    bool isSimplified;
    BrushTally brushTally;
    SimplificationResult(bool simplified)
        : isSimplified(simplified) {
    }
};
