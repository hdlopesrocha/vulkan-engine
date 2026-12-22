#pragma once

#include <array>
#include <cstdint>

#include <vulkan/vulkan.h>

class VulkanApp;

namespace app {

// GPU timestamp profiler: owns the per-frame query pools, the readback and the
// stall attribution dump. MyApp only marks intervals and reads Times.
class GpuProfiler {
public:
    static constexpr uint32_t kQueryCount = 40;
    static constexpr uint32_t kFramesInFlight = 3;

    struct Times {
        // depthPrepass and water are retained for the Profiling widget's GPU
        // timing block, but the engine no longer records those intervals:
        // there is no depth prepass and no raster water pass, so readback
        // leaves both at 0. They are not part of GpuProfiler::gpuTotal().
        float depthPrepass = 0.0f;
        float sky = 0.0f;
        float solidDraw = 0.0f;
        float vegetation = 0.0f;
        float water = 0.0f;
        float postProcess = 0.0f;
        float imgui = 0.0f;
        float sdf = 0.0f;
        float sdfCpu = 0.0f;
        // Per-pass attribution intervals: video (20/21), cull (24/25), brush
        // preview (26/27), leaf cards (28/29) and tree impostors (30/31).
        // cards/impostors are recorded inside solidDraw, so gpuTotal() must not
        // add them a second time.
        float video = 0.0f;
        float cull = 0.0f;
        float brush = 0.0f;
        float cards = 0.0f;
        float impostors = 0.0f;
        // Octree split intervals: traversal (slots 0/1) and combined shading
        // (2/3). octreeMarch is their sum for the compact UI/log column;
        // gpuTotal uses traversal plus the solid pass (which contains shading,
        // so the shading interval is not added twice).
        float octreeTraversal = 0.0f;
        float octreeShading = 0.0f;
        // Split shading attribution (slots 4/5 solid, 6/7 water); subsets of
        // octreeShading/solidDraw and not added to gpuTotal() separately.
        float octreeSolidShade = 0.0f;
        float octreeWaterShade = 0.0f;
        float octreeMarch = 0.0f;
        // Sparse surface-water / GPU-rain compute passes (slots 32/33 ground
        // bake, 34/35 rain advect+collide, 36/37 accumulate, 38/39
        // redistribute). Recorded in the solid command buffer before shading;
        // surfaceWaterTotal is part of gpuTotal().
        float surfaceWaterGround = 0.0f;
        float surfaceWaterRain = 0.0f;
        float surfaceWaterAccumulate = 0.0f;
        float surfaceWaterRedistribute = 0.0f;
        float surfaceWaterTotal = 0.0f;
        float cpuUpdate = 0.0f;
        float cpuRecord = 0.0f;
        // T6 cpu_record sub-timers: main-thread buckets inside cpuRecord
        // (cull task join, UBO build, descriptor refresh, and the async pass
        // record/submit/join block that records the frame's layout transitions
        // and pipeline barriers). Attribution only; not part of gpuTotal().
        float cpuRecordCull = 0.0f;
        float cpuRecordUbo = 0.0f;
        float cpuRecordDesc = 0.0f;
        float cpuRecordBarrier = 0.0f;
        float fps = 0.0f;

        float gpuTotal() const {
            // cards/impostors are inside solidDraw and are deliberately not
            // added here; traversal is outside the solid CB and is.
            return octreeTraversal + sky + solidDraw + vegetation + sdf +
                   postProcess + imgui + cull + brush + video +
                   surfaceWaterTotal;
        }
    };

    ~GpuProfiler();

    void create(VulkanApp* app);
    void destroy(VulkanApp* app);

    bool enabled() const { return enabled_; }
    void setEnabled(bool enabled) { enabled_ = enabled; }

    // Command-buffer helpers. No-ops when profiling is disabled or the frame
    // pool was not created. Both boundaries use ALL_COMMANDS on the
    // Synchronization2 path so a start mark waits for prior work instead of
    // absorbing the previous frame's queue tail.
    void resetSlot(VkCommandBuffer cmd, uint32_t frame, uint32_t first,
                   uint32_t count);
    void markTop(VkCommandBuffer cmd, uint32_t frame, uint32_t slot);
    // The optional end stage lets a raster pass wait for its fragment output
    // instead of relying on ALL_COMMANDS timestamp placement. On this driver
    // a card draw's fragment tail was landing in the next interval; the
    // caller can name COLOR_ATTACHMENT_OUTPUT instead.
    void markBottom(VkCommandBuffer cmd, uint32_t frame, uint32_t slot,
                    VkPipelineStageFlags2 stage =
                        VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);

    // Main thread: consume the completed frame's timestamps.
    void readback(VulkanApp* app, uint32_t frame);

    Times& times() { return times_; }
    const Times& times() const { return times_; }

private:
    bool hasPool(uint32_t frame) const;
    void dumpStall(VulkanApp* app);

    VulkanApp* app_ = nullptr;
    std::array<VkQueryPool, kFramesInFlight> pools_{};
    std::array<bool, kFramesInFlight> ready_{};
    float timestampPeriod_ = 0.0f;
    // True when the device exposes core Vulkan 1.3 synchronization2 (the
    // engine requests the feature; this guards the modern timestamp path).
    bool sync2_ = false;
    bool enabled_ = true;
    Times times_;
};

} // namespace app
