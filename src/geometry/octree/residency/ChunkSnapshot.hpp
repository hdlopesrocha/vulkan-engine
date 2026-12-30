#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/residency/ChunkError.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkNodeRecord.hpp"
#include "src/geometry/octree/residency/ChunkPayloadKind.hpp"
#include "src/geometry/octree/residency/ChunkResult.hpp"

// Immutable, owning value snapshot of one chunk. It holds only detached data:
// no OctreeNode*, ChildBlock* or allocator index can ever escape the octree
// read lock inside a snapshot.
//
// OCTREE_GZIP snapshots carry canonical pre-order node records plus one
// aligned uint32 version entry per node (OctreeNode::version is explicitly
// retained; it is never silently discarded). SDFCMP01_NATIVE snapshots carry
// the exact native serializer bytes verbatim, with no gzip wrapper and no
// decode/re-encode conversion.
class ChunkSnapshot {
public:
    ChunkKey key;
    glm::vec3 cubeMin{0.0f};
    float cubeLength = 0.0f;
    std::uint64_t revision = 0;
    ChunkPayloadKind payloadKind = ChunkPayloadKind::OctreeGzip;
    std::uint32_t payloadVersion = 1;
    std::vector<ChunkNodeRecord> nodes;
    std::vector<std::uint32_t> nodeVersions;
    std::vector<std::uint8_t> nativeBytes;

    bool operator==(const ChunkSnapshot& other) const = default;

    // Validates bounds, topology, canonical pre-order reachability, version
    // metadata and (for SDFCMP01_NATIVE) the complete native document through
    // SdfCompressedSerializer::deserialize.
    ChunkError validate() const;

    std::uint64_t nodeCount() const { return nodes.size(); }
    std::uint64_t estimatedBytes() const;

    static ChunkResult createEmpty(const ChunkKey& key,
                                   const glm::vec3& cubeMin, float cubeLength,
                                   std::uint64_t revision,
                                   ChunkSnapshot& out);
    static ChunkResult createNative(const ChunkKey& key,
                                    const glm::vec3& cubeMin, float cubeLength,
                                    std::uint64_t revision,
                                    const std::vector<std::uint8_t>& bytes,
                                    ChunkSnapshot& out);
};
