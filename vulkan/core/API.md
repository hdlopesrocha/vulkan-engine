# `vulkan/core/` API

Device bootstrap, frame driver and resource factories that every renderer and service builds on.

## Classes

### `VulkanApp` (`VulkanApp.hpp`)

Application base: creates the window, instance, device and swapchain, then drives the multi-frame render loop and owns the shared Vulkan resource state. `MyApp` derives from it and records the scene passes.

Key lifecycle and loop:

- `~VulkanApp()` — destroys the owned Vulkan state; derived classes clean their own objects first.
- `void initVulkan()` — instance/surface/device/VMA/swapchain/sync/pipeline-cache/ImGui bring-up.
- `void run()` — boot loop (`setupStep()` per presented frame) followed by `mainLoop()`; calls `drawFrame()` and `cleanup()`.
- `void mainLoop()` — polls events and presents frames until `requestClose()`/window close.
- `void cleanup()` — joins app work, waits for the device and tears down the swapchain, ImGui and resources.
- `void drawFrame()` — one frame: timeline wait, acquisition, update, recorded scene passes, submit and present.
- `void requestClose()` — asks the main loop to exit; `requestExitScreenshot()` / `writeExitScreenshot()` capture the final swapchain frame.
- `void initWindow()` (reads optional `VULKAN_WINDOW_WIDTH`/`VULKAN_WINDOW_HEIGHT` startup size overrides and `VULKAN_WINDOW_FULLSCREEN=1`); `void createInstance()`; `bool checkValidationLayerSupport()`; `void setupDebugMessenger()`; `void createSurface()`; `QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device)`; `void pickPhysicalDevice()`; `bool isDeviceSuitable(VkPhysicalDevice device)`; `void createLogicalDevice()`; `void createSyncObjects()`; `void createPipelineCache()`; `void savePipelineCache()`; `void initImGui()` (creates the context and calls `app::loadImGuiThemeFonts()`); `void cleanupImGui()`; `void cleanupSwapchain()`; `void recreateSwapchain()`; `static void framebufferResizeCallback(GLFWwindow* window, int width, int height)`.
- `virtual void setup() = 0` — one-shot scene bring-up.
- `virtual bool setupStep()` — default calls `setup()` and returns `true`; override to spread bring-up across frames.
- `virtual const char* setupStepName() const`; `virtual void updateBoot(float deltaTime)`; `virtual void renderBootUi()`; `virtual void abortSetup()`.
- `virtual void update(float deltaTime) = 0`; `virtual void preRenderPass(VkCommandBuffer &commandBuffer)`; `virtual void draw(VkCommandBuffer &commandBuffer) = 0`; `virtual void clean() = 0`; `virtual void postSubmit()`.
- `virtual void stopBackgroundThreads()` — device-lost teardown; must join CPU threads without touching Vulkan.
- `virtual void onSwapchainResized(uint32_t width, uint32_t height)`; `virtual void onImGuiRecreated()`; `virtual void preImGuiShutdown()`.
- Protected: `virtual void renderImGui()`, `GLFWwindow* getWindow()`, `void toggleFullscreen()`, `VkSurfaceFormatKHR chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>&)`, `VkPresentModeKHR chooseSwapPresentMode(const std::vector<VkPresentModeKHR>&)`, `VkExtent2D chooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities)`, `void createSwapchain()`, `void createImageViews()`, `void createCommandPool()`, `void createDepthResources()`.

Frame and submission:

