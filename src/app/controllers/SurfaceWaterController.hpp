#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "src/render/gpu/ssbo/SurfaceWaterGpu.hpp"
#include "src/render/passes/weather/SurfaceWaterSim.hpp"

class OctreeRaymarchRenderer;
class VulkanApp;
class World;

namespace app { class GpuProfiler; }

namespace weather {
struct PrecipitationSettings;
struct SurfaceWaterSettings;
}
struct CloudDynamicsSettings;

namespace app {

// App-side coordinator for the sparse world-space surface-water simulation.
// Owns the SurfaceWaterSim service, maintains the toroidal tile-pool window
// around the camera (independent of octree chunks/LOD), builds the flattened
// world-SDF region table for the active terrain layer when the window or
// terrain revision changes, and produces the per-frame params/tile headers.
class SurfaceWaterController {
public:
    SurfaceWaterController();
    ~SurfaceWaterController();

    SurfaceWaterController(const SurfaceWaterController&) = delete;
    SurfaceWaterController& operator=(const SurfaceWaterController&) = delete;

    // Main-thread preparation. Ensures the sim/buffers, updates the sparse
    // tile window and region table, and stores this frame's FrameConfig.
    // `simulate=false` (deterministic offline drawing) still uploads the
    // current params/headers and performs ground bakes but skips the physics
    // step.
    void prepare(VulkanApp* app, World* world, OctreeRaymarchRenderer* octree,
                 const glm::vec3& cameraPos, float dtSeconds, double sceneTime,
                 const weather::SurfaceWaterSettings& settings,
                 const weather::PrecipitationSettings& precip,
                 VkBuffer windBuffer, bool simulate,
                 GpuProfiler* profiler = nullptr, uint32_t frameIndex = 0,
                 const CloudDynamicsSettings* dynamics = nullptr);

    // Records the prepared config into `cmd` (live solid command buffer or
    // offline single-time command buffer).
    void record(VkCommandBuffer cmd);

    // Drops the prepared-but-not-yet-recorded frame config. Called when a
    // frame has no valid prepare (scene transition/loading or no sky pass) so
    // a previous frame's config, including its timestamp frame-slot context,
    // can never record into the new frame's command buffer.
    void cancelPending();

    // Marks the terrain SDF as edited: next prepare rebuilds the region table
    // and resamples ground while preserving dynamic water fields.
    void notifyTerrainChanged() { terrainDirty_ = true; }

    // Deterministic offline reset: re-bakes ground and clears dynamic water on
    // the next prepare.
    void resetForDeterministicRender() { resetRequested_ = true; }

    void shutdown(VulkanApp* app);

    bool enabled() const { return lastEnabled_; }
    VkBuffer mainBuffer() const { return sim_ ? sim_->mainBuffer() : VK_NULL_HANDLE; }
    bool ready() const { return sim_ && sim_->ready(); }

    // SkyUniform tail values (grid/layout/visual/weather) for the current frame.
    glm::vec4 gridUniform() const { return skyGrid_; }
    glm::vec4 layoutUniform() const { return skyLayout_; }
    glm::vec4 visualUniform() const { return skyVisual_; }
    glm::vec4 weatherUniform() const { return skyWeather_; }

private:
    struct SlotState {
        int32_t coordX = 0;
        int32_t coordY = 0;
        uint32_t generation = 0;
    };

    void resetSlots(uint32_t flags);
    bool rebuildRegion(World* world, uint32_t poolTilesX, uint32_t poolTilesZ,
                       uint32_t tileCells, float cellSize, int32_t minTileX,
                       int32_t minTileZ);

    std::unique_ptr<SurfaceWaterSim> sim_;
    OctreeRaymarchRenderer* boundRenderer_ = nullptr;
    bool initialized_ = false;
    bool shutdownDone_ = false;

    std::vector<SlotState> slots_;
    std::vector<SurfaceWaterTile> tiles_;
    uint32_t generationCounter_ = 1;
    uint32_t poolTilesX_ = 0;
    uint32_t poolTilesZ_ = 0;
    uint32_t tileCells_ = 0;
    float cellSize_ = 0.0f;
    float lastCellSize_ = -1.0f;
    int32_t lastMinTileX_ = INT32_MIN;
    int32_t lastMinTileZ_ = INT32_MIN;
    uint32_t terrainVersion_ = 0;
    bool terrainDirty_ = true;
    bool tilesAllocated_ = false;
    bool resetRequested_ = false;
    bool groundBakePending_ = true;
    bool tilesDirtyPending_ = true;
    float regionMinY_ = -100.0f;
    float regionMaxY_ = 200.0f;
    bool regionBuilt_ = false;
    const void* boundLayer_ = nullptr;
    const void* boundOctree_ = nullptr;
    uint64_t bufferRevision_ = 0;
    uint64_t boundBufferRevision_ = 0;

    SurfaceWaterSim::FrameConfig pending_{};
    bool hasPending_ = false;
    bool lastEnabled_ = false;
    glm::vec4 skyGrid_{0.0f};
    glm::vec4 skyLayout_{0.0f};
    glm::vec4 skyVisual_{0.0f};
    glm::vec4 skyWeather_{0.0f};
    double simTime_ = 0.0;
    struct TimestampContext {
        GpuProfiler* profiler = nullptr;
        uint32_t frameIndex = 0;
    } timestampContext_;
};

} // namespace app
