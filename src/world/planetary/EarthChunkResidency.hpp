#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/animation/PlanetaryCameraTrajectory.hpp"
#include "src/core/planetary/PlanetaryFrameSystem.hpp"
#include "src/geometry/octree/residency/ChunkPriority.hpp"
#include "src/geometry/octree/residency/ChunkResidencyConfig.hpp"
#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"
#include "src/geometry/octree/residency/ChunkStore.hpp"
#include "src/world/planetary/EarthQuiescenceGate.hpp"
#include "src/world/planetary/EarthTerrainOctree.hpp"

class MemoryBudgetController;

// Camera-driven Earth chunk residency on top of the existing
// ChunkResidencyManager, ChunkStore, ChunkPager and OCTREE_GZIP codec. Chunk
// cells are dyadic Earth-fixed cubes under the Earth stable body world id;
// they are paged to disk, detached when distant/clean and re-attached from
// disk with identical node fields and versions (persistent region content is
// never regenerated). Predictive registration around Task-01 camera trajectory
// samples lets upcoming regions page in asynchronously before they are needed.
// No parallel residency manager or chunk format exists.
class EarthChunkResidency {
public:
    EarthChunkResidency(EarthTerrainOctree& earth, std::string storeRoot,
                        const ChunkResidencyConfig& config = {},
                        MemoryBudgetController* memoryBudget = nullptr);
    ~EarthChunkResidency();

    EarthChunkResidency(const EarthChunkResidency&) = delete;
    EarthChunkResidency& operator=(const EarthChunkResidency&) = delete;

    ChunkResult init(std::string* error = nullptr);
    bool initialized() const { return initialized_; }
    void shutdown();

    const std::string& storeRoot() const { return storeRoot_; }
    const ChunkStoreManifest& manifest() const;
    EarthTerrainOctree& earth() { return earth_; }
    const EarthTerrainOctree& earth() const { return earth_; }
    ChunkStore& store();
    const ChunkStore& store() const;
    ChunkResidencyManager& manager();
    const ChunkResidencyManager& manager() const;
    EarthQuiescenceGate& gate() { return *gate_; }
    const ChunkResidencyConfig& config() const { return config_; }

    // Stable dyadic chunk key helpers on the manifest's Earth-fixed lattice.
    ChunkKey keyForCell(const glm::vec3& cubeMin, std::uint32_t chunkLevel) const;
    ChunkKey keyForChunkAtPoint(const glm::vec3& earthLocal,
                                std::uint32_t chunkLevel) const;
    bool chunkBounds(const ChunkKey& key, glm::vec3& cubeMin,
                     float& cubeLength) const;

    // Finds surface chunk nodes at `chunkLevel` in the live persistent octree
    // sorted by distance to the Earth-fixed camera.
    std::vector<ChunkKey> discoverSurfaceChunks(
        const glm::vec3& cameraEarthLocal, std::uint32_t chunkLevel,
        std::size_t maxCount) const;

    // Registers chunks near the camera (existing surface chunks first, then
    // persisted chunks around the sub-camera surface point) in priority order.
    std::vector<ChunkKey> registerNearbyChunks(
        const glm::vec3& cameraEarthLocal, std::uint32_t chunkLevel,
        std::size_t maxCount, std::size_t* outNewlyRegistered = nullptr);

    // Predictive registration along a Task-01 camera trajectory: evaluates
    // the trajectory at deterministic samples in [startTime, startTime+horizon]
    // in Earth-fixed coordinates and registers persisted/available chunks
    // around the predicted sub-surface points. Returns registered keys in
    // chronological prediction order (no duplicate keys).
    std::vector<ChunkKey> registerPredictedTrajectoryChunks(
        const PlanetaryCameraTrajectory& trajectory,
        const PlanetaryFrameSystem& frames, double startTimeSeconds,
        double horizonSeconds, int sampleCount, std::uint32_t chunkLevel,
        std::size_t maxCount, std::size_t* outNewRegistrations = nullptr);

    // Registers chunks around arbitrary predicted Earth-fixed camera points
    // (used by animation/tests and the planner). Returns keys ordered by
    // distance to the nearest prediction.
    std::vector<ChunkKey> registerPredictedChunks(
        const std::vector<glm::vec3>& predictedEarthLocal,
        std::uint32_t chunkLevel, std::size_t maxCount,
        std::size_t* outNewRegistrations = nullptr);

    // Refreshes camera distances, saves/pages out distant clean chunks, pages
    // in nearby persisted chunks, and prefetches chunks along the optional
    // predicted trajectory positions. Non-blocking: disk workers run in the
    // existing pager.
    ChunkResult updateCamera(const glm::vec3& cameraEarthLocal,
                             float pageInDistanceMeters,
                             float pageOutDistanceMeters,
                             std::uint32_t maxPageInPerUpdate = 2,
                             std::uint32_t maxPageOutPerUpdate = 2,
                             const std::vector<glm::vec3>& predictedEarthLocal = {});

    ChunkResult requestSave(const ChunkKey& key,
                            ChunkPriority priority = ChunkPriority::Normal);
    ChunkResult requestPageIn(const ChunkKey& key,
                              ChunkPriority priority = ChunkPriority::Normal,
                              std::uint64_t* outTicket = nullptr);
    ChunkResult requestPageOut(const ChunkKey& key,
                               std::uint64_t* outRequestId = nullptr);
    ChunkResult poll();
    ChunkResult maintenance();

    bool saveChunkAndWait(const ChunkKey& key, int timeoutMs = 10000);
    bool pageOutChunkAndWait(const ChunkKey& key, int timeoutMs = 10000);
    bool pageInChunkAndWait(const ChunkKey& key, int timeoutMs = 10000);

    bool record(const ChunkKey& key, ChunkResidencyRecord& out) const;
    std::vector<ChunkResidencyRecord> records() const;
    ChunkResidencyDiagnostics diagnostics() const;
    std::size_t registeredCount() const;

private:
    static ChunkStoreManifest::Spec makeManifestSpec(
        const EarthTerrainOctree& earth);
    float chunkDistanceToCamera(const ChunkResidencyRecord& record,
                                const glm::vec3& camera) const;
    std::vector<ChunkKey> persistedChunksNearPoint(
        const glm::vec3& earthLocal, std::uint32_t chunkLevel) const;

    EarthTerrainOctree& earth_;
    std::string storeRoot_;
    ChunkResidencyConfig config_;
    std::shared_ptr<ChunkStore> store_;
    std::unique_ptr<EarthQuiescenceGate> gate_;
    std::unique_ptr<ChunkResidencyManager> manager_;
    MemoryBudgetController* memoryBudget_ = nullptr;
    bool initialized_ = false;
};