- `uint32_t getCurrentFrame() const` — CPU frame slot in `[0, MAX_FRAMES_IN_FLIGHT)`.
- `VkSemaphore getFrameTimelineSemaphore() const`; `uint64_t getFrameTimelineValue() const`.
- `VkFence submitCommandBufferAsyncToQueue(VkCommandBuffer commandBuffer, VkQueue targetQueue, VkSemaphore* outSemaphore = nullptr, const std::vector<VkSemaphore>& waitSemaphores = {}, bool registerSignal = true, const std::vector<VkSemaphore>& extraSignalSemaphores = {}, const std::vector<uint64_t>& waitSemaphoreValues = {}, uint64_t signalValue = 0, const std::vector<uint64_t>& extraSignalValues = {}, bool persistentSignal = false)` — records registration of the submission fence and returns it. Output semaphores signal after all graphics, compute and transfer (copy/blit/resolve) stages of the submission.
- `VkSemaphore createTimelineSemaphore(uint64_t initialValue = 0)`.
- `std::mutex& getQueueSubmitMutex(VkQueue q)` — process-wide submit mutex keyed by queue handle; aliased handles share it.
- `void submitCommandBufferAndWait(VkCommandBuffer commandBuffer)`; `VkResult deviceWaitIdle()`; `void waitForFrameFences()`.
- `static VkResult waitFence(VkDevice device, VkFence fence, uint64_t timeoutNs = UINT64_MAX)` — polls `vkGetFenceStatus`; returns `VK_TIMEOUT` when the timeout is finite and not signaled.
- `static VkResult getFenceStatus(VkDevice device, VkFence fence)`; `static VkResult resetFence(VkDevice device, VkFence fence)`; `static void destroyFence(VkDevice device, VkFence fence)`; `static VkResult submitWithFence(VkQueue queue, uint32_t submitCount, const VkSubmitInfo2* submits, VkFence fence)` — serialize the externally synchronized fence operations.
- `VkResult trackedFenceStatus(VkFence fence)`; `VkResult waitTrackedFence(VkFence fence, uint64_t timeoutNs = UINT64_MAX)`; `bool isFenceDone(VkFence fence)`.
- `void processPendingCommandBuffers()`; `void waitForAllPendingCommandBuffers()`; `void throttleIfTooManyPending()`.
- `void applyPendingLayoutUpdatesForCommandBuffer(VkCommandBuffer cmd)`; `void preApplyPendingLayoutsBeforeSubmit(VkCommandBuffer commandBuffer)`.
- `VkFence runSingleTimeCommandsAsync(const std::function<void(VkCommandBuffer)>& fn, VkSemaphore* outSemaphore = nullptr)`; `VkFence runSingleTimeCommandsAsync(const std::function<void(VkCommandBuffer)>& fn, VkSemaphore* outSemaphore, VkQueue targetQueue)`.
- `VkFence runSingleTimeCommandsAsyncOnTransfer(const std::function<void(VkCommandBuffer)>& fn, VkSemaphore* outSemaphore = nullptr)`; `void runSingleTimeCommandsOnTransfer(const std::function<void(VkCommandBuffer)>& fn)`; `void runSingleTimeCommands(const std::function<void(VkCommandBuffer)>& fn)`.
- `void deferDestroyUntilAllPending(std::function<void()> destroyFn)`; `void deferDestroyUntilFence(VkFence fence, std::function<void()> destroyFn)`.
- `void addExtraWaitSemaphore(VkSemaphore sem, VkPipelineStageFlags2 stage)`.
- `void addCompositeTimelineWait(VkSemaphore sem, uint64_t value)` — queue a persistent timeline-semaphore wait for the next frame submit (consumed before recording; the semaphore is owned by the producer and never destroyed there). Used by `VideoTextureService` to make the first frame that samples a published upload ring layer wait on that upload exactly once.
- `VkCommandBuffer allocatePrimaryCommandBuffer()`; `void freeCommandBuffer(VkCommandBuffer cmd)` — in debug builds the allocation backtrace of each async command buffer is captured only when `VULKAN_ALLOC_TRACE=1`, and only for the first 256 command buffers per session; the effective mode is logged once at the first allocation. After the bound is reached the ring slot's stored trace is erased when that slot is reused, so a reused buffer never reports an older allocation; the double-submit diagnostic still reports the previous submit id, and the double-submit / `VK_ERROR_DEVICE_LOST` paths print the stored backtrace whenever capture was on for that buffer.

Frame capture:

- `struct FrameCaptureParams { std::string format = "png"; bool includeUi = false; }`.
- `bool captureFrameImage(const FrameCaptureParams& params, std::vector<uint8_t>& out, std::string& contentType, uint32_t& width, uint32_t& height, std::string& error, int timeoutMs = 15000)` — queues a swapchain readback and blocks until encoded bytes are ready (any non-render thread; callers serialize).
- `bool frameCaptureActive() const`; `bool frameCaptureIncludesUi() const`; `bool supportsFrameCapture() const`.
- `std::function<void(uint32_t frameSlot)> onFrameStall` — invoked when the frame-slot fence or frame timeline exceeds the stall threshold.

Resource factories and queries:

