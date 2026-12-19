#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>

#include <vulkan/vulkan.h>

#include "src/render/gpu/resources/Buffer.hpp"

class VulkanApp;

// Dedicated offline Vulkan frame capture: per-frame offscreen color + depth
// targets (swapchain format / D32) and a bounded host-visible staging ring.
// Rendering does not acquire or present a swapchain image. Each ring slot has
// its own command pool/buffer and fence; the main thread records and submits
// full scene composites (scene passes are recorded through the existing
// SceneRenderer/preRenderPass with render-extent override), then polls
// completed fences and hands completed readbacks to the encoder worker. A
// staging slot is never reset or overwritten until its fence signaled and the
// worker released it.
class OfflineFrameCapture {
public:
    static constexpr uint32_t kMaxSlots = 3; // matches MAX_FRAMES_IN_FLIGHT

    struct Config {
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t ringSize = kMaxSlots;
    };

    struct CompletedFrame {
        uint32_t slot = 0;
        uint32_t outputFrameIndex = 0; // project frame index of output frame
        uint32_t outputOrdinal = 0;    // 0-based export frame ordinal
        uint32_t sampleIndex = 0;
        uint32_t sampleCount = 1;
        // 0 = normal frame, 1 = crossfade outgoing shot, 2 = crossfade incoming
        // shot. The controller blends 1+2 host-side before queuing one encoder job.
        uint32_t subpass = 0;
        double timestampSeconds = 0.0;
        double renderSeconds = 0.0;
        double readbackSeconds = 0.0;
    };

    OfflineFrameCapture();
    ~OfflineFrameCapture();

    OfflineFrameCapture(const OfflineFrameCapture&) = delete;
    OfflineFrameCapture& operator=(const OfflineFrameCapture&) = delete;

    // Creates the offscreen targets and staging ring. Must be called after the
    // scene targets have been resized to the same extent.
    bool create(VulkanApp* app, const Config& config, std::string* error);
    void destroy(VulkanApp* app);
    bool valid() const { return created_; }

    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }
    uint32_t ringSize() const { return ringSize_; }
    VkFormat colorFormat() const { return colorFormat_; }

    // Waits until `slot` has no outstanding fence and its staging buffer has
    // been released by the encoder worker. Returns false when cancelled.
    bool acquireSlot(VulkanApp* app, uint32_t slot,
                     const std::function<bool()>& shouldCancel,
                     std::string* error);

    // Begins a command buffer for the slot and records the documented layout
    // barriers for the offline color/depth targets. Returns VK_NULL_HANDLE on
    // failure; the caller then records dynamic rendering on the color/depth
    // views and the complete scene composite before calling submitSlot().
    VkCommandBuffer beginRecord(VulkanApp* app, uint32_t slot, std::string* error);
    VkImageView colorView(uint32_t slot) const;
    VkImageView depthView(uint32_t slot) const;

    // Records the color->TRANSFER_SRC barrier and image->staging copy, ends and
    // submits the command buffer with pending frame-graph waits, and marks the
    // slot in flight. `meta` identifies the submitted output/sample.
    bool submitSlot(VulkanApp* app, uint32_t slot, const CompletedFrame& meta,
                    double recordSeconds, std::string* error);

    // Non-blocking poll for the oldest in-flight submission. When its fence has
    // signaled, applies tracked layout updates, runs deferred fence callbacks
    // and returns its metadata. The staging buffer remains readable until
    // releaseStaging() is called by the worker.
    bool pollCompleted(VulkanApp* app, CompletedFrame& out);

    // Staging buffer view valid between pollCompleted() and releaseStaging().
    const uint8_t* stagingData(uint32_t slot) const;
    size_t stagingSize(uint32_t slot) const;

    // Thread-safe: called by the encoder worker after it copied the staging
    // pixels (or failed to). Makes the slot available for reuse.
    void releaseStaging(uint32_t slot);

    uint32_t pendingSubmissions() const;
    bool isSlotInUse(uint32_t slot) const;
    bool hasPendingSubmission() const { return !pendingOrder_.empty(); }
    // Wait until all submitted frames have completed (fences signaled) but do
    // not release staging buffers (worker still drains them).
    void waitForAllSubmissions(VulkanApp* app);

private:
    struct Slot {
        VkImage colorImage = VK_NULL_HANDLE;
        VmaAllocation colorAllocation = VK_NULL_HANDLE;
        VkDeviceMemory colorMemory = VK_NULL_HANDLE;
        VkImageView colorView = VK_NULL_HANDLE;
        VkImage depthImage = VK_NULL_HANDLE;
        VmaAllocation depthAllocation = VK_NULL_HANDLE;
        VkDeviceMemory depthMemory = VK_NULL_HANDLE;
        VkImageView depthView = VK_NULL_HANDLE;
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        Buffer staging{};
        size_t stagingBytes = 0;
        bool fencePending = false;
        bool stagingBusy = false;
        bool recordOpen = false;
        CompletedFrame meta{};
        double submitTimeSeconds = 0.0;
    };

    bool createSlot(VulkanApp* app, uint32_t index, std::string* error);
    void destroySlot(VulkanApp* app, uint32_t index);
    void destroySlotResources(VulkanApp* app, Slot& slot);

    bool created_ = false;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    uint32_t ringSize_ = kMaxSlots;
    VkFormat colorFormat_ = VK_FORMAT_UNDEFINED;
    std::array<Slot, kMaxSlots> slots_{};
    std::deque<uint32_t> pendingOrder_;
    mutable std::mutex stateMutex_;
    std::condition_variable stateCv_;
};
