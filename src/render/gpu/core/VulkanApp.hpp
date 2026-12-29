#pragma once
#include "src/core/math/geometry/Vertex.hpp"

#include "src/render/gpu/resources/Buffer.hpp"
#include "src/render/gpu/resources/StagingRingBuffer.hpp"

// Standard library includes first
#include <iostream>
#include <vector>
#include <list>
#include <string>
#include <stdexcept>
#include <memory>
#include <chrono>
#include <cstring>

#include <vulkan/vulkan.h>
#include <array>
#include <mutex>
#include <condition_variable>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <atomic>
#include <functional>

#include "src/render/gpu/core/vulkan.hpp"
#include "src/render/gpu/core/VulkanResourceManager.hpp"
#include "src/render/gpu/core/VmaContext.hpp"

// Forward declaration of ImGui's Vulkan backend init struct. Only VulkanApp.cpp
// includes the backend header; the class exposes helpers that fill it.
struct ImGui_ImplVulkan_InitInfo;

#include "src/render/gpu/core/GraphicsPipelineConfig.hpp"
#include "src/render/gpu/core/PendingLayoutUpdate.hpp"
#include "src/render/gpu/core/QueueSegment.hpp"
#include "src/render/gpu/core/MemoryHeapBudget.hpp"
#include "src/core/memory/GpuMemoryAccounting.hpp"
#include "src/render/gpu/pipeline/PipelinePriority.hpp"
#include "src/render/gpu/pipeline/PipelineStats.hpp"

class MemoryBudgetController;
class SceneDescriptorLayout;
class SceneQueues;
class PipelineManager;
class PipelineCacheStore;
class PipelineBinaryCache;

class VulkanApp {
    public:
        // Scene descriptor layouts/sets are owned by the application via
        // SceneDescriptorLayout. VulkanApp only forwards to them so it stays
        // agnostic about *what* is rendered. The derived app creates it in setup().
        // Declared as a forward reference here (defined in src/render/scene/) so this
        // header carries no compile-time dependency on renderer code.
        std::unique_ptr<SceneDescriptorLayout> sceneDescriptorLayout;
        // Scene render queues (vegetation, sdf, bbox, solid, water, sky, brush,
        // geometry compute) are owned via this forward-declared handle and only
        // forwarded to, so VulkanApp stays agnostic about *how* the scene is
        // staged across queues. The application creates and configures it in
        // setup() from the generic parallel graphics-queue pool.
        std::unique_ptr<SceneQueues> sceneQueues;
        // Scene descriptor-set accessors. Their bodies live in VulkanApp.cpp (which
        // includes the full SceneDescriptorLayout definition) so this header stays
        // renderer-agnostic and the delegation is written only once.
        VkDescriptorSet getMainDescriptorSet() const;
        // Accessor for descriptor set by frame index (used during init)
        VkDescriptorSet getMainDescriptorSetForFrame(uint32_t idx) const;
        size_t getMainDescriptorSetCount() const;

        void initWindow(); // Only one declaration, public
    GLFWwindow* window = nullptr;

    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    // Pipeline cache for reducing shader compilation time across runs.
    // Created after device creation, serialized to disk on shutdown.
    VkPipelineCache pipelineCache = VK_NULL_HANDLE;
    // Whether VK_KHR_pipeline_binary (Vulkan 1.4) is supported by the physical device.
    // When true, per-pipeline binary keys can be used for granular cache invalidation.
    bool pipelineBinarySupported = false;
    // Whether VK_EXT_graphics_pipeline_library is advertised and enabled.
    bool graphicsPipelineLibrarySupported = false;
    bool graphicsPipelineLibraryEnabled = false;
    // Whether VK_EXT_descriptor_buffer is supported AND enabled on this device.
    // When true, renderers may write descriptors directly into host-visible
    // descriptor-buffer memory (vkGetDescriptorEXT) and bind them with
    // vkCmdBindDescriptorBuffersEXT / vkCmdSetDescriptorBufferOffsetsEXT
    // instead of calling vkUpdateDescriptorSets in the render loop.
    // When false, all renderers must use the classic vkUpdateDescriptorSets
    // fallback path (init-time / on-change writes only, never per-frame).
    bool descriptorBufferSupported = false;
    // Whether the physical device supports sparse buffer binding
    // (sparseBinding + sparseResidencyBuffer). Queried once in
    // createLogicalDevice via feature detection (never version checks).
    // When true, renderers MAY use VK_BUFFER_CREATE_SPARSE_BINDING_BIT +
    // vkBindBufferMemory2 for virtual memory aliasing to grow a buffer's
    // logical size without reallocation. When false (most iGPUs), renderers
    // must fall back to a single pre-allocated buffer + offset management
    // (the merged packed-pool model already used by IndirectRenderer).
    bool sparseBufferSupported = false;
    // Whether buffer device address (Vulkan 1.2 core) is available on this
    // device. Queried via VkPhysicalDeviceVulkan12Features. Renderers use
    // this to decide whether the single-large-buffer + BDA offset path is
    // viable; the flag is informational — BDA is only ENABLED on the device
    // when actually needed (GPU-assisted validation, descriptor buffers).
    bool bufferDeviceAddressSupported = false;
    bool supportsSparseBinding() const { return sparseBufferSupported; }
    bool supportsBufferDeviceAddress() const { return bufferDeviceAddressSupported; }
    // Fragment-stage storage-buffer atomics (enabled when advertised). The SDF
    // march counters (SdfRenderer profile buffer, set=1 binding 10) atomicAdd
    // from the fragment shader; the counters stay disabled (CPU gate) and the
    // checkbox is hidden when this is false.
    bool fragmentStoresAndAtomicsSupported = false;
    VkPhysicalDeviceDescriptorBufferPropertiesEXT descriptorBufferProps{};
    // Extension entry points, resolved after vkCreateDevice when supported.
    PFN_vkGetDescriptorEXT fpGetDescriptorEXT = nullptr;
    PFN_vkCmdBindDescriptorBuffersEXT fpCmdBindDescriptorBuffersEXT = nullptr;
    PFN_vkCmdSetDescriptorBufferOffsetsEXT fpCmdSetDescriptorBufferOffsetsEXT = nullptr;
    PFN_vkGetDescriptorSetLayoutSizeEXT fpGetDescriptorSetLayoutSizeEXT = nullptr;
    PFN_vkGetDescriptorSetLayoutBindingOffsetEXT fpGetDescriptorSetLayoutBindingOffsetEXT = nullptr;
    bool useDescriptorBuffer() const { return descriptorBufferSupported; }
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    VkQueue presentQueue = VK_NULL_HANDLE;
    // Scene-specific render queues (vegetation, sdf, bbox, solid, water, sky,
    // brush, geometry compute) are owned by the application via the SceneQueues
    // member and accessed through the getXxxQueue() forwarders below. VulkanApp
    // itself only owns the generic graphics/present/transfer queues.
    // Distinct graphics-family queue handles available for parallel work. Built in
    // createLogicalDevice from all acquired graphics-family queues (deduplicated so
    // aliased queues are not listed twice). Parallel passes submit to different
    // entries of this vector (round-robin) for parallel graphics work.
    // Its size is 1 when the device exposes only a single graphics queue (no HW
    // parallelism — the faces then run serially on the one queue, still correct).
    std::vector<VkQueue> parallelGraphicsQueues;
    // Optional dedicated transfer queue (if available)
    VkQueue transferQueue = VK_NULL_HANDLE;