- `Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, bool zeroInit = true)`; `void destroyBuffer(Buffer& buf)`.
- `Buffer createVertexBuffer(const std::vector<Vertex>& vertices)`; `Buffer createIndexBuffer(const std::vector<uint>& indices)`.
- `Buffer createDeviceLocalBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage)`; `Buffer createDeviceLocalBufferAsync(const void* data, VkDeviceSize size, VkBufferUsageFlags usage, VkFence* outFence)`.
- `VkSampler createTextureSampler(uint32_t mipLevels)`; `VkSampler createSampler(const VkSamplerCreateInfo& info, const char* name)`; `VkSampler createSamplerLinearClamp(const char* name)`.
- `void updateUniformBuffer(Buffer& uniform, void* data, size_t dataSize)`.
- `void createDescriptorPool(uint32_t uboCount, uint32_t samplerCount)`; `VkDescriptorSet createDescriptorSet(VkDescriptorSetLayout layout)`; `VkResult allocateDescriptorSetsThreadSafe(const VkDescriptorSetAllocateInfo* pAllocInfo, VkDescriptorSet* pDescriptorSets)`; `void updateDescriptorSet(std::initializer_list<VkWriteDescriptorSet> descriptors)`.
- `void registerDescriptorSet(VkDescriptorSet ds)`; `void registerDescriptorSetLayout(VkDescriptorSetLayout layout, const char* name)`; `const std::vector<VkDescriptorSet>& getRegisteredDescriptorSets() const`.
- `VkDescriptorSetLayout getDescriptorSetLayout() const`; `VkDescriptorSet getStaticDescriptorSet() const`; `VkDescriptorSetLayout getBrushParamsDescriptorSetLayout() const`; `VkDescriptorSet getMainDescriptorSet() const`; `VkDescriptorSet getMainDescriptorSetForFrame(uint32_t idx) const`; `size_t getMainDescriptorSetCount() const`.
- `VkShaderModule createShaderModule(const std::vector<char>& code)` — content-addressed (hash+size): identical SPIR-V returns the shared cached module; throws if creation fails.
- `VkShaderModule getOrCreateShaderModule(const std::string& path)` — path cache then content dedupe through `ShaderModuleCache`.
- `PipelineManager& pipelineManager()`; `const PipelineManager& pipelineManager() const` — unified registry/async/cache facade (`vulkan/pipeline/`).
- `VkDescriptorSetLayout createDescriptorSetLayout(const VkDescriptorSetLayoutBinding* bindings, uint32_t bindingCount, VkDescriptorSetLayoutCreateFlags flags = 0, const VkDescriptorBindingFlags* bindingFlags = nullptr, const char* name = nullptr)` — deduplicated/ref-counted layout (null on failure).
- `VkPipelineLayout createPipelineLayout(const VkDescriptorSetLayout* setLayouts, uint32_t setLayoutCount, const VkPushConstantRange* pushConstantRanges = nullptr, uint32_t pushConstantRangeCount = 0, VkPipelineLayoutCreateFlags flags = 0, const char* name = nullptr)` — deduplicated/ref-counted layout (null on failure).
- `void releaseDescriptorSetLayout(VkDescriptorSetLayout)`; `void releasePipelineLayout(VkPipelineLayout)`; `void releasePipeline(VkPipeline)` — drop a caller reference; the shared object is destroyed on the last reference (pipeline release falls back to resource-manager removal/destroy if unknown).
- `VkPipeline createComputePipeline(const VkPipelineShaderStageCreateInfo& stage, VkPipelineLayout layout, VkPipelineCreateFlags flags = 0, const char* name = nullptr, PipelinePriority priority = PipelinePriority::High)` — canonical compute description through the registry; null on failure.
- `VkPipeline createGraphicsPipelineManaged(GraphicsPipelineDesc desc, VkPipelineLayout layout, const std::function<VkResult(VkPipeline*)>& create, const char* name = nullptr)` — registry entry point for helpers that build their own canonical description (`RendererUtils::buildFullscreenPipeline`).
- `PipelineStats getPipelineStats() const`; `void printPipelineStats() const` — diagnostics snapshot/shutdown summary (`[PipelineStats]`, `[PipelineTiming]` milestones).
- `void logStartupMilestone(const char* milestone) const`; `void noteScenePipelinesReady()` — `[PipelineTiming]` milestones for init/scene-ready/first-frame benchmarks; `drawFrame()` logs `first_frame_start` and `first_scene_frame_start` once.
- `createGraphicsPipeline*` now builds a canonical `GraphicsPipelineDesc` (normalised blend factors, dynamic viewport/scissor values omitted, stage/attribute order canonicalised), shares layouts/shader modules and deduplicates identical pipelines through `PipelineRegistry`; optional `VK_EXT_graphics_pipeline_library` component/link path is used only when `VULKAN_PIPELINE_LIBRARIES=1` and supported, with conventional fallback. `createPipelineCache()`/`savePipelineCache()` use `PipelineCacheStore` (`cache/pipelines/<device-identity>.bin` + validated legacy raw mirror) instead of the raw single file only.
- Environment toggles for pipeline creation: `VULKAN_PIPELINE_REGISTRY=0` (dedupe off baseline), `VULKAN_PIPELINE_WORKERS`, `VULKAN_PIPELINE_COMPILE_CONCURRENCY`, `VULKAN_PIPELINE_LIBRARIES=1`, `VULKAN_PIPELINE_BINARIES=1` (see `vulkan/pipeline/README.md`).
- `std::pair<VkPipeline, VkPipelineLayout> createGraphicsPipeline(std::initializer_list<VkPipelineShaderStageCreateInfo> stages, const std::vector<VkVertexInputBindingDescription>& bindingDescriptions, const std::vector<VkVertexInputAttributeDescription>& attributeDescriptions, const std::vector<VkDescriptorSetLayout>& setLayouts = {}, const VkPushConstantRange* pushConstantRange = nullptr, VkPolygonMode polygonMode = VK_POLYGON_MODE_FILL, VkCullModeFlagBits cullMode = VK_CULL_MODE_BACK_BIT, bool depthWrite = true, bool colorWrite = true, VkCompareOp depthCompare = VK_COMPARE_OP_LESS, VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, bool depthClampEnable = false, const std::vector<VkFormat>& colorFormats = {}, VkFormat depthFormat = VK_FORMAT_D32_SFLOAT, bool noColorAttachment = false, bool depthBiasEnable = false, VkFrontFace frontFace = VK_FRONT_FACE_CLOCKWISE, bool depthTestEnable = true, bool blendEnable = false, VkPipelineLayout existingLayout = VK_NULL_HANDLE, VkBlendFactor blendSrcColorFactor = VK_BLEND_FACTOR_SRC_ALPHA, VkBlendFactor blendDstColorFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VkBlendFactor blendSrcAlphaFactor = VK_BLEND_FACTOR_ONE, VkBlendFactor blendDstAlphaFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA)`.
- `std::pair<VkPipeline, VkPipelineLayout> createGraphicsPipeline(std::initializer_list<VkPipelineShaderStageCreateInfo> stages, const std::vector<VkVertexInputBindingDescription>& bindingDescriptions, const std::vector<VkVertexInputAttributeDescription>& attributeDescriptions, const std::vector<VkDescriptorSetLayout>& setLayouts, const VkPushConstantRange* pushConstantRange, const GraphicsPipelineConfig& config)`.
- `std::pair<VkPipeline, VkPipelineLayout> createGraphicsPipeline(std::initializer_list<VkPipelineShaderStageCreateInfo> stages, const std::vector<VkVertexInputBindingDescription>& bindingDescriptions, std::initializer_list<VkVertexInputAttributeDescription> attributeDescriptions, const std::vector<VkDescriptorSetLayout>& setLayouts, const VkPushConstantRange* pushConstantRange, const GraphicsPipelineConfig& config)`.
- `VkPipeline createGraphicsPipelineWithLayout(std::initializer_list<VkPipelineShaderStageCreateInfo> stages, const std::vector<VkVertexInputBindingDescription>& bindingDescriptions, const std::vector<VkVertexInputAttributeDescription>& attributeDescriptions, const std::vector<VkDescriptorSetLayout>& setLayouts, const VkPushConstantRange* pushConstantRange, const GraphicsPipelineConfig& config, VkPipelineLayout layout)`.
- `std::vector<VkCommandBuffer> createCommandBuffers()`.

