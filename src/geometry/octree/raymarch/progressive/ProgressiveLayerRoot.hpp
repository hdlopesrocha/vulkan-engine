#pragma once

#include <cstdint>

#include "src/geometry/octree/traversal/WorkIdentity.hpp"

// One represented layer root: stable node identity, stable layer id and
// existing renderer kind (0 = Solid, 1 = Water). The conservative surface AABB
// is derived deterministically by the table bridge from represented records
// and fallback cells, matching existing table-builder semantics.
struct ProgressiveLayerRoot {
    WorkIdentity identity;
    std::int32_t layerId = 0;
    std::uint32_t rendererKind = 0u;  // 0 solid, 1 water

    bool operator==(const ProgressiveLayerRoot&) const = default;
    bool operator!=(const ProgressiveLayerRoot&) const = default;
};
