# `src/render/passes/weather/` API

## `class SurfaceWaterSim` (`SurfaceWaterSim.hpp`)

```cpp
static constexpr size_t kMaxRegionNodes = 262144;

struct TimestampRecorder {
    void* context = nullptr;
    void (*markTop)(void* ctx, VkCommandBuffer cmd, uint32_t slot) = nullptr;
    void (*markBottom)(void* ctx, VkCommandBuffer cmd, uint32_t slot) = nullptr;
};
struct FrameConfig {
    SurfaceWaterParams params{};
    std::vector<SurfaceWaterTile> tiles;
    bool tilesDirty = true;
    bool groundBake = false;
    bool enabled = true;
    float dt = 0.0f;
    VkBuffer windBuffer = VK_NULL_HANDLE;
    TimestampRecorder timestamps{};
};

void init(VulkanApp* app);
void destroy(VulkanApp* app);
bool configure(uint32_t poolTilesX, uint32_t poolTilesZ, uint32_t tileCells);
void uploadRegion(const std::vector<OctreeGpuNode>& nodes);
void dispatch(VkCommandBuffer cmd, const FrameConfig& cfg);
bool ready() const;
VkBuffer mainBuffer() const;
VkBuffer impactsBuffer() const;
uint32_t cellsWordOffset() const; uint32_t cellCount() const;
uint32_t poolTilesX() const; uint32_t poolTilesZ() const;
uint32_t tileCells() const; VkDeviceSize mainBufferBytes() const;
```

Compute descriptor layout: binding 0 main buffer, 1 scratch, 2 rain particles, 3 impacts, 4..9 flattened world-SDF octree tables (shared `WorldSdf.glsl`), 10 stats, 27 shared `WindFieldBlock` UBO. Timestamp slots: ground 32/33, rain 34/35, accumulate 36/37, redistribute 38/39.