Queues and platform queries:

- `VkQueue getGraphicsQueue() const`; `VkQueue getPresentQueue() const`; `VkQueue getTransferQueue() const`; `VkQueue geometryTransferQueue() const`; `VkQueue getVegetationQueue() const`; `VkQueue getSdfQueue() const`; `VkQueue getBoundingBoxQueue() const`; `VkQueue getSolidQueue() const`; `VkQueue getSkyQueue() const`; `VkQueue getBrushQueue() const`.
- `VkQueue getCubeQueue(uint32_t index) const`; `size_t getCubeQueueCount() const`; `const std::vector<VkQueue>& getParallelGraphicsQueues() const`.
- `int getQueuePending(VkQueue q) const`; `uint64_t getQueueSubmitted(VkQueue q) const`; `uint64_t getQueueCompleted(VkQueue q) const`; `uint64_t getTotalSubmitted() const`; `void getQueueTimeline(std::vector<QueueSegment>& out) const`.
- `VkSwapchainKHR getSwapchain() const`; `VkFormat getSwapchainImageFormat() const`; `VkExtent2D getSwapchainExtent() const`; `VkDescriptorPool getDescriptorPool() const`; `VkDescriptorPool getImGuiDescriptorPool() const`; `int getWidth()`; `int getHeight()`.
- `std::vector<MemoryHeapBudget> getMemoryBudgets() const`.
- `VkDevice getDevice() const`; `VkInstance getInstance() const`; `VkPhysicalDevice getPhysicalDevice() const`; `VkPipelineCache getPipelineCache() const`; `VmaAllocator getVmaAllocator() const`.
- `VkDeviceSize getMaxStorageBufferRange() const`; `VkDeviceSize getMinStorageBufferOffsetAlignment() const`; `VkDeviceSize getClampedWholeSizeRange(VkBuffer buffer) const`; `void noteBufferSize(VkBuffer buffer, VkDeviceSize size)`; `void forgetBufferSize(VkBuffer buffer)`.
- `bool supportsSparseBinding() const`; `bool supportsBufferDeviceAddress() const`; `bool useDescriptorBuffer() const`.

