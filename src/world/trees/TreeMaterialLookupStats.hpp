#pragma once

#include <cstddef>

namespace tree {

// Caller-owned per-query diagnostics for TreeMaterialBrush. No shared mutable
// counters live in the brush; paint() never touches these.
struct TreeMaterialLookupStats {
    std::size_t visitedNodes = 0;
    std::size_t candidateCapsules = 0;
    std::size_t evaluatedCapsules = 0;
};

}  // namespace tree
