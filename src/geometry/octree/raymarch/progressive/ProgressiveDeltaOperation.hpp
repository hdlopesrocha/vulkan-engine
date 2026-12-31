#pragma once

#include <cstdint>

#include "src/geometry/octree/raymarch/progressive/ProgressiveDeltaOperationKind.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"

// One deterministic logical operation in a NodeSetDelta transition script.
// Operations are ordered: ReplaceDirectChildGroup for the parent, then
// InsertChildRecord for exact surface children in CUBE_CORNERS slot order.
struct ProgressiveDeltaOperation {
    ProgressiveDeltaOperationKind kind =
        ProgressiveDeltaOperationKind::ReplaceDirectChildGroup;
    WorkIdentity identity;
    std::int32_t slot = -1;

    bool operator==(const ProgressiveDeltaOperation&) const = default;
    bool operator!=(const ProgressiveDeltaOperation&) const = default;
};