Image and layout helpers:

- `void createImage(uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, uint32_t mipLevelCount, VkImageUsageFlags usage, VkMemoryPropertyFlags properties, VkImage& image, VmaAllocation& allocation, VkDeviceMemory& imageMemory, const char* debugName = nullptr)`.
- `void createImageWithVma(const VkImageCreateInfo& imageInfo, VkMemoryPropertyFlags properties, VkImage& image, VmaAllocation& allocation, VkDeviceMemory& imageMemory, const char* debugName = nullptr)`.
- `void destroyImageWithVma(VkImage image, VmaAllocation allocation, VkDeviceMemory imageMemory)`.
- `void transitionImageLayout(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels = 1, uint32_t arrayLayers = 1)`.
- `void transitionImageLayoutLayer(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels, uint32_t baseArrayLayer, uint32_t layerCount)`.
- `void transitionImageLayoutLayerForce(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels, uint32_t baseArrayLayer, uint32_t layerCount)`.
- `void recordTransitionImageLayoutLayer(VkCommandBuffer commandBuffer, VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels, uint32_t baseArrayLayer, uint32_t layerCount)`.
- `uint32_t recordTransitionBatch(VkCommandBuffer commandBuffer, const std::vector<BatchTransition>& transitions)` — returns the number of `vkCmdPipelineBarrier2` calls emitted; throws `std::runtime_error` for an unhandled layout pair or out-of-bounds layer range.
- `void recordGenerateMipmaps(VkCommandBuffer commandBuffer, VkImage image, VkFormat imageFormat, int32_t texWidth, int32_t texHeight, uint32_t mipLevels, uint32_t layerCount = 1, uint32_t baseArrayLayer = 0)`.
- `void copyBufferToImage(VkBuffer buffer, VkImage image, uint32_t width, uint32_t height)`.
- `void setImageLayoutTracked(VkImage image, VkImageLayout newLayout, uint32_t baseArrayLayer = 0, uint32_t layerCount = 1)`; `VkImageLayout getImageLayoutTracked(VkImage image, uint32_t baseArrayLayer = 0) const`.

Public state (declared in the header):

