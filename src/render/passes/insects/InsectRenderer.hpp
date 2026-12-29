#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/world/insects/InsectRenderSnapshot.hpp"
#include "src/world/insects/InvertebrateSpeciesProfile.hpp"

// CPU-side insect/pollinator/colony renderer integrated with the existing
// shared dynamic-SDF body stream (OctreeRaymarchRenderer::
// setDynamicSdfBodiesOverride). Batches near/mid/far LOD procedural insect
// primitives by species, performs distance/frustum culling, caps shared body
// records, reuses cached poses for unchanged stable ids and allocates no GPU
// resources or per-insect buffers. Simulation state is never owned here.
class InsectRenderer {
public:
    struct Stats {
        std::uint32_t totalSnapshotItems = 0u;
        std::uint32_t visibleItems = 0u;
        std::uint32_t culledItems = 0u;
        std::uint32_t nearLodItems = 0u;
        std::uint32_t midLodItems = 0u;
        std::uint32_t farLodItems = 0u;
        std::uint32_t colonyMarkers = 0u;
        std::uint32_t swarmMarkers = 0u;
        std::uint32_t bodyCount = 0u;
        std::uint32_t updatedItems = 0u;
        std::uint32_t reusedItems = 0u;
        std::uint32_t capSkippedItems = 0u;
    };

    void build(const InsectRenderSnapshot& snapshot,
               const std::vector<InvertebrateSpeciesProfile>& profiles,
               const glm::mat4& viewProj, const glm::vec3& cameraPosition,
               std::vector<DynamicSdfBodyGpu>& outBodies);

    const Stats& stats() const { return stats_; }
    void reset();

private:
    struct CachedPose {
        std::uint64_t signature = 0u;
        std::vector<DynamicSdfBodyGpu> bodies;
    };
    std::unordered_map<std::uint64_t, CachedPose> poseCache_;
    Stats stats_;
};