    // A dedicated graphics-family queue for geometry-buffer uploads, when one was
    // acquired (the 5th graphics queue, index 4). VK_NULL_HANDLE otherwise, so
    // callers fall back to the main graphics queue. Feature-detected to preserve
    // the single-queue (and RADV) safety net.
    VkQueue geometryTransferQueue_ = VK_NULL_HANDLE;
    VkQueue geometryTransferQueue() const { return geometryTransferQueue_; }

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    std::vector<VkImage> swapchainImages;
    VkFormat swapchainImageFormat;
    VkExtent2D swapchainExtent;
    std::vector<VkImageView> swapchainImageViews;

    VkCommandPool commandPool = VK_NULL_HANDLE;            // primary pool for framebuffers and main-thread work
    std::vector<VkCommandPool> frameCommandPools;          // per-swapchain-image pools (no RESET_COMMAND_BUFFER_BIT)
    VkCommandPool transientCommandPool = VK_NULL_HANDLE;   // separate pool for asynchronous / short-lived operations
    // NOTE: scene/renderer-specific command pools (vegetation, geometry, transfer)
    // were removed as dead code — they were created but never allocated from.
    // Renderers that need a dedicated pool should own it themselves.

    std::vector<VkSemaphore> imageAvailableSemaphores;
    std::vector<VkSemaphore> renderFinishedSemaphores;
    std::vector<VkFence> inFlightFences;
    // track which fence is using each swapchain image (to avoid writing to an image in use)
    static constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 3;

    VmaContext vma;

    std::vector<uint64_t> imagesInFlight; // stores frameTimeline value when image was last acquired
    // frame index for round-robin CPU frames-in-flight
    uint32_t currentFrame = 0;

    // Timeline semaphore for frame pacing. Replaces per-frame binary fences.
    // Each frame's queue submit signals a strictly increasing value. The CPU
    // waits on this at the start of drawFrame for the oldest in-flight frame.
    // Enables finer CPU↔GPU overlap — intermediate signal points can be added
    // (e.g., after shadow pass) to reduce stalls on queue bubbles.
    VkSemaphore frameTimeline = VK_NULL_HANDLE;
    std::atomic<uint64_t> frameTimelineValue{0};
    // Stall attribution for the timeline wait: a slow frame can time out
    // once without the GPU being stuck. Only warn after the observed GPU
    // value has not moved for a full stall window.
    uint64_t lastObservedFrameTimeline_ = 0;
    double lastFrameTimelineProgressTime_ = 0.0;

public:
    uint32_t getCurrentFrame() const { return currentFrame; }
    // Cross-queue ordering aid: a submission that waits on this timeline at this
    // value runs only after every frame submitted so far has finished executing.
    // Used by VideoTextureService to update texture-array layers in place
    // without racing frames that still sample the previous contents (a worker
    // would otherwise have to guess which in-flight fence is the oldest).
    VkSemaphore getFrameTimelineSemaphore() const { return frameTimeline; }
    uint64_t getFrameTimelineValue() const { return frameTimelineValue.load(); }

    // texture and descriptor
    // Scene descriptor set layouts/sets live in SceneDescriptorLayout (owned by
    // the app). The getters below forward to it; VulkanApp itself carries no
    // scene-binding knowledge.
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    // Registered descriptor sets for runtime inspection (widgets can read these)
    std::vector<VkDescriptorSet> registeredDescriptorSets;
    // Registered graphics pipelines for runtime inspection
    std::vector<VkPipeline> registeredPipelines;
    // depth resources
    VkImage depthImage = VK_NULL_HANDLE;
    VkDeviceMemory depthImageMemory = VK_NULL_HANDLE;
    VmaAllocation depthImageAllocation = VK_NULL_HANDLE;
    VkImageView depthImageView = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> commandBuffers;

    // Central resource manager for automatic cleanup
    VulkanResourceManager resources;
    GpuMemoryAccounting gpuMemoryAccounting_;
    MemoryBudgetController* memoryBudgetController_ = nullptr;
    // Persistent staging ring buffer for async uploads (eliminates per-upload allocations)
    StagingRingBuffer stagingRing;
    // Track per-image per-layer last-known layouts to avoid callers supplying
    // stale oldLayout values that trigger validation errors. Key is a 64-bit
    // composed from (image_ptr << 32) | baseArrayLayer.
    mutable std::mutex imageLayoutMutex;
    std::unordered_map<uint64_t, VkImageLayout> imageLayerLayouts;
    // Pending per-command-buffer layout updates recorded at record-time.
    // These are applied to `imageLayerLayouts` only when the command buffer
    // has actually executed (synchronously or when its fence signals) to
    // avoid marking layouts as changed before the GPU performs the barrier.
    std::unordered_map<VkCommandBuffer, std::vector<PendingLayoutUpdate>> commandBufferPendingLayouts;
    std::mutex pendingLayoutMutex;
    
    // mutex used by runSingleTimeCommands and other transient-pool users
    std::mutex transientPoolMutex;
    
protected:
    // set when the framebuffer (GLFW window) is resized so we can recreate swapchain
    bool framebufferResized = false;
    // fullscreen handling
    bool isFullscreen = false;
    int windowedPosX = 100;
    int windowedPosY = 100;
    int windowedWidth = WIDTH;
    int windowedHeight = HEIGHT;
    // ImGui integration state
    VkDescriptorPool imguiDescriptorPool = VK_NULL_HANDLE;
    bool imguiShowDemo = false;
    // Render-extent override used by deterministic offline rendering.
    uint32_t renderExtentOverrideWidth_ = 0;
    uint32_t renderExtentOverrideHeight_ = 0;
    // frame timing for update delta calculation
    double lastFrameTime = 0.0;
    // V-Sync preference (affects present mode selection)
    bool vsyncEnabled = true;

    // True between initVulkan() and the end of setup() — used to show loading screen
    bool isLoading = false;
    // True once the application's ImGui panels exist. While false the boot UI
    // is drawn; while true renderImGui() runs even if the scene hooks are
    // still disabled. Set by the derived app from its boot stages.
    bool uiReady = false;

    // Set when a device-lost is detected to allow graceful shutdown handling
    std::atomic<bool> deviceLost{false};

    // Allow derived classes to build ImGui UI per-frame
    virtual void renderImGui();

    // expose the GLFW window to derived classes for input polling
    GLFWwindow* getWindow();

public:
    // Per-queue submission serialization is handled by the handle-keyed
    // getQueueSubmitMutex(VkQueue) map (see its definition): it covers every
    // VkQueue handle, aliased or not. The previous per-role named mutexes
    // (graphics/transfer/vegetation/sdf/bbox/geometry/solid/water) were removed
    // as dead code. commandPoolMutex / descriptorAllocMutex below serialize
    // shared allocator access across threads.