- Scene ownership: `std::unique_ptr<SceneDescriptorLayout> sceneDescriptorLayout`; `std::unique_ptr<SceneQueues> sceneQueues`.
- Instance/device: `GLFWwindow* window`; `VkInstance instance`; `VkDebugUtilsMessengerEXT debugMessenger`; `VkPhysicalDevice physicalDevice`; `VkDevice device`; `VkPipelineCache pipelineCache`.
- Feature flags: `bool pipelineBinarySupported`, `descriptorBufferSupported`, `sparseBufferSupported`, `bufferDeviceAddressSupported`, `fragmentStoresAndAtomicsSupported`; `VkPhysicalDeviceDescriptorBufferPropertiesEXT descriptorBufferProps`; extension entry points `fpGetDescriptorEXT`, `fpCmdBindDescriptorBuffersEXT`, `fpCmdSetDescriptorBufferOffsetsEXT`, `fpGetDescriptorSetLayoutSizeEXT`, `fpGetDescriptorSetLayoutBindingOffsetEXT`.
- Queues: `VkQueue graphicsQueue`, `presentQueue`, `transferQueue`; `std::vector<VkQueue> parallelGraphicsQueues`.
- Swapchain: `VkSwapchainKHR swapchain`; `std::vector<VkImage> swapchainImages`; `VkFormat swapchainImageFormat`; `VkExtent2D swapchainExtent`; `std::vector<VkImageView> swapchainImageViews`; `VkSurfaceKHR surface`.
- Command pools: `VkCommandPool commandPool`, `transientCommandPool`; `std::vector<VkCommandPool> frameCommandPools`; `std::vector<VkCommandBuffer> commandBuffers`.
- Synchronization: `std::vector<VkSemaphore> imageAvailableSemaphores`, `renderFinishedSemaphores`; `std::vector<VkFence> inFlightFences`; `static constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 3`; `VkSemaphore frameTimeline`; `std::atomic<uint64_t> frameTimelineValue{0}`; `std::vector<uint64_t> imagesInFlight`; `uint32_t currentFrame = 0`.
- Allocator and resources: `VmaContext vma`; `VulkanResourceManager resources`; `StagingRingBuffer stagingRing`.
- Descriptors and pipelines: `VkDescriptorPool descriptorPool`; `std::vector<VkDescriptorSet> registeredDescriptorSets`; `std::vector<VkPipeline> registeredPipelines`; `std::mutex commandPoolMutex`; `std::mutex descriptorAllocMutex`.
- Depth target: `VkImage depthImage`, `VkImageView depthImageView`, `VkDeviceMemory depthImageMemory`, `VmaAllocation depthImageAllocation`.
- Layout tracking: `mutable std::mutex imageLayoutMutex`; `std::unordered_map<uint64_t, VkImageLayout> imageLayerLayouts`; `std::unordered_map<VkCommandBuffer, std::vector<PendingLayoutUpdate>> commandBufferPendingLayouts`; `std::mutex pendingLayoutMutex`; `std::mutex transientPoolMutex`.
- `static constexpr uint32_t ASYNC_CMD_POOL_RING_SIZE = 64`.

### `VulkanResourceManager` (`VulkanResourceManager.hpp`)

Handle registry that tracks created Vulkan objects and destroys them in dependency order at shutdown; it does not own policy beyond registration.

