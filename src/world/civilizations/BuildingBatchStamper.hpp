#pragma once

#include "src/geometry/octree/Octree.hpp"
#include "src/world/civilizations/BuildingStampBatchRequest.hpp"
#include "src/world/civilizations/BuildingStampBatchResult.hpp"

// Deterministic single-root batch preflight/stamping. preflight() validates
// every document/transform/bounds/budget and computes the aggregate world
// bounds and enclosing root cube without touching an octree. stamp()
// preflights first, then configures/resets the target root once and stamps
// every item through ModelDocument::stampInto() without resetting again.
class BuildingBatchStamper {
public:
    static BuildingStampBatchResult preflight(
        const BuildingStampBatchRequest& request);

    static BuildingStampBatchResult stamp(
        Octree& octree, Octree::OctreeNodeDataHandler& updateHandler,
        Octree::OctreeNodeDataHandler& deleteHandler,
        const BuildingStampBatchRequest& request);
};
