#pragma once

#include <vulkan/vulkan.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/geometry/octree/topology/OctreeTopologyTypes.hpp"
#include "src/render/gpu/resources/Buffer.hpp"
#include "src/render/gpu/ssbo/SurfaceWaterGpu.hpp"

class VulkanApp;

// GPU compute service for the sparse world-space surface-water simulation and
// GPU raindrop collision. Owns persistent buffers (main sparse tile pool,
// scratch Jacobi copy, rain particles, quantised impacts, stats, flattened
// world-SDF region tables) and four compute pipelines:
//   SurfaceWaterGround      (on demand: new tiles / terrain edits)
//   RainParticles           (respawn, gravity/wind integration, SDF collision)
//   SurfaceWaterAccumulate  (impacts + rainfall, wetness, evaporation/drainage)
//   SurfaceWaterRedistribute (8-neighbour donor-limited mass-conserving flux)
//
// No per-frame allocations and no CPU readbacks occur in the steady state.
class SurfaceWaterSim {
public:
    static constexpr size_t kMaxRegionNodes = 262144;

    // Optional GPU timestamp callback sink (implemented by the app-layer
    // GpuProfiler wrapper so this render service stays free of app includes).
    struct TimestampRecorder {
        void* context = nullptr;
        void (*markTop)(void* ctx, VkCommandBuffer cmd, uint32_t slot) = nullptr;
        void (*markBottom)(void* ctx, VkCommandBuffer cmd, uint32_t slot) = nullptr;
    };

    struct FrameConfig {
        SurfaceWaterParams params{};
        std::vector<SurfaceWaterTile> tiles; // poolTilesX * poolTilesZ
        bool tilesDirty = true;              // upload header block this frame
        bool groundBake = false;             // dispatch ground-resample pass
        bool enabled = true;
        float dt = 0.0f;
        VkBuffer windBuffer = VK_NULL_HANDLE; // shared WindFieldBlock (320 B)
        TimestampRecorder timestamps{};
    };

    void init(VulkanApp* app);
    void destroy(VulkanApp* app);

    // (Re)allocates cell-dependent buffers when the pool/grid shape changes.
    // Returns true when buffers were recreated.
    bool configure(uint32_t poolTilesX, uint32_t poolTilesZ, uint32_t tileCells);

    // Uploads the flattened world-SDF region table (same node layout and
    // set-0 bindings 4..9 as ParticlePhysicsSim / WorldSdf.glsl).
    void uploadRegion(const std::vector<OctreeGpuNode>& nodes);

    // Records this frame's compute passes into `cmd` (graphics queue, before
    // any dynamic rendering scope). Adds all required Synchronization2
    // barriers (host/transfer -> compute, compute -> compute, compute ->
    // fragment shading).
    void dispatch(VkCommandBuffer cmd, const FrameConfig& cfg);

    bool ready() const { return initialized_ && main_.buffer != VK_NULL_HANDLE; }
    VkBuffer mainBuffer() const { return main_.buffer; }
    VkBuffer impactsBuffer() const { return impacts_.buffer; }
    uint32_t cellsWordOffset() const { return cellsWordOffset_; }
    uint32_t cellCount() const { return cellCount_; }
    uint32_t poolTilesX() const { return poolTilesX_; }
    uint32_t poolTilesZ() const { return poolTilesZ_; }
    uint32_t tileCells() const { return tileCells_; }
    VkDeviceSize mainBufferBytes() const { return mainBytes_; }

private:
    void createDescriptorLayout();
    void createPipelines();
    void allocateCellBuffers();
    void destroyCellBuffers(VulkanApp* app);
    void ensureSdfTables(size_t nodeCount);
    void writeDescriptors();
    void computeBarrier(VkCommandBuffer cmd) const;
    static void transferToComputeBarrier(VkCommandBuffer cmd);
    static void computeToFragmentBarrier(VkCommandBuffer cmd);

    VulkanApp* app_ = nullptr;
    bool initialized_ = false;
    bool buffersReady_ = false;

    VkDescriptorSetLayout descLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descPool_ = VK_NULL_HANDLE;
    VkDescriptorSet descSet_ = VK_NULL_HANDLE;
    VkPipeline groundPipeline_ = VK_NULL_HANDLE;
    VkPipeline rainPipeline_ = VK_NULL_HANDLE;
    VkPipeline accumulatePipeline_ = VK_NULL_HANDLE;
    VkPipeline redistributePipeline_ = VK_NULL_HANDLE;

    uint32_t poolTilesX_ = 16;
    uint32_t poolTilesZ_ = 16;
    uint32_t tileCells_ = 16;
    uint32_t cellsWordOffset_ = 0;
    uint32_t cellCount_ = 0;
    VkDeviceSize mainBytes_ = 0;
    VkDeviceSize scratchBytes_ = 0;
    VkDeviceSize impactsBytes_ = 0;

    Buffer main_{};
    Buffer scratch_{};
    Buffer rain_{};
    Buffer impacts_{};
    Buffer stats_{};
    Buffer dummyWind_{};
    Buffer spare_{};

    Buffer bSdf0_{}, bSdf1_{}, bCube_{}, bMeta_{}, bChild03_{}, bChild47_{};
    size_t nodeCap_ = 0;
    VkBuffer boundWind_ = VK_NULL_HANDLE;
};
