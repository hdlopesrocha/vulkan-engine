#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkSnapshot.hpp"

class Octree;

// Immutable registration descriptor for one chunk that can be captured for
// saving. An octree source holds a shared_ptr<Octree> so the owner stays alive
// while queued/active jobs exist; workers resolve the target subtree under the
// tree shared lock later and never retain a raw node pointer in a job.
// Native and synthetic-snapshot sources are supported for SDFCMP01 passthrough
// chunks, tests and benchmarks.
class ChunkSource {
public:
    enum class Kind : std::uint8_t {
        Octree = 0,
        NativeSdfCmp01 = 1,
        Snapshot = 2
    };

    static ChunkSource octree(const ChunkKey& key,
                              std::shared_ptr<Octree> tree,
                              const glm::vec3& cubeMin, float cubeLength);
    static ChunkSource nativeSdfCmp01(
        const ChunkKey& key, const glm::vec3& cubeMin, float cubeLength,
        std::shared_ptr<const std::vector<std::uint8_t>> nativeBytes);
    static ChunkSource snapshot(const ChunkKey& key,
                                const glm::vec3& cubeMin, float cubeLength,
                                std::shared_ptr<const ChunkSnapshot> snapshot);

    Kind kind() const { return kind_; }
    const ChunkKey& chunkKey() const { return key_; }
    glm::vec3 cubeMin() const { return cubeMin_; }
    float cubeLength() const { return cubeLength_; }
    const std::shared_ptr<Octree>& tree() const { return tree_; }
    const std::shared_ptr<const std::vector<std::uint8_t>>& nativeBytes() const {
        return nativeBytes_;
    }
    const std::shared_ptr<const ChunkSnapshot>& snapshot() const {
        return snapshot_;
    }
    bool valid() const;

private:
    ChunkSource() = default;
    Kind kind_ = Kind::Octree;
    ChunkKey key_;
    glm::vec3 cubeMin_{0.0f};
    float cubeLength_ = 0.0f;
    std::shared_ptr<Octree> tree_;
    std::shared_ptr<const std::vector<std::uint8_t>> nativeBytes_;
    std::shared_ptr<const ChunkSnapshot> snapshot_;
};
