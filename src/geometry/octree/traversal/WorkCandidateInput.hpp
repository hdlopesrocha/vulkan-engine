#pragma once

#include <cstdint>

#include "src/geometry/octree/traversal/CellPriorityInput.hpp"
#include "src/geometry/octree/traversal/WorkClass.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"

// Value input for registering one schedulable cell/node. The cell carries
// Task B bounds/detail/Morton/IDs/readiness/LOD scale; scheduler resets and
// owns its fairnessAgeBucket before Task B evaluation. Parent identity is an
// optional scheduling hierarchy association (canonical descendant cell same
// layer), not a pointer or rendering visibility transition.
struct WorkCandidateInput {
    CellPriorityInput cell;
    bool hasParent = false;
    WorkIdentity parent;
    WorkClass workClass = WorkClass::Node;
    std::uint32_t estimatedCostUnits = 1u;
    bool expandable = false;
};