    // Mutex used to serialize command pool operations (alloc/free/reset) across threads
    std::mutex commandPoolMutex;
    // Mutex used to serialize vkAllocateDescriptorSets calls across threads
    std::mutex descriptorAllocMutex;

    protected:
        void toggleFullscreen();

        VkSurfaceFormatKHR chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableFormats);
        VkPresentModeKHR chooseSwapPresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes);
        VkExtent2D chooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities);
        void createSwapchain();
        void createImageViews();
        void createCommandPool();
        void createDepthResources();

    public:
        // Record mipmap generation commands into an existing command buffer (no begin/end or wait)
        void recordGenerateMipmaps(VkCommandBuffer commandBuffer, VkImage image, VkFormat imageFormat, int32_t texWidth, int32_t texHeight, uint32_t mipLevels, uint32_t layerCount = 1, uint32_t baseArrayLayer = 0);

        // Submit a pre-recorded command buffer asynchronously to a specific queue (e.g., src/world/vegetation/geometry) and return a fence.
        VkFence submitCommandBufferAsyncToQueue(VkCommandBuffer commandBuffer, VkQueue targetQueue, VkSemaphore* outSemaphore = nullptr, const std::vector<VkSemaphore>& waitSemaphores = {}, bool registerSignal = true, const std::vector<VkSemaphore>& extraSignalSemaphores = {}, const std::vector<uint64_t>& waitSemaphoreValues = {}, uint64_t signalValue = 0, const std::vector<uint64_t>& extraSignalValues = {}, bool persistentSignal = false);
        // Create a timeline semaphore (frame-graph cross-pass sync). initialValue is
        // the starting counter (0 for the per-frame monotonic counters).
        VkSemaphore createTimelineSemaphore(uint64_t initialValue = 0);
        // Per-queue submit mutex (keyed by VkQueue handle). Aliased queues share a
        // mutex because they share a handle, so submissions to one physical queue
        // still serialize while distinct queues run concurrently. Exposed so external
        // submitters (e.g. UploadManager) serialize with the app's own submissions.
        std::mutex& getQueueSubmitMutex(VkQueue q);
        // Submit a pre-recorded command buffer and block until it completes.
        void submitCommandBufferAndWait(VkCommandBuffer commandBuffer);
        // Submit an offline main command buffer on the graphics queue with the
        // pending frame-graph waits registered via addExtraWaitSemaphore()/
        // addCompositeTimelineWait() and the supplied fence. The fence must be
        // registered with resources.addFence() before the call so deferred
        // semaphore destruction keyed to it only runs after it signals.
        // Synchronization2; used by OfflineFrameCapture (no swapchain image).
        VkResult submitOfflineCommandBuffer(VkCommandBuffer cmd, VkFence fence);
        // Advance the CPU frame slot after an offline submission so per-frame
        // targets/descriptors rotate exactly like interactive frames.
        void advanceOfflineFrameSlot() { currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT; }
        // Start an offline session at a deterministic frame slot so per-frame
        // ring targets/state never depend on how many interactive boot frames
        // happened to run before the render started.
        void resetOfflineFrameSlot() { currentFrame = 0; }
        // Call `vkDeviceWaitIdle` while holding `graphicsSubmitMutex` to avoid races
        // with concurrent queue submissions.  This method is retained for
        // compatibility but should be avoided in new code; prefer
        // `runSingleTimeCommands` instead.
        VkResult deviceWaitIdle();
        // Wait for all per-frame in-flight fences to signal (blocks).
        void waitForFrameFences();
        // Wait for a single fence to become signaled by polling vkGetFenceStatus.
        // Preferred over vkWaitForFences: the validation layer's vkWaitForFences
        // performs an internal state-tracking wait with a finite timeout that
        // spuriously reports INTERNAL-ERROR-VkFence-state-timeout on slow / first
        // submissions (same family as KhronosGroup/Vulkan-ValidationLayers#4968 /
        // #8461), which aborts the app. vkGetFenceStatus is non-blocking and has no
        // such internal wait, so polling it is spec-valid and validation-clean while
        // still waiting for the same GPU completion. timeoutNs == UINT64_MAX polls
        // indefinitely; any other value returns VK_TIMEOUT if not signaled in time
        // (used by the async ring watchdog).
        static VkResult waitFence(VkDevice device, VkFence fence, uint64_t timeoutNs = UINT64_MAX);
        // Serialized host-side fence calls. VkFence is externally synchronized:
        // the frame loop, the async-submit pump and worker threads all query the
        // same fences, and the validation layer reports a THREADING error when
        // two threads enter vkGetFenceStatus / vkResetFences / vkDestroyFence on
        // one fence concurrently. These helpers hold a process-wide fence mutex
        // for the non-blocking driver call only (never across a poll sleep), so
        // waiters serialize on the object without blocking each other's waits.
        static VkResult getFenceStatus(VkDevice device, VkFence fence);
        static VkResult resetFence(VkDevice device, VkFence fence);
        static void destroyFence(VkDevice device, VkFence fence);
        // Submit while serializing the fence parameter with the same mutex.
        // vkQueueSubmit/vkQueueSubmit2 list their fence as externally
        // synchronized, and the async paths publish the pending entry (and thus
        // expose the fence to the pump) before calling submit. Without this the
        // pump's vkGetFenceStatus can overlap the submit of the same fence.
        static VkResult submitWithFence(VkQueue queue, uint32_t submitCount,
                                        const VkSubmitInfo2* submits, VkFence fence);
        // Status of a fence tracked by this app (submitted through the async
        // paths). The tracking check and the query run under m_submissionMutex,
        // atomic with respect to the pump's removeFence + vkDestroyFence pair;
        // an untracked fence reports VK_SUCCESS because it can only have been
        // freed after signaling.
        VkResult trackedFenceStatus(VkFence fence);
        // Blocking wait for a tracked fence. Re-validates tracking on every
        // poll, so it never dereferences a fence the pump destroyed after the
        // handle was captured. Untracked fences count as complete.
        VkResult waitTrackedFence(VkFence fence, uint64_t timeoutNs = UINT64_MAX);
        void processPendingCommandBuffers();
        // Apply any pending layout updates recorded for a command buffer
        // (transfers per-CB pending updates into the authoritative map).
        void applyPendingLayoutUpdatesForCommandBuffer(VkCommandBuffer cmd);
        // Promote pending layout updates into the authoritative map before
        // calling vkQueueSubmit. This makes validation-layer checks more
        // robust by ensuring unknown/undefined entries are populated from
        // recorded pending updates (prefers this command buffer's own
        // pending updates, then fills gaps from other pending entries).
        void preApplyPendingLayoutsBeforeSubmit(VkCommandBuffer commandBuffer);
        // Wait for all tracked pending command buffers to finish (blocks).
        void waitForAllPendingCommandBuffers();
        // Throttle helper: block if too many pending command buffers exist.
        void throttleIfTooManyPending();
        // Record and submit a short-lived command buffer asynchronously.
        // Returns a fence that will be signaled when the submission completes.
        VkFence runSingleTimeCommandsAsync(const std::function<void(VkCommandBuffer)>& fn, VkSemaphore* outSemaphore = nullptr);
        // Overload that submits to a specific queue (e.g. the graphics-family
        // geometry queue for uploads). targetQueue==VK_NULL_HANDLE falls back to
        // the main graphics queue and is equivalent to the 2-arg overload.
        VkFence runSingleTimeCommandsAsync(const std::function<void(VkCommandBuffer)>& fn, VkSemaphore* outSemaphore, VkQueue targetQueue);
        // Record and submit a short-lived command buffer asynchronously to the transfer queue.
        // Returns a fence that will be signaled when the submission completes.
        // If `outSemaphore` is non-null the submission will signal that semaphore
        // when finished and it will be added to `m_extraWaitSemaphores` so frame
        // submission can wait on it.
        VkFence runSingleTimeCommandsAsyncOnTransfer(const std::function<void(VkCommandBuffer)>& fn, VkSemaphore* outSemaphore = nullptr);
        // Synchronous variant: record, submit to the transfer queue and wait for completion.
        void runSingleTimeCommandsOnTransfer(const std::function<void(VkCommandBuffer)>& fn);
        // Ground-truth completion query for a fence: true when there is
        // nothing left to wait for (NULL handle, no longer tracked because
        // the pump freed it after signaling, or vkGetFenceStatus SUCCESS).
        // Unlike tracking-list membership (which goes stale when
        // processPendingCommandBuffers is not pumped), this can never stick:
        // a signaled fence always reports done. The find +
        // status check run under m_submissionMutex, atomic with respect to
        // the pump's removeFence+vkDestroyFence. Safe for per-frame polling;
        // never blocks.
        bool isFenceDone(VkFence fence);
        // Deferred destruction helpers
        void deferDestroyUntilAllPending(std::function<void()> destroyFn);
        void deferDestroyUntilFence(VkFence fence, std::function<void()> destroyFn);
        // Add a semaphore that the next frame submission must wait on (for async uploads)
        void addExtraWaitSemaphore(VkSemaphore sem, VkPipelineStageFlags2 stage);
        // Add a persistent (monotonic) timeline semaphore the next frame
        // submission must wait on at `value`. Unlike addExtraWaitSemaphore the
        // semaphore is owned by the producer and is never destroyed by the
        // frame submit; the wait is consumed by the next submit. The producer
        // may signal it before the registration (a completed upload), so the
        // wait never adds GPU work in that case. Used by the video service to
        // publish an uploaded ring layer to the first frame that samples it.
        void addCompositeTimelineWait(VkSemaphore sem, uint64_t value);
        VulkanApp();
        ~VulkanApp();

    void cleanupSwapchain();
    void recreateSwapchain();
    static void framebufferResizeCallback(GLFWwindow* window, int width, int height);



        void drawFrame();
        // Exit screenshot: called from drawFrame once the window-close request is
        // observed, so the final frame records a swapchain→host-buffer copy.
        // No-op when the surface does not support TRANSFER_SRC on swapchain images.
        void requestExitScreenshot();
        // Write the buffer recorded by requestExitScreenshot() to
        // screenshot.png (CWD-relative, i.e. bin/). Called from cleanup() after
        // deviceWaitIdle() guarantees the copy completed.
        void writeExitScreenshot();

        // ── On-demand frame capture (agent GET /render) ───────────────────
        // Queues a readback of the next rendered swapchain frame and blocks the
        // caller until it is ready (or `timeoutMs` elapses). Safe from any
        // non-render thread; concurrent callers serialize. The returned bytes
        // are PNG or JPEG encoded at the swapchain's native size.
        struct FrameCaptureParams {
            std::string format = "png"; // "png" or "jpeg"
            bool includeUi = false;     // record ImGui into the captured frame
        };
        bool captureFrameImage(const FrameCaptureParams& params,
                               std::vector<uint8_t>& out,
                               std::string& contentType,
                               uint32_t& width, uint32_t& height,
                               std::string& error,
                               int timeoutMs = 15000);
        // Render-thread queries used by the application's draw hook to hide
        // the UI on an agent capture frame.
        bool frameCaptureActive() const { return frameCaptureActive_; }
        bool frameCaptureIncludesUi() const { return frameCaptureIncludeUi_; }
        // Whether the swapchain can be copied to a host buffer (queried in
        // createSwapchain). /render reports this in state.
        bool supportsFrameCapture() const { return screenshotSupportsTransferSrc; }
        // Diagnostic hook invoked when a frame-slot fence wait or the frame
        // timeline wait exceeds a stall threshold (GPU ring hang signature).
        // MyApp uses it to dump partial per-pass query timestamps. Set before
        // mainLoop() starts.
        std::function<void(uint32_t frameSlot)> onFrameStall;
        void createInstance();
        bool checkValidationLayerSupport();
        void setupDebugMessenger();
        void createSurface() ;
        QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device);        
        void pickPhysicalDevice();
        bool isDeviceSuitable(VkPhysicalDevice device);
        void createLogicalDevice() ;
        void createSyncObjects();

    public:
        void initVulkan();
    // Create (or load from disk) the pipeline cache. Called after device creation.
    void createPipelineCache();
    // Serialize the pipeline cache to disk. Called during cleanup.
    void savePipelineCache();
    void initImGui();
    void cleanupImGui();
        void mainLoop();
        void cleanup();




    public:
        Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, bool zeroInit = true);
        void destroyBuffer(Buffer& buf);
        VkSampler createTextureSampler(uint32_t mipLevels);
        VkSampler createSampler(const VkSamplerCreateInfo& info, const char* name);
        VkSampler createSamplerLinearClamp(const char* name);
        void updateUniformBuffer(Buffer &uniform, void * data, size_t dataSize);
    void createDescriptorPool(uint32_t uboCount, uint32_t samplerCount);
        VkDescriptorSet createDescriptorSet(VkDescriptorSetLayout layout);
    // Thread-safe wrapper for vkAllocateDescriptorSets that serializes
    // allocations using `descriptorAllocMutex`. Use this to allocate from
    // shared descriptor pools across multiple threads.
    VkResult allocateDescriptorSetsThreadSafe(const VkDescriptorSetAllocateInfo* pAllocInfo, VkDescriptorSet* pDescriptorSets);
        void updateDescriptorSet(std::initializer_list<VkWriteDescriptorSet> descriptors);
        void registerDescriptorSet(VkDescriptorSet ds) { if (ds != VK_NULL_HANDLE) registeredDescriptorSets.push_back(ds); }
        const std::vector<VkDescriptorSet>& getRegisteredDescriptorSets() const { return registeredDescriptorSets; }
        VkDescriptorSetLayout getDescriptorSetLayout() const;
        VkDescriptorSet getStaticDescriptorSet() const;
        VkDescriptorSetLayout getBrushParamsDescriptorSetLayout() const;
        const std::vector<VkPipeline>& getRegisteredPipelines() const { return registeredPipelines; }

        Buffer createVertexBuffer(const std::vector<Vertex> &vertices);
        Buffer createIndexBuffer(const std::vector<uint> &indices);
        // Create a device-local storage buffer and upload data via staging transfer
        // Async device-local buffer upload: returns a fence, defers publication until ready
        Buffer createDeviceLocalBufferAsync(const void* data, VkDeviceSize size, VkBufferUsageFlags usage, VkFence* outFence);
        // Synchronous variant: Create a device-local storage buffer and upload data via staging transfer
        Buffer createDeviceLocalBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage);
        VkShaderModule createShaderModule(const std::vector<char>& code);
        // Load SPIR-V from path once and cache the VkShaderModule for reuse.
        // Subsequent calls with the same path (or identical SPIR-V content)
        // return the cached module.
        VkShaderModule getOrCreateShaderModule(const std::string& path);
        // Unified pipeline infrastructure. Every pipeline request routes
        // through this manager (canonical description, dedupe, layout/module
        // reuse, async compilation, diagnostics).
        PipelineManager& pipelineManager();
        const PipelineManager& pipelineManager() const;
        PipelineStats getPipelineStats() const;
        // Debug VRAM headroom log helper (VMA heap budgets, device-local heaps).
        void logVmaHeapBudget() const;
        void printPipelineStats() const;
        // Logs one startup timing milestone (`[PipelineTiming] name=...ms`).
        void logStartupMilestone(const char* milestone) const;
        // Marks essential scene pipelines ready; the next drawn frame logs
        // the first-scene-frame milestone.
        void noteScenePipelinesReady();

        // Deduplicated descriptor-set layout and pipeline-layout factories.
        // Returned handles are owned by the central registries and shared
        // between identical requests; release*() drops a caller reference.
        VkDescriptorSetLayout createDescriptorSetLayout(
            const VkDescriptorSetLayoutBinding* bindings, uint32_t bindingCount,
            VkDescriptorSetLayoutCreateFlags flags = 0,
            const VkDescriptorBindingFlags* bindingFlags = nullptr,
            const char* name = nullptr);
        VkPipelineLayout createPipelineLayout(
            const VkDescriptorSetLayout* setLayouts, uint32_t setLayoutCount,
            const VkPushConstantRange* pushConstantRanges = nullptr,
            uint32_t pushConstantRangeCount = 0,
            VkPipelineLayoutCreateFlags flags = 0,
            const char* name = nullptr);
        void releaseDescriptorSetLayout(VkDescriptorSetLayout layout);
        void releasePipelineLayout(VkPipelineLayout layout);
        void releasePipeline(VkPipeline pipeline);

        // Compute pipeline creation through the central registry. The caller
        // keeps ownership of the supplied layout (created via
        // createPipelineLayout or an existing shared layout).
        VkPipeline createComputePipeline(
            const VkPipelineShaderStageCreateInfo& stage,
            VkPipelineLayout layout, VkPipelineCreateFlags flags = 0,
            const char* name = nullptr,
            PipelinePriority priority = PipelinePriority::High);
    // Refactored: Accepts set layouts and optional push constant range, returns pipeline and layout
    // Main implementation accepts a vector of attribute descriptions so callers
    // that already have std::vector (e.g. vk_layouts::defaultAttributes()) can pass it directly.
    std::pair<VkPipeline, VkPipelineLayout> createGraphicsPipeline(
        std::initializer_list<VkPipelineShaderStageCreateInfo> stages,
        const std::vector<VkVertexInputBindingDescription>& bindingDescriptions,
        const std::vector<VkVertexInputAttributeDescription>& attributeDescriptions,
        const std::vector<VkDescriptorSetLayout>& setLayouts = {},
        const VkPushConstantRange* pushConstantRange = nullptr,
        VkPolygonMode polygonMode = VK_POLYGON_MODE_FILL,
        VkCullModeFlagBits cullMode = VK_CULL_MODE_BACK_BIT,
        bool depthWrite = true,
        bool colorWrite = true,
        VkCompareOp depthCompare = VK_COMPARE_OP_LESS,
        VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        bool depthClampEnable = false,
        const std::vector<VkFormat>& colorFormats = {},
        VkFormat depthFormat = VK_FORMAT_D32_SFLOAT,
        bool noColorAttachment = false,
        bool depthBiasEnable = false,
        VkFrontFace frontFace = VK_FRONT_FACE_CLOCKWISE,
        bool depthTestEnable = true,
        bool blendEnable = false,
        // When non-null, reuse this layout instead of creating (and leaking
        // into the registry) an identical one. Ownership stays with the caller.
        VkPipelineLayout existingLayout = VK_NULL_HANDLE,
        VkBlendFactor blendSrcColorFactor = VK_BLEND_FACTOR_SRC_ALPHA,
        VkBlendFactor blendDstColorFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        VkBlendFactor blendSrcAlphaFactor = VK_BLEND_FACTOR_ONE,
        VkBlendFactor blendDstAlphaFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA);

    // Config-based overload — callers override only what differs from defaults
    std::pair<VkPipeline, VkPipelineLayout> createGraphicsPipeline(
        std::initializer_list<VkPipelineShaderStageCreateInfo> stages,
        const std::vector<VkVertexInputBindingDescription>& bindingDescriptions,
        const std::vector<VkVertexInputAttributeDescription>& attributeDescriptions,
        const std::vector<VkDescriptorSetLayout>& setLayouts,
        const VkPushConstantRange* pushConstantRange,
        const GraphicsPipelineConfig& config);

    // Config-based overload that reuses an existing VkPipelineLayout (e.g. a
    // sibling pipeline variant with identical set layouts) instead of creating
    // a duplicate layout that would be discarded immediately. The layout is
    // not registered again; its original creator keeps ownership.
    VkPipeline createGraphicsPipelineWithLayout(
        std::initializer_list<VkPipelineShaderStageCreateInfo> stages,
        const std::vector<VkVertexInputBindingDescription>& bindingDescriptions,
        const std::vector<VkVertexInputAttributeDescription>& attributeDescriptions,
        const std::vector<VkDescriptorSetLayout>& setLayouts,
        const VkPushConstantRange* pushConstantRange,
        const GraphicsPipelineConfig& config,
        VkPipelineLayout layout);

    // Config-based wrapper for initializer_list attribute descriptions
    inline std::pair<VkPipeline, VkPipelineLayout> createGraphicsPipeline(
        std::initializer_list<VkPipelineShaderStageCreateInfo> stages,
        const std::vector<VkVertexInputBindingDescription>& bindingDescriptions,
        std::initializer_list<VkVertexInputAttributeDescription> attributeDescriptions,
        const std::vector<VkDescriptorSetLayout>& setLayouts,
        const VkPushConstantRange* pushConstantRange,
        const GraphicsPipelineConfig& config) {
        std::vector<VkVertexInputAttributeDescription> vec(attributeDescriptions);
        return createGraphicsPipeline(stages, bindingDescriptions, vec, setLayouts, pushConstantRange, config);
    }
        std::vector<VkCommandBuffer> createCommandBuffers();

        VkDevice getDevice() const;
        VkPipelineCache getPipelineCache() const { return pipelineCache; }

        // Public getters for runtime inspection (used by widgets)
        VkInstance getInstance() const { return instance; }
        VkPhysicalDevice getPhysicalDevice() const { return physicalDevice; }
        // Storage buffers bound with VK_WHOLE_SIZE must not exceed this limit; query
        // the active physical device's properties (cheap struct copy).
        VkDeviceSize getMaxStorageBufferRange() const {
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(physicalDevice, &props);
            return props.limits.maxStorageBufferRange;
        }
        // VkDescriptorBufferInfo::offset must be a multiple of this.
        VkDeviceSize getMinStorageBufferOffsetAlignment() const {
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(physicalDevice, &props);
            return std::max<VkDeviceSize>(1, props.limits.minStorageBufferOffsetAlignment);
        }
        // Whole-size storage-descriptor range for `buffer`, spec-clamped:
        // VUID-vkUpdateDescriptorSets range must be <= maxStorageBufferRange,
        // so large pools (e.g. the 256 MB merged vegetation instances) cannot
        // be bound with VK_WHOLE_SIZE. Callers use the returned value where
        // they previously passed VK_WHOLE_SIZE; on devices whose limit covers
        // the buffer this returns the full size, so nothing changes there.
        //
        // The range must also never exceed the VkBufferCreateInfo size
        // (VUID-VkDescriptorBufferInfo-range-00342). vkGetBufferMemoryRequirements
        // may report an aligned size slightly larger than the buffer (e.g. 104 ->
        // 112 on some drivers), so the actual creation size is tracked instead.
        VkDeviceSize getClampedWholeSizeRange(VkBuffer buffer) const {
            if (buffer == VK_NULL_HANDLE) return 0;
            VkDeviceSize size = 0;
            {
                std::lock_guard<std::mutex> lock(bufferSizeMutex_);
                const auto it = bufferSizes_.find(buffer);
                if (it != bufferSizes_.end()) size = it->second;
            }
            if (size == 0) {
                // Untracked buffer (created outside createBuffer): best effort.
                VkMemoryRequirements reqs{};
                vkGetBufferMemoryRequirements(getDevice(), buffer, &reqs);
                size = reqs.size;
            }
            const VkDeviceSize maxRange = getMaxStorageBufferRange();
            return (size < maxRange) ? size : maxRange;
        }
        // Track every buffer created through createBuffer so descriptor ranges
        // can use the exact size (see getClampedWholeSizeRange).
        void noteBufferSize(VkBuffer buffer, VkDeviceSize size) {
            if (buffer == VK_NULL_HANDLE) return;
            std::lock_guard<std::mutex> lock(bufferSizeMutex_);
            bufferSizes_[buffer] = size;
        }
        void forgetBufferSize(VkBuffer buffer) {
            if (buffer == VK_NULL_HANDLE) return;
            std::lock_guard<std::mutex> lock(bufferSizeMutex_);
            bufferSizes_.erase(buffer);
        }
        VmaAllocator getVmaAllocator() const { return vma.allocator; }
        VkQueue getGraphicsQueue() const { return graphicsQueue; }
        VkQueue getVegetationQueue() const;
        VkQueue getSdfQueue() const;
        VkQueue getBoundingBoxQueue() const;
        VkQueue getSolidQueue() const;
        VkQueue getSkyQueue() const;
        VkQueue getPresentQueue() const { return presentQueue; }
        VkQueue getTransferQueue() const { return transferQueue; }
        VkQueue getBrushQueue() const;
        const std::vector<VkQueue>& getParallelGraphicsQueues() const { return parallelGraphicsQueues; }
        // Per-queue activity snapshots for the Vulkan Resources "Queue Activity" chart.
        // Safe to call from the UI thread; reads are guarded by m_submissionMutex.
        int      getQueuePending(VkQueue q) const;
        uint64_t getQueueSubmitted(VkQueue q) const;
        uint64_t getQueueCompleted(VkQueue q) const;
        // All-queues cumulative submits (perf report 22 C3 overlay counter).
        uint64_t getTotalSubmitted() const;

        // ---- Queue timeline -------------------------------------------------
        // Per-submit busy intervals used by the queue-usage slotted view. Every
        // submit (graphics, present, compute, transfer, parallel cube queues)
        // records a segment {queue, startNs, endNs, frame}. The segment end is
        // resolved when its fence signals inside processPendingCommandBuffers,
        // so the UI can draw exactly when each queue is processing.
        // Snapshot of recent segments (oldest first). Copy-based: no VulkanApp*
        // is retained by the caller. Thread-safe.
        void getQueueTimeline(std::vector<QueueSegment>& out) const;
        VkSwapchainKHR getSwapchain() const { return swapchain; }
        VkFormat getSwapchainImageFormat() const { return swapchainImageFormat; }
        VkExtent2D getSwapchainExtent() const { return swapchainExtent; }
        // Deterministic offline rendering may temporarily render scene passes
        // at an output resolution independent of the window/swapchain extent.
        // getWidth()/getHeight()/getRenderExtent() return the override while
        // active; callers resize SceneRenderer targets via onSwapchainResized().
        void setRenderExtentOverride(uint32_t width, uint32_t height);
        void clearRenderExtentOverride();
        bool hasRenderExtentOverride() const { return renderExtentOverrideWidth_ != 0 && renderExtentOverrideHeight_ != 0; }
        VkExtent2D getRenderExtent() const;
        // Offline frame hook: when this returns true the drawFrame() iteration
        // was consumed by the deterministic offline renderer (no swapchain
        // acquire/present). Default keeps normal interactive rendering.
        virtual bool renderOfflineFrame() { return false; }
        VkDescriptorPool getDescriptorPool() const { return descriptorPool; }
        VkDescriptorPool getImGuiDescriptorPool() const { return imguiDescriptorPool; }

        int getWidth();
        int getHeight();

        // GPU memory budget information (VK_EXT_memory_budget)
        std::vector<MemoryHeapBudget> getMemoryBudgets() const;
        // GPU-resident memory accounting (separate from CPU accounting):
        // tracks VMA resource lifetimes via VulkanResourceManager, driver heap
        // usage/budget, staging ring capacity/use and deferred-destruction
        // ordering. Optional controller integration records GPU bytes in the
        // central MemoryBudgetController as GpuResident/Rendering.
        void setMemoryBudgetController(MemoryBudgetController* controller);
        GpuMemoryAccounting& gpuMemoryAccounting() { return gpuMemoryAccounting_; }
        const GpuMemoryAccounting& gpuMemoryAccounting() const { return gpuMemoryAccounting_; }
        void syncGpuMemoryAccounting();
        GpuMemoryAccounting::Snapshot gpuMemorySnapshot();
        
        // Public utility methods for texture manipulation
        // Allocate, begin, call `fn` to record commands, end, submit and wait
        // for the fence. Each call owns one ring slot (own command pool,
        // command buffer and fence) for its whole lifecycle, so calls on
        // different slots run concurrently; the per-slot mutex serializes a
        // slot against itself. Callers do not need to manage command-pool or
        // thread safety.
        void runSingleTimeCommands(const std::function<void(VkCommandBuffer)>& fn);

        // Image helpers (moved from protected so external helpers can use them)
        void createImage(uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, uint32_t mipLevelCount, VkImageUsageFlags usage, VkMemoryPropertyFlags properties, VkImage& image, VmaAllocation& allocation, VkDeviceMemory& imageMemory, const char* debugName = nullptr);
        // Generic VMA-based image creation from a fully-specified VkImageCreateInfo.
        // Registers the image+allocation with VulkanResourceManager and sets up layout tracking.
        void createImageWithVma(const VkImageCreateInfo& imageInfo, VkMemoryPropertyFlags properties, VkImage& image, VmaAllocation& allocation, VkDeviceMemory& imageMemory, const char* debugName = nullptr);
        // Destroy an image allocated via VMA (or legacy). Cleans up both image + memory.
        void destroyImageWithVma(VkImage image, VmaAllocation allocation, VkDeviceMemory imageMemory);
        void transitionImageLayout(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels = 1, uint32_t arrayLayers = 1);
        // Transition a specific array layer range (baseArrayLayer, layerCount) synchronously.
        void transitionImageLayoutLayer(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels, uint32_t baseArrayLayer, uint32_t layerCount);
        // Force a transition on the GPU for the specified layers regardless of the
        // app-authoritative tracked layout. Useful during initialization when we
        // must ensure the GPU's layout matches expectations immediately.
        void transitionImageLayoutLayerForce(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels, uint32_t baseArrayLayer, uint32_t layerCount);
        // Update the authoritative tracked layout for an image (no barrier emitted).
        void setImageLayoutTracked(VkImage image, VkImageLayout newLayout, uint32_t baseArrayLayer = 0, uint32_t layerCount = 1);
        VkImageLayout getImageLayoutTracked(VkImage image, uint32_t baseArrayLayer = 0) const;
        void copyBufferToImage(VkBuffer buffer, VkImage image, uint32_t width, uint32_t height);

        // Allocate a primary command buffer from the app command pool for asynchronous submissions.
        // Caller is responsible for recording commands (vkBeginCommandBuffer) and passing
        // the command buffer to `submitCommandBufferAsyncToQueue` (which will call vkEndCommandBuffer).
        VkCommandBuffer allocatePrimaryCommandBuffer();
        // Free a command buffer previously allocated via `allocatePrimaryCommandBuffer`.
        // The underlying command pool is reused from the internal ring — not destroyed.
        void freeCommandBuffer(VkCommandBuffer cmd);

        // Record an image layout transition into an existing command buffer (non-blocking).
        void recordTransitionImageLayoutLayer(VkCommandBuffer commandBuffer, VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels, uint32_t baseArrayLayer, uint32_t layerCount);

        void run();
    // request the app to close the main window
    void requestClose();
        virtual void setup() = 0;
        virtual void update(float deltaTime) = 0;
        // S1 staged bring-up: VulkanApp::run() calls setupStep() once per
        // presented frame instead of running setup() as one uninterruptible
        // block. A step returns true when the whole bring-up is complete; a
        // long step may return false to be polled again next frame. The
        // default keeps the old behaviour for any app without a stage list.
        virtual bool setupStep() { setup(); return true; }
        // Human-readable name of the stage setupStep() will run, for the boot
        // panel and the [setup-diag] log.
        virtual const char* setupStepName() const { return "Setup"; }
        // Called once per frame while setup is in progress (events are polled
        // by the boot loop). Default no-op.
        virtual void updateBoot(float /*deltaTime*/) {}
        // Minimal ImGui UI drawn while the full application UI is not ready.
        // The boot panel lives here; once uiReady is set the normal
        // renderImGui() path runs and can draw a compact progress overlay.
        virtual void renderBootUi() {}
        // Called before cleanup() if bring-up did not complete (window closed
        // or an exception): join any asynchronous setup work so no worker
        // touches Vulkan resources while they are destroyed.
        virtual void abortSetup() {}
        virtual void preRenderPass(VkCommandBuffer &commandBuffer) {} // Called after vkBeginCommandBuffer but before rendering begins
        virtual void draw(VkCommandBuffer &commandBuffer) = 0;
        virtual void clean() = 0;
        // Called on the device-lost teardown path (cleanup() degraded branch)
        // instead of clean(): the derived app must join/stop its CPU threads
        // here WITHOUT touching Vulkan (any destroy would be validation-illegal
        // while objects are still tracked in use). Default no-op.
        virtual void stopBackgroundThreads() {}
        // Called after swapchain recreation so derived apps can resize their offscreen resources
        virtual void onSwapchainResized(uint32_t /*width*/, uint32_t /*height*/) {}
        // Called after ImGui is re-initialized (new DSL) during swapchain recreate.
        // Override to re-create any ImGui AddTexture DS that used the old DSL.
        virtual void onImGuiRecreated() {}
        // Called before ImGui backend shutdown during swapchain recreate.
        // Override to free any ImGui AddTexture DS while the backend is still alive.
        virtual void preImGuiShutdown() {}
        // Called after a frame has been submitted/presented. Derived apps may override.
        virtual void postSubmit();

    public:
        // Size of the async command-buffer / fence ring. constexpr static, so it
        // does not affect the VulkanApp instance layout.
        static constexpr uint32_t ASYNC_CMD_POOL_RING_SIZE = 64;
    private:
        VkCommandPool asyncCmdPoolRing[ASYNC_CMD_POOL_RING_SIZE]{};
        VkCommandBuffer asyncCmdBufferRing[ASYNC_CMD_POOL_RING_SIZE]{};
        VkFence asyncCmdFenceRing[ASYNC_CMD_POOL_RING_SIZE]{};
        std::atomic<uint32_t> asyncCmdPoolNext{0};
        std::unordered_map<VkCommandBuffer, uint32_t> m_cmdToRingSlot;
        std::mutex m_cmdToRingSlotMtx;
        void createAsyncCmdPoolRing();
        void signalRingSlotFence(VkCommandBuffer cmd, VkQueue queue);

        // Shared ImGui backend setup used by initImGui() and the
        // swapchain-recreation path: creates the descriptor pool (returns
        // VK_NULL_HANDLE on failure so each caller throws its own message) and
        // fills an ImGui_ImplVulkan_InitInfo with the app's device/queue state.
        VkDescriptorPool createImGuiDescriptorPool();
        void fillImGuiInitInfo(ImGui_ImplVulkan_InitInfo& init_info);

        static constexpr uint32_t SINGLE_TIME_CMD_RING_SIZE = 4;
        VkCommandPool singleTimeCmdPools[SINGLE_TIME_CMD_RING_SIZE]{};
        VkCommandBuffer singleTimeCmdBuffers[SINGLE_TIME_CMD_RING_SIZE]{};
        VkFence singleTimeCmdFences[SINGLE_TIME_CMD_RING_SIZE]{};
        std::atomic<uint32_t> singleTimeCmdNext{0};
        // One mutex per ring slot. Each slot owns its own command pool, command
        // buffer and fence, so distinct slots can record/submit concurrently;
        // the per-slot lock only serializes a slot against itself (the ring
        // wraps onto an in-use slot after four in-flight calls). This replaces
        // the old single global mutex, which also serialized the fence waits of
        // independent setup workers. See runSingleTimeCommands().
        std::array<std::mutex, SINGLE_TIME_CMD_RING_SIZE> singleTimeSlotMutexes;
        void createSingleTimeCmdRing();

        // Unified pipeline manager (created after the device and pipeline
        // cache exist; destroyed in cleanup before resource manager teardown).
        std::unique_ptr<PipelineManager> pipelineManager_;
        std::unique_ptr<PipelineCacheStore> pipelineCacheStore_;
        std::unique_ptr<PipelineBinaryCache> pipelineBinaryCache_;
        std::chrono::steady_clock::time_point startupTime_ =
            std::chrono::steady_clock::now();
        std::atomic<bool> firstFrameMilestoneLogged_{false};
        std::atomic<bool> scenePipelinesReady_{false};
        std::atomic<bool> firstSceneFrameLogged_{false};
        std::mutex m_registeredPipelinesMutex;
        void createPipelineManager();
        void printPipelineStatsIfRequested() const;

        // Single mutex guarding all submission/tracking state below.
        // Replaces per-object mutexes to eliminate lock-ordering deadlocks.
        mutable std::recursive_mutex m_submissionMutex;

        // Async submission bookkeeping (moved from file-scope globals)
        std::vector<std::pair<VkCommandBuffer,VkFence>> m_pendingCommandBuffers;
        std::atomic<uint64_t> m_submitCounter{1};
        std::unordered_map<VkCommandBuffer, uint64_t> m_cmdSubmitMap;
        std::unordered_map<VkCommandBuffer, VkCommandPool> m_commandBufferPoolMap;
        std::unordered_map<VkCommandBuffer, std::string> m_cmdBacktraces;
        std::vector<std::pair<VkSemaphore, VkPipelineStageFlags2>> m_extraWaitSemaphores;
        std::list<std::pair<VkFence, std::function<void()>>> m_deferredDestroys;

        // O(1) membership mirror of m_pendingCommandBuffers (command-buffer
        // handles) for the double-submission check in the async submit paths.
        // Kept in lockstep with m_pendingCommandBuffers under m_submissionMutex.
        std::unordered_set<VkCommandBuffer> m_pendingCommandBuffersSet;

        // Per-queue activity tracking (drives the Vulkan Resources "Queue Activity"
        // chart). Keyed by VkQueue handle, so aliased queues (e.g. vegetationQueue
        // == graphicsQueue when only one graphics queue exists) collapse to one
        // counter — which is exactly the real hardware queue.
        std::unordered_map<VkQueue, int>      m_queuePending;   // in-flight command buffers
        std::unordered_map<VkQueue, uint64_t> m_queueSubmitted; // cumulative submissions
        // All-queues cumulative submit count (perf report 22 C3): bumped next
        // to m_queueSubmitted on every submit path; the Profiling widget diffs it
        // per frame. Same lock domain as the maps below.
        uint64_t m_totalSubmitted = 0;
        std::unordered_map<VkQueue, uint64_t> m_queueCompleted; // cumulative completions
        std::unordered_map<VkCommandBuffer, VkQueue> m_cmdQueueMap; // cmd -> owning queue
        // Persistent frame-graph timeline semaphores (producer signaled with the
        // current frame value). Consumed by drawFrame, which waits on each with
        // that value so the main CB gated on the producer's completion.
        std::vector<std::pair<VkSemaphore, uint64_t>> m_compositeTimelineWaits;

        // Queue timeline: per-submit busy intervals for the queue-usage slotted
        // view. Guarded by queueTimelineMtx_. A std::list keeps segment
        // iterators stable while we erase the oldest entries on cap.
        mutable std::mutex queueTimelineMtx_;
        std::list<QueueSegment> queueSegments_;
        // fence -> iterator into queueSegments_ for not-yet-completed segments.
        std::unordered_map<VkFence, std::list<QueueSegment>::iterator> queueTimelineLive_;
        std::atomic<uint64_t> frameCounter_{0};
        void recordQueueSegment(VkQueue queue, VkFence fence);
        void markQueueSegmentDone(VkFence fence, uint64_t endNs);
        static uint64_t nowNs();

        mutable std::vector<MemoryHeapBudget> m_memoryBudgetScratch;

        // ── Exit screenshot ───────────────────────────────────────────────────
        // requestExitScreenshot() sets screenshotRequested when the close request
        // is observed, so the final frame records a swapchain→screenshotBuffer
        // copy. cleanup() then reads the host-visible buffer back and writes it
        // as screenshot.png. screenshotSupportsTransferSrc is queried from the
        // surface capabilities in createSwapchain().
        bool screenshotRequested = false;
        // Queried once in createSwapchain; read by /state on a transport thread.
        std::atomic<bool> screenshotSupportsTransferSrc{false};
        // Set once the capture frame's submission succeeded, so cleanup() never
        // reads an unfilled buffer from an aborted frame.
        bool screenshotCopySubmitted = false;
        VkDeviceSize screenshotBufferSize = 0;
        Buffer screenshotBuffer;
        // Extent/format of the captured swapchain image. Stored so a swapchain
        // recreate between capture and cleanup cannot make the readback use a
        // different size than the buffer was allocated for.
        VkExtent2D screenshotExtent{};
        VkFormat screenshotFormat = VK_FORMAT_UNDEFINED;

        // ── Agent frame capture ──────────────────────────────────────────────
        // A web thread queues a capture (frameCapturePending_ + generation)
        // and waits on frameCaptureCv_; the render thread picks it up right
        // after update(), records the swapchain→buffer copy, and after present
        // waits for that frame's fence and encodes the image. All mutable
        // cross-thread state is guarded by frameCaptureMutex_.
        void beginFrameCapture();
        void finishFrameCapture(VkFence frameFence);
        void failFrameCapture(uint64_t generation, const std::string& error);
        void failFrameCaptureForCurrentFrame(const std::string& error);
        void cancelFrameCapture(const std::string& error);

        std::mutex frameCaptureRequestMutex_; // serializes captureFrameImage callers
        std::mutex frameCaptureMutex_;
        std::condition_variable frameCaptureCv_;
        bool frameCapturePending_ = false;
        uint64_t frameCaptureGeneration_ = 0;
        uint64_t frameCaptureCompletedGeneration_ = 0;
        std::string frameCaptureRequestedFormat_ = "png";
        bool frameCaptureRequestedIncludeUi_ = false;
        bool frameCaptureResultOk_ = false;
        std::vector<uint8_t> frameCaptureResultBytes_;
        std::string frameCaptureResultContentType_;
        std::string frameCaptureResultError_;
        uint32_t frameCaptureResultWidth_ = 0;
        uint32_t frameCaptureResultHeight_ = 0;

        // Render-thread-only state for the frame currently being recorded.
        bool frameCaptureActive_ = false;
        bool frameCaptureIncludeUi_ = false;
        bool frameCaptureSubmitted_ = false;
        uint64_t frameCaptureActiveGeneration_ = 0;
        std::string frameCaptureFormat_ = "png";
        Buffer frameCaptureBuffer_;
        VkDeviceSize frameCaptureBufferSize_ = 0;
        VkExtent2D frameCaptureExtent_{};
        VkFormat frameCaptureSwapchainFormat_ = VK_FORMAT_UNDEFINED;

        // Exact VkBufferCreateInfo sizes (see getClampedWholeSizeRange).
        mutable std::mutex bufferSizeMutex_;
        std::unordered_map<VkBuffer, VkDeviceSize> bufferSizes_;

};

