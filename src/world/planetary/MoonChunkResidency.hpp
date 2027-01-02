#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/residency/ChunkPriority.hpp"
#include "src/geometry/octree/residency/ChunkResidencyConfig.hpp"
#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"
#include "src/geometry/octree/residency/ChunkStore.hpp"
#include "src/world/planetary/MoonQuiescenceGate.hpp"
#include "src/world/planetary/MoonTerrainOctree.hpp"

class MemoryBudgetController;

// Camera-dependent lunar chunk residency on top of the existing
// ChunkResidencyManager, ChunkStore, ChunkPager and OCTREE_GZIP codec. Chunk
// cells are dyadic Moon-local cubes under the Moon stable body world id; they
// are paged to disk, detached when distant/clean and re-attached from disk
// with identical node fields and versions (the persistent node content is
// never regenerated). No parallel residency manager or chunk format exists.
class MoonChunkResidency {
public:
    MoonChunkResidency(MoonTerrainOctree& moon, std::string storeRoot,
                       const ChunkResidencyConfig& config = {},
                       MemoryBudgetController* memoryBudget = nullptr);
    ~MoonChunkResidency();

    MoonChunkResidency(const MoonChunkResidency&) = delete;
    MoonChunkResidency& operator=(const MoonChunkResidency&) = delete;

    // Creates the store manifest if absent (or opens and validates an
    // existing one for the same Moon world identity) and starts the manager.
    ChunkResult init(std::string* error = nullptr);
    bool initialized() const { return initialized_; }
    void shutdown();

    const std::string& storeRoot() const { return storeRoot_; }
    const ChunkStoreManifest& manifest() const;
    MoonTerrainOctree& moon() { return moon_; }
    const MoonTerrainOctree& moon() const { return moon_; }
    ChunkStore& store();
    const ChunkStore& store() const;
    ChunkResidencyManager& manager();
    const ChunkResidencyManager& manager() const;
    MoonQuiescenceGate& gate() { return *gate_; }
    const ChunkResidencyConfig& config() const { return config_; }

    // Stable dyadic chunk key helpers on the manifest's Moon-local lattice.
    ChunkKey keyForCell(const glm::vec3& cubeMin, std::uint32_t chunkLevel) const;
    ChunkKey keyForChunkAtPoint(const glm::vec3& moonLocal,
                                std::uint32_t chunkLevel) const;
    bool chunkBounds(const ChunkKey& key, glm::vec3& cubeMin,
                     float& cubeLength) const;

    // Finds surface chunk nodes at `chunkLevel` in the live persistent octree
    // sorted by distance to the Moon-local camera. These are the chunks the
    // current view actually needs; no max-resolution Moon-wide scan is made.
    std::vector<ChunkKey> discoverSurfaceChunks(
        const glm::vec3& cameraMoonLocal, std::uint32_t chunkLevel,
        std::size_t maxCount) const;

    // Registers chunks near the camera (existing surface chunks first, then
    // persisted chunks around the sub-camera surface point) and returns the
    // keys in priority order. Duplicate registration is ignored.
    std::vector<ChunkKey> registerNearbyChunks(
        const glm::vec3& cameraMoonLocal, std::uint32_t chunkLevel,
        std::size_t maxCount, std::size_t* outNewlyRegistered = nullptr);

    // Refreshes camera distances, requests page-in for nearby persisted
    // chunks, saves/pages out distant clean chunks according to the radii and
    // bounds, and polls completions. Non-blocking: disk workers run in the
    // existing pager.
    ChunkResult updateCamera(const glm::vec3& cameraMoonLocal,
                             float pageInDistanceMeters,
                             float pageOutDistanceMeters,
                             std::uint32_t maxPageInPerUpdate = 2,
                             std::uint32_t maxPageOutPerUpdate = 2);

    ChunkResult requestSave(const ChunkKey& key,
                            ChunkPriority priority = ChunkPriority::Normal);
    ChunkResult requestPageIn(const ChunkKey& key,
                              ChunkPriority priority = ChunkPriority::Normal,
                              std::uint64_t* outTicket = nullptr);
    ChunkResult requestPageOut(const ChunkKey& key,
                               std::uint64_t* outRequestId = nullptr);
    ChunkResult poll();
    ChunkResult maintenance();

    // Deterministic blocking convenience wrappers for tests/tools; poll the
    // existing asynchronous pager until the transition completes or the
    // bounded timeout expires. All heavy IO remains on pager workers.
    bool saveChunkAndWait(const ChunkKey& key, int timeoutMs = 10000);
    bool pageOutChunkAndWait(const ChunkKey& key, int timeoutMs = 10000);
    bool pageInChunkAndWait(const ChunkKey& key, int timeoutMs = 10000);

    bool record(const ChunkKey& key, ChunkResidencyRecord& out) const;
    std::vector<ChunkResidencyRecord> records() const;
    ChunkResidencyDiagnostics diagnostics() const;
    std::size_t registeredCount() const;

private:
    static ChunkStoreManifest::Spec makeManifestSpec(
        const MoonTerrainOctree& moon);
    float chunkDistanceToCamera(const ChunkResidencyRecord& record,
                                const glm::vec3& camera) const;

    MoonTerrainOctree& moon_;
    std::string storeRoot_;
    ChunkResidencyConfig config_;
    std::shared_ptr<ChunkStore> store_;
    std::unique_ptr<MoonQuiescenceGate> gate_;
    std::unique_ptr<ChunkResidencyManager> manager_;
    MemoryBudgetController* memoryBudget_ = nullptr;
    bool initialized_ = false;
};
