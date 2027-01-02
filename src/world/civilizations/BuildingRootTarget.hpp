#pragma once

#include <string>

#include "src/geometry/octree/Octree.hpp"

// Non-owning binding of one root group id/layer to a caller-owned Octree and
// its scene handlers. The caller owns the Octree and must keep it alive for
// the duration of the stamping call; each root group must bind to a distinct
// Octree instance so groups remain isolated.
struct BuildingRootTarget {
    std::string rootId;
    std::string layerId;
    Octree* octree = nullptr;
    Octree::OctreeNodeDataHandler updateHandler;
    Octree::OctreeNodeDataHandler deleteHandler;
};
