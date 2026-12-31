#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"

// Deterministic value binding between one Task C work identity and its exact
// Phase 5B chunk dependencies. No raw Octree/node/manager pointers are stored.
struct ProgressiveResidencyWorkRequest {
    WorkIdentity workIdentity;
    // baseCapture: root node identity to capture; refinement: parent node
    // identity whose direct children are captured.
    WorkIdentity parentIdentity;
    std::vector<ChunkKey> requiredChunks;
    // CUBE_CORNERS child-slot path from the octree root to parentIdentity.
    // Empty for root/base capture.
    std::vector<std::uint8_t> parentPath;
    std::uint32_t rendererKind = 0u;
    bool baseCapture = false;
};
