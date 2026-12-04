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
    static constexpr uint32_t kQueryCount = 24;
    static constexpr uint32_t kFramesInFlight = 3;

    struct Times {
        float depthPrepass = 0.0f;
        float sky = 0.0f;
        float solidDraw = 0.0f;
        float vegetation = 0.0f;
        float water = 0.0f;
        float postProcess = 0.0f;
        float imgui = 0.0f;
        float sdf = 0.0f;
        float sdfCpu = 0.0f;
        // Octree split intervals: traversal (slots 0/1) and shading (2/3).
        // octreeMarch is their sum for the compact UI/log column; gpuTotal
        // uses traversal plus the solid pass (which contains shading, so the
        // shading interval is not added twice).
        float octreeTraversal = 0.0f;
        float octreeShading = 0.0f;
        float octreeMarch = 0.0f;
        float cpuUpdate = 0.0f;
        float cpuRecord = 0.0f;
        float fps = 0.0f;

        float gpuTotal() const {
            return octreeTraversal + depthPrepass + sky + solidDraw + vegetation +
                   water + sdf + postProcess + imgui;
        }
    };

    ~GpuProfiler();

    void create(VulkanApp* app);
    void destroy(VulkanApp* app);

    bool enabled() const { return enabled_; }
    void setEnabled(bool enabled) { enabled_ = enabled; }

    // Command-buffer helpers. No-ops when profiling is disabled or the frame
    // pool was not created.
    void resetSlot(VkCommandBuffer cmd, uint32_t frame, uint32_t first,
                   uint32_t count);
    void markTop(VkCommandBuffer cmd, uint32_t frame, uint32_t slot);
    void markBottom(VkCommandBuffer cmd, uint32_t frame, uint32_t slot);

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
    bool enabled_ = true;
    Times times_;
};

} // namespace app