- `VulkanResourceManager()`; `~VulkanResourceManager() = default`.
- `void setImageArrayLayers(VkImage img, uint32_t arrayLayers)`; `std::optional<uint32_t> getImageArrayLayers(VkImage img) const`.
- `void addImageView(VkImageView iv, const char* desc = nullptr)`; `void addSampler(VkSampler s, const char* desc = nullptr)`; `void addSemaphore(VkSemaphore s, const char* desc = nullptr)`; `void addFence(VkFence f, const char* desc = nullptr)`; `void addCommandPool(VkCommandPool cp, const char* desc = nullptr)`; `void addPipeline(VkPipeline p, const char* desc = nullptr)`; `void addPipelineLayout(VkPipelineLayout pl, const char* desc = nullptr)`; `void addShaderModule(VkShaderModule m, const char* desc = nullptr)`; `void addDescriptorPool(VkDescriptorPool dp, const char* desc = nullptr)`; `void addDescriptorSet(VkDescriptorSet ds, const char* desc = nullptr)`; `void addDescriptorSetLayout(VkDescriptorSetLayout dsl, const char* desc = nullptr)`.
- `struct Entry { VkObjectType type; std::string desc; }`; `std::optional<Entry> find(uintptr_t handle) const`.
- `template<typename HandleT> using ResourceMap = std::unordered_map<uintptr_t, std::pair<HandleT, std::string>>`.
- `const ResourceMap<VkImage>& getImageMap() const` (and the matching getters for image views, samplers, framebuffers, buffers, pipelines, pipeline layouts, shader modules, descriptor pools, descriptor sets, descriptor set layouts).
- `std::vector<std::pair<uintptr_t, std::pair<VkDeviceMemory, std::string>>> getDeviceMemorySnapshot() const`.
- `void cleanup(VkDevice device)` — destroys every tracked object; the device must be valid.
- `bool removeDeviceMemory(VkDeviceMemory)`; `removeImage(VkImage)`; `removeImageView(VkImageView)`; `removeSampler(VkSampler)`; `removeBuffer(VkBuffer)`; `removePipeline(VkPipeline)`; `removePipelineLayout(VkPipelineLayout)`; `removeDescriptorPool(VkDescriptorPool)`; `removeDescriptorSetLayout(VkDescriptorSetLayout)`; `removeSemaphore(VkSemaphore)`; `removeFence(VkFence)`; `removeCommandPool(VkCommandPool)` — return `true` when the handle was tracked and erased.
- `void setAllocator(VmaAllocator alloc)`; `void addBufferVma(VkBuffer buf, VmaAllocation alloc, const char* desc = nullptr)`; `bool removeBufferVma(VkBuffer buf, VmaAllocation alloc = VK_NULL_HANDLE)`; `void addImageVma(VkImage img, VmaAllocation alloc, const char* desc = nullptr)`; `bool removeImageVma(VkImage img)` — erases the image and its VMA allocation record; the caller then calls `vmaDestroyImage` (mirrors `removeBufferVma`).

### `VmaContext` (`VmaContext.hpp`)

VMA allocator wrapper with dynamically loaded Vulkan entry points.

- `VmaAllocator allocator = VK_NULL_HANDLE`.
- `void init(VkInstance instance, VkPhysicalDevice physDev, VkDevice dev)` — creates the allocator with `VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT`.
- `void destroy()` — destroys the allocator and clears `allocator`.

### `TrackedHandle<T>` (`TrackedHandle.hpp`)

Non-owning typed handle wrapper; converts to the Vulkan handle and clears on destruction without destroying the object.

- `TrackedHandle() = default`; `TrackedHandle(T h)`; `~TrackedHandle()`.
- `TrackedHandle& operator=(T h)`; `operator T() const`; `bool operator==(T h) const`; `bool operator!=(T h) const`; `T* operator&()`; `const T* operator&() const`.
- Public field `T handle = VK_NULL_HANDLE`.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `GraphicsPipelineConfig` | `GraphicsPipelineConfig.hpp` | `VkPolygonMode polygonMode = VK_POLYGON_MODE_FILL`; `VkCullModeFlagBits cullMode = VK_CULL_MODE_BACK_BIT`; `VkFrontFace frontFace = VK_FRONT_FACE_CLOCKWISE`; `bool depthTestEnable = true`, `depthWriteEnable = true`, `colorWrite = true`; `VkCompareOp depthCompareOp = VK_COMPARE_OP_LESS`; `VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST`; `bool depthClampEnable = false`; `std::vector<VkFormat> colorFormats`; `VkFormat depthFormat = VK_FORMAT_D32_SFLOAT`; `bool noColorAttachment = false`, `depthBiasEnable = false`, `blendEnable = false`; `VkBlendFactor blendSrcColorFactor = VK_BLEND_FACTOR_SRC_ALPHA`, `blendDstColorFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA`, `blendSrcAlphaFactor = VK_BLEND_FACTOR_ONE`, `blendDstAlphaFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA` | Fill/raster/depth/blend defaults consumed by the config-based `createGraphicsPipeline*`. |
| `QueueSegment` | `QueueSegment.hpp` | `VkQueue queue`; `VkFence fence`; `uint64_t frame`; `uint64_t startNs`; `uint64_t endNs` | One submitted queue busy interval for the queue-timeline view; `endNs == 0` means ongoing. |
| `QueueFamilyIndices` | `QueueFamilyIndices.hpp` | `std::optional<uint32_t> graphicsFamily`, `presentFamily`, `transferFamily`; `bool isComplete() const` | Complete when graphics and present were found. |
| `MemoryHeapBudget` | `MemoryHeapBudget.hpp` | `VkMemoryHeapFlags flags`; `VkDeviceSize usage`, `budget`, `size` | Snapshot of one `VK_EXT_memory_budget` heap; `budget == 0` means unknown. |
| `BatchTransition` | `BatchTransition.hpp` | `VkImage image`; `VkFormat format`; `VkImageLayout oldLayout`, `newLayout`; `uint32_t mipLevels`, `baseArrayLayer`, `layerCount`; `bool isNoOp` | One entry for `recordTransitionBatch()`; `isNoOp` emits a no-op barrier when old and new layouts match. |
| `PendingLayoutUpdate` | `PendingLayoutUpdate.hpp` | `VkImage image`; `VkImageLayout newLayout`; `uint32_t baseArrayLayer`, `layerCount`; `bool isBarrier` | Deferred per-layer layout change recorded while a command buffer is open. |
| `VulkanApp::FrameCaptureParams` | `VulkanApp.hpp` | `std::string format = "png"`; `bool includeUi = false` | Arguments for `captureFrameImage()`. |

