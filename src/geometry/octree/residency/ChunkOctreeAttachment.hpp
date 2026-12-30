#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkResult.hpp"
#include "src/geometry/octree/residency/ChunkSnapshot.hpp"

class Octree;

// Transactional octree chunk attachment/detachment helper. Callers must hold
// Octree::treeMutex exclusively for attachLocked/detachLocked (the manager
// enforces this lock discipline); probe takes the shared lock internally and
// never receives a residency-manager metadata lock.
class ChunkOctreeAttachment {
public:
    struct Measure {
        std::uint64_t nodes = 0;
        std::uint64_t childBlocks = 0;
        std::uint64_t logicalBytes = 0;
    };

    // Read-only probe used for registration/diagnostics: resolves the target
    // chunk cell, reports existence/root status and measures the subtree.
    static ChunkResult probe(Octree& tree, const ChunkKey& key,
                             const glm::vec3& cubeMin, float cubeLength,
                             bool& exists, bool& isRoot, Measure& measure);

    // Caller holds Octree::treeMutex exclusively. Validates the complete
    // detached subtree before mutating, clears the parent child link, releases
    // the subtree through the existing ownership APIs and reports its logical
    // object counts. Does not call reclaimEmptySlabs() itself.
    static ChunkResult detachLocked(Octree& tree, const ChunkKey& key,
                                    const glm::vec3& cubeMin, float cubeLength,
                                    Measure& removed);

    // Caller holds Octree::treeMutex exclusively. Stages all fresh nodes and
    // child blocks and restores exact fields/versions before publishing the
    // parent child link last. Any failure rolls back every staged allocation;
    // no partial subtree is ever linked into the tree.
    static ChunkResult attachLocked(Octree& tree, const ChunkKey& key,
                                    const glm::vec3& cubeMin, float cubeLength,
                                    const ChunkSnapshot& snapshot,
                                    Measure& attached);
};
