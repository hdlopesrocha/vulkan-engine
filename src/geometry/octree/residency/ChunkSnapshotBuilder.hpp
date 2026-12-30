#pragma once

#include <atomic>
#include <cstdint>

#include <glm/glm.hpp>

#include "src/geometry/octree/residency/ChunkCodecOptions.hpp"
#include "src/geometry/octree/residency/ChunkResult.hpp"
#include "src/geometry/octree/residency/ChunkSnapshot.hpp"
#include "src/geometry/octree/residency/ChunkSource.hpp"

class Octree;

// Detached snapshot capture API. captureOctree acquires Octree::treeMutex in
// shared mode only to resolve the target chunk-cell subtree and copy complete
// node/material/LOD/version records into local pre-order records; it releases
// the lock before returning and never puts an OctreeNode* or ChildBlock* in the
// snapshot. Serialization/compression and disk IO happen later without the
// tree lock.
class ChunkSnapshotBuilder {
public:
    static ChunkResult captureOctree(
        const Octree& tree, const ChunkKey& key, const glm::vec3& cubeMin,
        float cubeLength, std::uint64_t revision,
        const ChunkCodecOptions& options, ChunkSnapshot& out,
        std::uint64_t* outLockHoldNanoseconds = nullptr,
        const std::atomic<bool>* cancel = nullptr);

    static ChunkResult snapshotFromSource(
        const ChunkSource& source, std::uint64_t revision,
        const ChunkCodecOptions& options, ChunkSnapshot& out,
        std::uint64_t* outLockHoldNanoseconds = nullptr,
        const std::atomic<bool>* cancel = nullptr);
};