## Free functions

- `std::mutex& pipelineCompileMutex()` (`PipelineCompileLock.hpp`) — legacy process-wide compile mutex retained for compatibility; newer pipeline creation uses `PipelineRegistry`'s compile-credit semaphore (configurable concurrency, default one for RADV safety).
- `template <typename Fn> decltype(auto) withPipelineCompileLock(Fn&& fn)` — runs `fn` under `pipelineCompileMutex()`.
- `bool validationLayersRequested()` (`vulkan.hpp`) — true when `VK_VALIDATION` starts with `1`, `y`, `Y`, `t` or `T`.
- Constants in `vulkan.hpp`: `const uint32_t WIDTH = 1280`; `const uint32_t HEIGHT = 720`; `const bool enableValidationLayers` (debug: on unless `VULKAN_NO_VALIDATION` is set; release: `validationLayersRequested()`).

## Contracts

- Three frames are in flight (`VulkanApp::MAX_FRAMES_IN_FLIGHT`); per-frame images, descriptor sets and UBO slots are indexed by `getCurrentFrame()`.
- Each frame submission signals a strictly increasing `frameTimeline` value; the CPU waits on the oldest in-flight value at the start of the next frame. `imagesInFlight` records the timeline value that last acquired each swapchain image.
- `VulkanApp` owns `resources` and `stagingRing`; resources created through the app's factories are registered in `VulkanResourceManager`. GPU-safe destruction goes through `deferDestroyUntilFence()` / `deferDestroyUntilAllPending()`.
- Every `VkQueue` submission must hold `getQueueSubmitMutex(queue)`; aliased queue handles share one mutex. Fence operations go through the static serialized helpers because `VkFence` is externally synchronized.
- `recordTransitionBatch()` applies the same stage/access mapping and layout tracking as `recordTransitionImageLayoutLayer()`; swapchain images are skipped and items must refer to distinct `(image, layer-range)` subresources.
- Derived classes must not call `vkDeviceWaitIdle` in the render loop; `deviceWaitIdle()` is for shutdown or major rebuilds. Device-lost teardown calls `stopBackgroundThreads()` instead of `clean()`.
- `drawFrame()` gates its hitch probe on configuration: a frame above 100 ms prints `[frame] <ms> ms` with `VULKAN_BENCH_REPORT` set and at most once per second otherwise; `[frame] acquire-timeout` always prints. `GpuProfiler`'s `[gpu]` lines use the same split (every 32nd readback for benchmarks, at most once per second otherwise).
- With `VULKAN_HIDE_UI=1` the frame loop skips `ImGui_ImplGlfw_NewFrame()` (mouse/cursor/gamepad input poll) and seeds the display size itself; `ImGui::NewFrame()` and `ImGui::Render()` still run, so the input-event queue is drained and the frame contract used by the loading/boot path is unchanged.
- Related APIs: [`../API.md`](../API.md), [`../resources/API.md`](../resources/API.md), [`../streaming/API.md`](../streaming/API.md), [`../sync/API.md`](../sync/API.md), [`../pipeline/API.md`](../pipeline/API.md), [`../renderer/README.md`](../renderer/README.md).
