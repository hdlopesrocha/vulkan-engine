#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/types/SurfaceMappingMode.hpp"
#include "src/render/gpu/resources/Buffer.hpp"

class Octree;
class Settings;
class VulkanApp;
struct UniformObject;

// Owns the CPU parameterization preprocessing, incremental caches, GPU
// mapping buffers and runtime diagnostics for the three surface texture mapping
// algorithms. Triplanar needs no data and stays on the original path; SDF
// Surface-Following and Smoothed Geodesic Splines publish compact bounded
// seed/chart tables in storage buffers bound at set 0 bindings 42..44. Both
// non-triplanar tables can be published together when different materials
// select different per-material modes.
class SurfaceMappingManager {
public:
    struct Stats {
        // Per-material non-triplanar algorithm bitmask currently requested.
        uint32_t requestedModes = 0;
        uint64_t revision = 0;
        bool building = false;
        bool ready = false;
        bool cacheValid = false;
        double lastGenerationMs = 0.0;
        double averageGenerationMs = 0.0;
        uint64_t buildCount = 0;
        uint64_t discards = 0;
        uint32_t fullBuilds = 0;
        uint32_t incrementalBuilds = 0;
        bool lastBuildIncremental = false;
        uint64_t cpuSdfEvals = 0;
        uint32_t activeSeeds = 0;
        uint32_t validSeeds = 0;
        uint32_t invalidSeeds = 0;
        uint32_t seedEdges = 0;
        uint32_t activeCharts = 0;
        uint32_t validCharts = 0;
        uint32_t invalidCharts = 0;
        uint32_t acceptedSeeds = 0;
        uint32_t rejectedSeeds = 0;
        uint32_t acceptedCharts = 0;
        uint32_t rejectedCharts = 0;
        uint64_t dataBytes = 0;
        uint64_t gridBytes = 0;
        uint64_t statsBytes = 0;
        uint64_t dataWords = 0;
        uint64_t gridCells = 0;
        // Optional GPU counters (atomic SSBO, enabled by VULKAN_SURFACE_MAPPING_STATS).
        uint64_t gpuSdfEvals = 0;
        uint64_t gpuWalkSteps = 0;
        uint64_t gpuSeedCandidates = 0;
        uint64_t gpuWalkFailures = 0;
        uint64_t gpuChartEvals = 0;
        uint64_t gpuInverseIterations = 0;
        uint64_t gpuInverseValid = 0;
        uint64_t gpuValidHits = 0;
        uint64_t gpuInvalidHits = 0;
        uint64_t gpuFallbackHits = 0;
        uint64_t gpuOverlapCandidates = 0;
        uint64_t gpuChartRejects = 0;
        uint64_t gpuTextureFetches = 0;
        uint64_t gpuWalkStarted = 0;
        uint64_t gpuWalkInitFails = 0;
        uint64_t gpuWalkStepSdfFails = 0;
        uint64_t gpuWalkNonfiniteFails = 0;
        uint64_t gpuWalkSharpFails = 0;
        uint64_t gpuWalkMaxWalkFails = 0;
        uint64_t gpuWalkConvergeFails = 0;
        bool gpuStatsEnabled = false;
    };

    SurfaceMappingManager();
    ~SurfaceMappingManager();
    SurfaceMappingManager(const SurfaceMappingManager&) = delete;
    SurfaceMappingManager& operator=(const SurfaceMappingManager&) = delete;

    // Creates the persistent dummy data/grid and stats buffers and resolves
    // the optional headless environment (VULKAN_SURFACE_MAPPING_STATS).
    bool initialize(VulkanApp* app, Settings* settings);
    void shutdown(VulkanApp* app);

    // Bitmask of algorithms required by the current material table using
    // surfaceMappingModeBit(mode): bit 1 = SDF Surface-Following, bit 2 =
    // Smoothed Geodesic Splines (bit 0 Triplanar is data-free and ignored).
    // Cached tables are published/kept for every requested mode; dropping a
    // bit removes its published data.
    void setRequestedModes(uint32_t modeMask);

    // Snapshot the active Solid octree layers and schedule preprocessing for
    // every requested non-triplanar algorithm. `fullRebuild` clears cached
    // charts; otherwise the dirty world AABB is used for incremental
    // invalidation/rebuild.
    void notifySceneRevision(
        uint64_t revision, bool fullRebuild, bool hasDirty,
        const glm::vec3& dirtyMin, const glm::vec3& dirtyMax,
        const std::vector<std::shared_ptr<Octree>>& solidOctrees);

    // Phase 5 residency invalidation: atomically supersede any in-flight
    // preprocessing future (generation mismatch), invalidate cached revisions
    // and snapshot the supplied live trees for a fresh full rebuild. CPU-only;
    // never waits for the background future.
    void invalidateSceneContent(
        const std::vector<std::shared_ptr<Octree>>& solidOctrees);

    // Per-frame pump: consumes finished background builds with
    // revision/generation/requested-mode checks, republishes combined tables
    // when the requested mode mask/caches change and starts the next pending
    // requested-mode build.
    void update(VulkanApp* app, const glm::vec3& cameraPos);

    // Fill the appended scene-UBO mapping fields. Safe when no mapping table
    // is published (counts are zero and the shader takes the untouched
    // Triplanar fast path).
    void applyToUniformObject(UniformObject& ubo) const;

    [[nodiscard]] bool buffersDirty() const;
    void clearBuffersDirty();
    [[nodiscard]] const Buffer& dataBuffer() const;
    [[nodiscard]] const Buffer& gridBuffer() const;
    [[nodiscard]] const Buffer& statsBuffer() const;
    [[nodiscard]] VkDeviceSize dataBufferSize() const;
    [[nodiscard]] VkDeviceSize gridBufferSize() const;
    [[nodiscard]] VkDeviceSize statsBufferSize() const;
    [[nodiscard]] bool readyForCapture() const;

    [[nodiscard]] const Stats& stats() const;
    void logStats(const char* tag) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
