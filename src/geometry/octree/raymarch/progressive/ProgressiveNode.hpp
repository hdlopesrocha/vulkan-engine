#pragma once

#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeRecord.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"

// Immutable represented node value: stable WorkIdentity (canonical Task A
// Morton + layer + work ID) plus exact copied record payload and cube bounds.
struct ProgressiveNode {
    WorkIdentity identity;
    ProgressiveNodeRecord record;

    bool operator==(const ProgressiveNode&) const = default;
    bool operator!=(const ProgressiveNode&) const = default;
};
