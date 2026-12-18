#pragma once

#include <cstdint>

#include "src/world/trees/TreeParameters.hpp"

namespace tree {

// Stable generation-configuration identifier used by model/atlas caches. The
// hash mixes explicit integer/float fields (never raw struct bytes), so padding
// cannot make it unstable.
struct TreeGenerationConfig {
    std::uint64_t hash = 0;

    bool operator==(const TreeGenerationConfig&) const = default;
};

TreeGenerationConfig treeGenerationConfig(const TreeParameters& params);

} // namespace tree
