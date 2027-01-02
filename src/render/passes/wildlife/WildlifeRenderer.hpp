#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/world/wildlife/WildlifePaletteSlot.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeSpeciesProfile.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomy.hpp"

class WildlifeGroundProvider;

// CPU-side wildlife rendering path integrated with the existing shared
// dynamic-SDF body buffer (OctreeRaymarchRenderer setDynamicSdfBodiesOverride).
// It batches near/mid/far LOD procedural animal primitives by species and
// representation, performs distance/frustum culling, caps shared body records,
// reuses cached poses for unchanged stable animal ids and allocates no GPU
// resources or per-animal buffers. Simulation state is never owned here.
class WildlifeRenderer {
public:
    struct Stats {
        std::uint32_t totalSnapshotAnimals = 0u;
        std::uint32_t visibleAnimals = 0u;
        std::uint32_t culledAnimals = 0u;
        std::uint32_t nearLodAnimals = 0u;
        std::uint32_t midLodAnimals = 0u;
        std::uint32_t farLodAnimals = 0u;
        std::uint32_t aggregateMarkers = 0u;
        std::uint32_t bodyCount = 0u;
        std::uint32_t updatedAnimals = 0u;
        std::uint32_t reusedAnimals = 0u;
        std::uint32_t capSkippedAnimals = 0u;
        // Number of visible non-aggregate animals whose (cheap) procedural
        // pose was evaluated this frame (culled/capped animals are not solved).
        std::uint32_t poseSolves = 0u;

        // Task 05 terrain-ground diagnostics (constant-time counters; verbose
        // logging is gated). Planar contacts are Task 04 support-plane
        // fallback; terrain contacts are backed by a real provider sample.
        std::uint32_t groundQueries = 0u;
        std::uint32_t groundQuerySuccess = 0u;
        std::uint32_t groundQueryFailures = 0u;
        std::uint32_t duplicateGroundQueriesSaved = 0u;
        std::uint32_t planarContacts = 0u;
        std::uint32_t terrainContacts = 0u;
        std::uint32_t midTangentContacts = 0u;
        std::uint32_t invalidTargets = 0u;
        std::uint32_t unreachableTargets = 0u;
        std::uint32_t solverIterations = 0u;
        std::uint32_t jointLimitClamps = 0u;
        std::uint32_t jointLimitViolations = 0u;
        float maxSegmentLengthError = 0.0f;
        std::uint32_t contactChanges = 0u;
        std::uint32_t cacheFastPathReuses = 0u;
        std::uint32_t cachePoseHashReuses = 0u;
        std::uint32_t cacheInvalidations = 0u;
        std::uint32_t nearGroundQueries = 0u;
        std::uint32_t midGroundQueries = 0u;
        std::uint32_t farGroundQueries = 0u;
        std::uint32_t aggregateGroundQueries = 0u;
        std::uint32_t terrainContactAnimals = 0u;
        std::uint32_t planarFallbackAnimals = 0u;
        bool groundProviderActive = false;
    };

    // Optional anatomyOverrides (same indexing as profiles) replaces the
    // catalogue-resolved anatomy for tests/tools while profile flags are still
    // applied; the effective anatomy content hash participates in the pose
    // cache signature.
    void build(const WildlifeRenderSnapshot& snapshot,
               const std::vector<WildlifeSpeciesProfile>& profiles,
               const glm::mat4& viewProj, const glm::vec3& cameraPosition,
               std::vector<DynamicSdfBodyGpu>& outBodies,
               const std::vector<WildlifeSpeciesAnatomy>*
                   anatomyOverrides = nullptr,
               const WildlifeGroundProvider* groundProvider = nullptr);

    // Resolves one profile RGB palette slot with finite [0,1] sanitization
    // (falls back to the slot's default colour only for non-finite values).
    static glm::vec3 resolvePaletteColor(const WildlifeSpeciesProfile& profile,
                                         WildlifePaletteSlot slot);

    const Stats& stats() const { return stats_; }
    // Measured CPU pose-cache memory diagnostics (sum of cached body-vector
    // capacities in bytes and current cached animal entry count).
    std::size_t bodyCacheCapacityBytes() const;
    std::size_t poseCacheEntryCount() const;
    void reset();

private:
    struct CachedPose {
        std::uint64_t signature = 0u;      // effective pose + shared inputs
        std::uint64_t inputSignature = 0u; // raw snapshot pose inputs fast path
        std::uint32_t contactMask = 0u;    // previous stance/contact state
        std::uint32_t terrainContactMask = 0u;
        std::vector<DynamicSdfBodyGpu> bodies;
    };
    std::unordered_map<std::uint64_t, CachedPose> poseCache_;
    Stats stats_;
};
