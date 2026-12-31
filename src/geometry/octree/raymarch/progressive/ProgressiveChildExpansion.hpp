#pragma once

#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveChildGroup.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNode.hpp"

// One exact direct-child expansion input for deterministic batched Task D
// expansion. The group identifies its canonical parent; directChildRecords
// carry the exact immutable child values captured for that parent.
struct ProgressiveChildExpansion {
    ProgressiveChildGroup group;
    std::vector<ProgressiveNode> directChildRecords;
};
