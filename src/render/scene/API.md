# `src/render/scene/` API

Shared scene-rendering infrastructure: the renderer lifecycle interface, the
scene orchestrator and its per-layer state, descriptor/queue helpers, the
slotted mesh allocators, chunk-build state machine and profiling types.

## Classes

### `Renderer` (`Renderer.hpp`)

Lifecycle interface implemented by every engine renderer.

- `virtual void cleanup(VulkanApp* app) = 0` — release GPU resources while the device is valid; called exactly once during teardown, never from a destructor unless `nullptr` is safe for that renderer.
- `virtual void setCmdState(CommandBufferState* state)` — attach the shared per-frame pipeline-bind tracker; the default stores it in the protected `cmdState`. Renderers recording on a worker thread must leave it `nullptr`.

### `SceneRenderer` (`SceneRenderer.hpp`) — public `Renderer`

Owns the shared scene state (per-layer chunk registries, publish queues,
descriptor sets, per-frame UBOs) and the subsystem renderers; the app records
its passes from `preRenderPass()`/`draw()`.

- `SceneRenderer()` / `~SceneRenderer()` — constructor creates the sub-renderers/settings and initializes two layer states; the destructor performs no Vulkan cleanup, so the owner must call `cleanup(app)` first.
- `void cleanup(VulkanApp* app) override` — destroys sub-renderers, pools and GPU resources.
- `void setCmdState(CommandBufferState* state) override` — forwards the tracker to every main-thread renderer.
- `void stopGenPools()` — drains layer generation pools; call only after all octree pools have stopped.
- `void setWorld(World* world)` / `World* world()` / `const World* world() const` — bind or query the world that owns chunks, octrees and the `ChunkManager`; must precede scene loading.
- `void beginInit(VulkanApp* app, TextureArrayManager* textureArrayManager)` — serial prologue plus the heavy renderer groups on worker threads.
- `bool pollInit()` — non-blocking “groups finished?” check.
- `void finishInit(VulkanApp* app, TextureArrayManager* textureArrayManager, MaterialManager* materialManager, const std::vector<WaterSettings>& waterParams, MaterialMixManager* materialMixManager = nullptr)` — joins the groups and performs main-thread wiring; forwards the mix manager to `VegetationRenderer::setMaterialMixManager()`, writes bindings 14–17 into the static set (with valid fallbacks when the manager is not ready) and writes Phase 9 atmosphere LUT bindings 49/50 from `SkyRenderer::getAtmosphereTransmittance*()`/`getAtmosphereSky*()` (when present).
- `bool initStarted() const` — whether `beginInit()` ran.
- `void updateTextureDescriptorSet(VulkanApp* app, TextureArrayManager* textureArrayManager)` — refresh the main set after a texture-array (re)allocation or a material-mix table change; a no-op when `StaticTextureSignature` is unchanged (the signature includes the binding 14–18 mixing sources, bindings 42–44 surface-mapping buffers, binding 45 procedural profile table, binding 46 lab composition table and bindings 47/48 Surface Effects sidecar buffers).
- `void setSurfaceMappingBuffers(const Buffer& data, VkDeviceSize dataSize, const Buffer& grid, VkDeviceSize gridSize, const Buffer& stats, VkDeviceSize statsSize)` — publishes the `SurfaceMappingManager` storage buffers for set-0 bindings 42–45 (classic descriptor writes and descriptor-buffer mirrors); invalidates the static texture signature when any handle/size changes.
- `void setProceduralMaterialBuffer(const Buffer& params, VkDeviceSize size)` — publishes the generator-owned 113-record procedural profile table for set-0 binding 45 (classic descriptor writes and descriptor-buffer mirrors); invalidates the static signature when handle/size changes.
- `void setProceduralLabBuffer(const Buffer& table, VkDeviceSize size)` — publishes the fixed Procedural Texture Lab composition table for set-0 binding 46 (classic writes, descriptor-buffer mirrors and tiled SceneView copies); invalidates the static signature when handle/size changes.
- `Buffer proceduralParamsBuffer_`, `VkDeviceSize proceduralParamsSize_` — binding-45 source aliasing the materials buffer until `ProceduralMaterialGenerator` publishes its table.
- `PostProcessSurfaceResources postProcessSurfaceResources(uint32_t frameIdx) const` — collect the frame scene UBO, materials/brush-map/water-params buffers and the four material texture arrays for `PostProcessRenderer::render()`; the post pass copies them into its own bindings 34–41.
- `void initDescriptorBuffers(VulkanApp* app)` / `void destroyDescriptorBuffers(VulkanApp* app)` — allocate/destroy the three per-frame host-visible descriptor buffers; no-op when descriptor buffers are unsupported or `SceneDescriptorLayout::descriptorBufferBindActive()` is false.
- `void writeStaticDescriptorsToBuffers(VulkanApp* app, TextureArrayManager* textureArrayManager)` — rewrite static set-0 bindings into every frame's descriptor buffer; no-op when the bind path is inactive or buffers are not ready.
- `bool hasDescriptorBuffers() const` — descriptor buffers exist and are ready.
- `bool descriptorBufferBindActive(VulkanApp* app) const` — true only when extension support, ready buffers and a capable layout all hold (false in Phase 1, so set-0 mirror buffers are neither allocated nor written).
- `void ensureLayerStates(size_t n)` — grow the per-layer state vector, creating generation pools on demand.
- `std::unordered_map<NodeID, Model3DVersion>& layerChunks(Layer::Id layer)`
- `std::recursive_mutex& layerMutex(Layer::Id layer)`
- `std::unordered_map<NodeID, PendingDeleteEntry>& layerPendingDeletes(Layer::Id layer)`
- `ThreadPool& layerGenPool(Layer::Id layer)`
- `size_t getLayerModelCount(Layer::Id layer) const`
- `LayerRendererType layerRendererType(Layer::Id layer) const` — routing from the active scene; falls back to water for layer 1 and solid otherwise.
- `IndirectRenderer* indirectForLayer(Layer::Id layer)` — the renderer currently serving that layer, or `nullptr` for the SDF-raymarched Water and Video layers.
- `size_t getRegisteredModelCount() const` — solid/opaque count across Solid-mapped layers.
- `size_t getStreamedMeshCount()` — published chunk entries across solid and water pools; main thread only.
- `size_t getPendingMeshCount() const` — results awaiting the main-thread drain.
- `StreamStats streamStats() const` — snapshot of the streaming diagnostics counters.
- `std::shared_ptr<const ChunkMeshProfileSnapshot> chunkMeshProfileSnapshot() const` — versioned, cached per-chunk build-profile snapshot.
- `void logChunkMeshProfiles() const` — aggregate summary, plus one line per chunk when `VULKAN_CHUNK_PROFILE` is set.
- `void removeAllLayerMeshes(Layer::Id layer)` — remove one layer's meshes from both indirect renderers and clear its state.
- `void removeAllMeshes()` — clear every layer's meshes.
- `void logMemoryUtilization()` — log used vs committed bytes for every mesh pool and debug stream.
- `void processNodeLayer(Scene& scene, Layer::Id layer, NodeID nid, OctreeNodeData& nodeData, GeometryHandler onGeometry, ThreadPool* poolOverride = nullptr)` — process one node of a layer; `GeometryHandler` is `const std::function<void(Layer::Id, NodeID, const LoDMesh&)>&`.
- `void collectDebugForChunk(Scene& scene, Layer::Id layer, NodeID nid, OctreeNodeData& nodeData, ThreadPool* poolOverride = nullptr)` — run the SDF-cube and/or mesh-bounding-box walks when the corresponding debug renderer is enabled.
- `bool buildChunkResident(Layer::Id layer, NodeID nid, OctreeNodeData& nodeData, uint8_t chunkLod, uint32_t version, OctreeTopologyInput& topoInput, IndirectRenderer& ir, GeometryHandler onGeometry, bool& published)` — GPU-resident chunk build into the packed pools; returns false when the GPU pass is unavailable, and `published` reports a settled revision.
- `void initSlottedMode(VulkanApp* app, uint32_t maxSolidChunks, uint32_t vertexBytesPerChunk = 1u << 20, uint32_t indexBytesPerChunk = 1u << 19)` — create slot pools/GPU buffers for solid and water; once on the main thread.
- `void processChunkSwapQueue()` — drain the swap queue and publish new mesh versions; call once per frame.
- `size_t getTransparentModelCount()`
- `void onSwapchainResized(VulkanApp* app, uint32_t width, uint32_t height)` — resize offscreen resources, including recreating the volumetric sunlight targets/descriptors with the new solid depth views.
- `void recreateVolumetricTargets(VulkanApp* app, float resolutionScale)` — idle-guarded recreation of the volumetric sunlight targets at the requested scale using the current solid render size/depth views.
- `void setVegetationRenderScale(float scale)` / `float vegetationRenderScale() const` — offscreen vegetation scale.
- `void recreateVegetationTargets(VulkanApp* app, uint32_t width, uint32_t height)` — idle-recreate the vegetation targets.
- `void drainPendingMeshes(std::deque<PendingMeshData>& out, size_t maxCount)` — drain the shared pending queue into a caller batch (main thread, before recording).
- `void processPendingMeshes(VulkanApp* app, std::deque<PendingMeshData>& batch)` — publish a drained batch through the per-layer routing and deferred-slot bookkeeping.
- `SkySettings& getSkySettings()` / `CloudSettings& getCloudSettings()` / `AtmosphereSettings& getAtmosphereSettings()` — settings owned by this renderer.
- `uint32_t getLastOpaqueVisible() const` / `uint32_t getLastTransparentVisible() const` — last frame's visible counts from the async readback.

Public state: per-frame `mainUniformBuffers`, `materialsBuffer`, `brushMapBuffer_`,
`waterParamsBuffer_`/`waterParamsBufferSize_`, `materialManagerPtr`,
`textureArrays_`; the owned
sub-renderers (`skyRenderer`, `postProcessRenderer`, `volumetricSunlightRenderer`, `matrixSphereRenderer`, `solidRenderer`,
`waterRenderer`, `videoRenderer`, `vegetationRenderer`, `brushRenderer`,
`octreeRaymarchRenderer`, `treeImpostorRenderer`, `foliageRenderer`,
`debugCubeRenderer`,
`boundingBoxRenderer`, `debugSDFRenderer`, `sdfRenderer`, `windRenderer`,
`windRaymarchRenderer`); `skySettings`, `cloudSettings`,
`atmosphereSettings`; `vegetationRenderScale_`; `streamStats_` and
`chunkMeshProfiles_` (telemetry);
`streamer`; `pendingMeshMutex`/`pendingMeshQueue` (thread-safe mesh queue);
and `frameCmdState`.

### `SceneDescriptorLayout` (`SceneDescriptorLayout.hpp`)

Builds the set-0 scene layout, per-frame main sets and the static set. Bindings 14–18 carry the material-mixing noise array, tables and explicit Texture Mixers, bindings 29–33 carry the sky resources (star map, lunar maps, GPU IFS aurora density array), bindings 42–46 carry surface-mapping and procedural profile/lab tables, bindings 47/48 carry the Surface Effects stack/layer sidecar buffers and bindings 49/50 carry the Phase 9 atmosphere transmittance LUT (`sampler2D`) and sky-view LUT (`sampler3D`); bindings 4, 8, 9, 10, 11, 19 and 20 are intentionally absent. The main layout carries no update-after-bind flags and no binding-flags pNext chain.

- `void create(VulkanApp& app)` — build layouts and allocate sets; after the descriptor pool exists and before any renderer writes the static set.
- `VkDescriptorSetLayout descriptorSetLayout() const`
- `VkDescriptorSetLayout brushParamsDescriptorSetLayout() const`
- `VkDescriptorSet staticDescriptorSet() const`
- `VkDescriptorSetLayout descriptorBufferQueryLayout() const` — query-only duplicate carrying `VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT`; `VK_NULL_HANDLE` when descriptor buffers are unsupported. Never used in pipeline layouts or set allocation.
- `bool descriptorBufferBindActive() const` — whether set-0 binding goes through descriptor buffers (classic sets remain authoritative while false).
- `VkDescriptorSet getMainDescriptorSet(uint32_t currentFrame) const` — round-robin by frame; null when no sets exist.
- `VkDescriptorSet getMainDescriptorSetForFrame(uint32_t idx) const` — bounds-checked slot lookup.
- `size_t getMainDescriptorSetCount() const`

### `SceneQueues` (`SceneQueues.hpp`)

Assigns scene roles to parallel graphics queues.

- `void configure(const std::vector<VkQueue>& pg, VkQueue graphicsQueue)` — take `vegetation`/`sdf`/`bbox`/`solid`/`sky`/`brush` from `pg[1..8]`; each role aliases `graphicsQueue` when the pool is too small.
- `VkQueue getVegetationQueue() const`
- `VkQueue getSdfQueue() const`
- `VkQueue getBoundingBoxQueue() const`
- `VkQueue getBrushQueue() const`
- `VkQueue getSolidQueue() const`
- `VkQueue getSkyQueue() const`

Public role fields mirror the getters: `vegetationQueue`, `sdfQueue`,
`bboxQueue`, `brushQueue`, `solidQueue`, `skyQueue`.

### `ChunkManager` (`ChunkManager.hpp`)

Move-only per-chunk state machine driving the async rebuild pipeline
(`Clean → Queued → BuildingCPU → UploadingGPU → ReadyToSwap`).

- `using ChunkId = uint64_t`
- `bool markDirty(ChunkId id, uint32_t version)` — queue a rebuild; coalesces requests already queued/building and returns true only for newly queued work.
- `void processSwapQueue()` — swap ready chunks to current; call once per frame on the main thread.
- `void removeChunk(ChunkId id)` / `void removeAll()` — drop one or all chunks.
- `void setSlotIndex(ChunkId id, uint32_t slotIndex)` / `uint32_t getSlotIndex(ChunkId id) const` — store/read the stable indirect slot (`UINT32_MAX` when unassigned).
- `ChunkEntry beginBuild(ChunkId id)` — `Queued → BuildingCPU`, returns the entry.
- `void finishBuild(ChunkId id, uint32_t version)` — `BuildingCPU → UploadingGPU`, records the uploaded version.
- `void finishUpload(ChunkId id)` — `UploadingGPU → ReadyToSwap`, appends to the swap queue.
- `void cancelRebuild(ChunkId id)` — any state → `Clean`.

Nested `ChunkEntry`: `state`, `currentVersion`, `pendingVersion`,
`slotIndex`, `version`, `queuedForRebuild`.

### `ChunkMeshProfileRegistry` (`ChunkMeshProfileRegistry.hpp`)

Thread-safe per-chunk build-profile store with a cached, sorted snapshot.

- `static constexpr double kLowUtilizationRatio = 0.25` — warning threshold.
- `void record(const ChunkMeshProfile& profile)` — insert/replace by `(layer, chunkId)`.
- `void erase(int32_t layer, uint32_t chunkId)`
- `void clearLayer(int32_t layer)`
- `void clear()`
- `std::shared_ptr<const ChunkMeshProfileSnapshot> snapshot() const` — rebuilds only when the generation changed; chunks sorted by `(layer, chunkId)`.

### `CommandBufferState` (`CommandBufferState.hpp`)

Per-command-buffer pipeline-bind cache; not thread-safe.

- `void reset()` — forget the last bound pipeline.
- `void bindGraphicsPipeline(VkCommandBuffer cmd, VkPipeline pipeline)` — skip redundant graphics binds.
- `void bindGraphicsDescriptorSets(VkCommandBuffer cmd, VkPipelineLayout layout, uint32_t firstSet, uint32_t setCount, const VkDescriptorSet* sets, uint32_t dynamicOffsetCount = 0, const uint32_t* dynamicOffsets = nullptr)`
- `void bindComputeDescriptorSets(VkCommandBuffer cmd, VkPipelineLayout layout, uint32_t firstSet, uint32_t setCount, const VkDescriptorSet* sets, uint32_t dynamicOffsetCount = 0, const uint32_t* dynamicOffsets = nullptr)`
- `void bindComputePipelineUnchecked(VkCommandBuffer cmd, VkPipeline pipeline)` — always binds.

Public field: `VkPipeline lastGraphicsPipeline`.

### `DescriptorAllocator` (`DescriptorAllocator.hpp`)

Layout/pool/set creation helper that registers every object with the resource
manager; failures throw `std::runtime_error`.

- `DescriptorAllocator(VkDevice device, VulkanApp* app)`
- `VkDescriptorSetLayout createLayout(const VkDescriptorSetLayoutBinding* bindings, uint32_t bindingCount, VkDescriptorSetLayoutCreateFlags flags = 0, const VkDescriptorBindingFlags* bindingFlags = nullptr, const char* name = "")`
- `VkDescriptorPool createPool(const VkDescriptorPoolSize* poolSizes, uint32_t poolSizeCount, uint32_t maxSets, VkDescriptorPoolCreateFlags flags = 0, const char* name = nullptr)`
- `VkDescriptorSet allocateSet(VkDescriptorPool pool, VkDescriptorSetLayout layout, const char* name = nullptr)` — thread-safe allocation through `VulkanApp`.
- `void allocateSets(VkDescriptorPool pool, VkDescriptorSetLayout layout, uint32_t count, VkDescriptorSet* outSets, const char* name = nullptr)`
- `void allocateSets(VkDescriptorPool pool, uint32_t count, const VkDescriptorSetLayout* layouts, VkDescriptorSet* outSets, const char* name = nullptr)`

Public fields: `device`, `app`.

### `DescriptorBuffer` (`DescriptorBuffer.hpp`)

Non-owning view of one host-visible descriptor buffer.

- `DescriptorBuffer()` / `DescriptorBuffer(VkDevice device, PFN_vkGetDescriptorEXT fpGetDescriptor, void* mapped, size_t size)`
- `bool valid() const`
- `void* at(size_t byteOffset) const` — mapped pointer or null when out of range.
- `size_t size() const`
- `bool writeBuffer(VkDeviceSize dstOffset, size_t dataSize, VkDescriptorType type, VkBuffer srcBuffer, VkDeviceSize srcOffset, VkDeviceSize range)`
- `bool writeImage(VkDeviceSize dstOffset, size_t dataSize, VkDescriptorType type, VkSampler sampler, VkImageView view, VkImageLayout layout)`

### `DescriptorBufferHelper` (`DescriptorBufferHelper.hpp`)

Stateless host-side descriptor write helpers.

- `static VkDeviceAddress bufferAddress(VkDevice device, VkBuffer buffer)` — 0 when the buffer lacks a device address.
- `static bool writeBufferDescriptor(VkDevice device, PFN_vkGetDescriptorEXT fpGetDescriptor, void* dst, size_t dataSize, VkDescriptorType type, VkDeviceAddress baseAddress, VkDeviceSize offset, VkDeviceSize range)` — uniform/storage buffers only.
- `static bool writeImageDescriptor(VkDevice device, PFN_vkGetDescriptorEXT fpGetDescriptor, void* dst, size_t dataSize, VkDescriptorType type, VkSampler sampler, VkImageView view, VkImageLayout layout)` — combined/sampled/storage/input images only.

### `DescriptorWriter` (`DescriptorWriter.hpp`)

Fluent batched `vkUpdateDescriptorSets` writer with stable descriptor-info
storage (`std::deque`).

- `explicit DescriptorWriter(VkDevice device)`
- `DescriptorWriter& writeBuffer(VkDescriptorSet dst, uint32_t binding, VkDescriptorType type, VkBuffer buffer, VkDeviceSize offset, VkDeviceSize range, uint32_t count = 1)`
- `DescriptorWriter& writeImage(VkDescriptorSet dst, uint32_t binding, VkDescriptorType type, VkSampler sampler, VkImageView view, VkImageLayout layout, uint32_t count = 1)`
- `void flush()` — one `vkUpdateDescriptorSets`, then clears.
- `void clear()` — drop pending writes.

### `SlotAllocator` (`SlotAllocator.hpp`)

Stable, non-compacting draw-entry slots; all public methods are thread-safe.

- `struct Slot { bool active; uint32_t vertexOffset; uint32_t vertexCapacity; uint32_t vertexCount; uint32_t indexOffset; uint32_t indexCapacity; uint32_t indexCount; }`
- `void reserve(uint32_t slotCount, uint32_t vertexCapacityPerSlot, uint32_t indexCapacityPerSlot)` — grow-only; existing slots are preserved.
- `uint32_t allocate(uint32_t neededVertices, uint32_t neededIndices)` — slot index or `UINT32_MAX` when exhausted; asserts the requested sizes fit.
- `uint32_t peakActiveCount() const`
- `void free(uint32_t slotIdx)` — recycle a slot; buffer data is not zeroed.
- `uint32_t activeCount() const`
- `uint32_t capacity() const`
- `template<typename F> void visitActive(F&& visitor) const` — visitor receives `(slotIndex, const Slot&)` under the lock.

### `PackedSpaceAllocator` (`PackedSpaceAllocator.hpp`)

Best-fit, non-compacting allocator for the shared vertex/index element pools;
all public methods are thread-safe.

- `struct Span { uint32_t offset; uint32_t size; }`
- `void reserve(uint32_t vertexElements, uint32_t indexElements)` — grow-only; new space is appended and adjacent free spans merged.
- `uint32_t allocateVertex(uint32_t n)` / `uint32_t allocateIndex(uint32_t n)` — element offset or `UINT32_MAX`.
- `void freeVertex(uint32_t offset, uint32_t n)` / `void freeIndex(uint32_t offset, uint32_t n)` — merge with neighbours.
- `uint32_t totalVertex() const` / `uint32_t totalIndex() const`
- `uint64_t usedVertex() const` / `uint64_t usedIndex() const`

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `ChunkState` | `ChunkState.hpp` | `Clean`, `Queued`, `BuildingCPU`, `UploadingGPU`, `ReadyToSwap` | `uint8_t` enum class; lifecycle states of a chunk mesh. |
| `ChunkMeshProfileStatus` | `ChunkMeshProfileStatus.hpp` | `Built = 0`, `Empty = 1`, `Failed = 2` | `uint8_t` enum class; written after each GPU topology build. |
| `ChunkMeshProfile` | `ChunkMeshProfile.hpp` | `chunkId`, `layer`, `lod`, `status`, `crossEdgeCount`, `maxSegmentsPerCrossEdge`, `vertexCapacity`, `indexCapacity`, `vertexCount`, `vertexExtent`, `indexCount`, `indexOverflow`, `vertexOverflow`, `invalidSlots`, `attempts`, `grew` | `kVertexStrideBytes = 64`, `kIndexStrideBytes = 4`; `statusName()`, `hasGeometry()`, `overflowed()`, `percent()`, `combinedUtilization()`, `vertexUtilization()`, `indexUtilization()`. |
| `ChunkMeshProfileAggregate` | `ChunkMeshProfileAggregate.hpp` | `chunks`, `built`, `empty`, `failed`, `overflowChunks`, `lowUtilizationChunks`, `crossEdges`, `vertexCapacity`, `indexCapacity`, `vertexCount`, `indexCount`, `vertexUtilization`, `indexUtilization`, `combinedUtilization`, `vertexStats`, `indexStats`, `combinedStats` | Totals-based utilization, not an average of percentages. |
| `ChunkMeshProfileSnapshot` | `ChunkMeshProfileSnapshot.hpp` | `std::vector<ChunkMeshProfile> chunks`, `ChunkMeshProfileAggregate aggregate` | Chunks sorted by `(layer, chunkId)`. |
| `ChunkMeshUtilizationStats` | `ChunkMeshUtilizationStats.hpp` | `min`, `max`, `mean`, `median` | Distribution of one utilization metric. |
| `StreamStats` | `StreamStats.hpp` | `topologyReady`, `topologyUpToDate`, `topologyUnavailable`, `residentBuilt`, `residentEmpty`, `residentFailed`, `cpuFallback` | Plain counters; diagnostic (`VULKAN_STREAM_DIAG`). |
| `StreamCounters` | `StreamCounters.hpp` | Same seven fields as `StreamStats` | `std::atomic<uint64_t>` relaxed counters written from the build path. |
| `RendererUtils::BarrierStats` | `BarrierStats.hpp` | static `frameCalls`, `frameImageBarriers`, `frameIndex` | `noteBarrier(uint64_t)`, `beginFrame()`, `endFrameReport(uint64_t warnThreshold = 20)`; reports when `VULKAN_BARRIER_STATS` is set. |
| `StaticTextureSignature` | `StaticTextureSignature.hpp` | `samplers[5]`, `views[5]`, `materials`, `waterParams`, `brushMap`, `mappingData`, `mappingGrid`, `mappingStats`, `proceduralParams`, `proceduralLab`, `surfaceEffectStacks`, `surfaceEffectLayers`, `mixNoiseSampler`, `mixNoiseView`, `materialGroups`, `terrainMixers`, `materialMixRefs`, `textureMixers`, `textureVersion`, `valid` | `matches(const StaticTextureSignature&) const`; `textureVersion` forces a refresh when handles are recycled; the mixing sources, surface-mapping buffers, procedural profile/lab tables and Surface Effects sidecar make a table/buffer (re)upload refresh the descriptors. |
| `Set0DescriptorBuffers` | `Set0DescriptorBuffers.hpp` | `std::vector<Buffer> buffers`, `std::vector<VkDeviceAddress> addresses`, `VkDeviceSize setSize`, `static constexpr uint32_t kMaxBinding = 50`, `std::array<VkDeviceSize, 51> bindingOffsets`, `bool ready` | Three host-visible set-0 descriptor buffers, one per frame; binding 50 is the highest offset (Phase 9 sky-view LUT). |
| `PostProcessSurfaceResources` | `post/PostProcessSurfaceResources.hpp` | `sceneUbo`/`sceneUboSize`, `materials`/`materialsSize`, `brushMap`/`brushMapSize`, `waterParams`/`waterParamsSize`, albedo/normal/roughness/AO sampler+view pairs | Scene-resource bundle for the atmospheric-SDF solid/water shading; filled by `SceneRenderer::postProcessSurfaceResources()`. |
| `RendererUtils::FullscreenPipelineOpts` | `FullscreenPipelineOpts.hpp` | `polygonMode`, `cullMode`, `frontFace`, `depthTestEnable`, `depthWriteEnable`, `depthCompareOp`, `colorAttachmentCount`, `colorFormats`, `blendEnable`, `descriptorBuffer` | Defaults: fill, no cull, CCW, depth off, no blend. `colorFormats` overrides `colorAttachmentCount` when non-empty. |
| `PendingDeleteEntry` | `PendingDeleteEntry.hpp` | `slotIndex = UINT32_MAX`, `birthFrame = 0` | Deferred mesh-slot free, aged out after `MAX_FRAMES_IN_FLIGHT`. |
| `SceneLayerState` | `SceneLayerState.hpp` | `std::unordered_map<NodeID, Model3DVersion> chunks`, `std::unordered_map<NodeID, PendingDeleteEntry> pendingDeletes`, `std::unique_ptr<std::recursive_mutex> mutex`, `std::unique_ptr<ThreadPool> genPool` | Heap-owned per layer so published references stay stable; constructor creates mutex and pool. |

## Free functions

Namespace `RendererUtils` (`RendererUtils.hpp`), all inline except
`BarrierStats::endFrameReport` and `createImage2DWithVma` (implemented in `RendererUtils.cpp`):

- `inline constexpr uint32_t kBladeCount = 12` / `kBladeVertsPerTuft = 36` / `kBladeIndicesPerTuft = 36` — shared blade-tuft base mesh.
- `void createImage2DWithVma(VkDevice device, VulkanApp* app, uint32_t width, uint32_t height, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect, const char* name, VkImage& outImage, VmaAllocation& outAllocation, VkDeviceMemory& outMemory, VkImageView& outView)` — VMA image, view and resource-manager registration; throws on failure.
- `VkPipeline buildFullscreenPipeline(VkDevice device, VulkanApp* app, VkFormat colorFormat, VkFormat depthFormat, VkPipelineLayout layout, const std::vector<VkPipelineShaderStageCreateInfo>& stages, const FullscreenPipelineOpts& opts, const char* name)` — no vertex input, dynamic viewport/scissor, dynamic rendering; builds a canonical `GraphicsPipelineDesc`, routes through `PipelineManager::getOrCreateGraphics` (canonical layout key, stage content keys, normalised blend state) and throws on failure. Shared shader modules/layouts and duplicate fullscreen pipelines are reused across renderers.
- `void transitionImageLayout(VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout, VkAccessFlags2 srcAccess, VkAccessFlags2 dstAccess, VkPipelineStageFlags2 srcStage, VkPipelineStageFlags2 dstStage, VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT, uint32_t baseLayer = 0, uint32_t layerCount = 1)` — single-subresource Sync2 barrier; feeds `BarrierStats`.
- `void beginDepthOnlyPass(VkCommandBuffer cmd, VkImageView depthImageView, uint32_t width, uint32_t height, float clearDepth)` — clear depth, full-target viewport/scissor.
- `void endDepthOnlyPass(VkCommandBuffer cmd)` — ends the dynamic-rendering scope.
- `void beginColorDepthPass(VkCommandBuffer cmd, VkImageView colorImageView, VkImageView depthImageView, uint32_t width, uint32_t height, const VkClearValue& colorClear, const VkClearValue& depthClear)` — clear both attachments.
- `void beginColorDepthPassLoadDepth(VkCommandBuffer cmd, VkImageView colorImageView, VkImageView depthImageView, uint32_t width, uint32_t height, const VkClearValue& colorClear)` — clears color, keeps existing depth (`loadOp = LOAD`).

## Contracts

- **Lifecycle** — construct, `init()`, optional `setCmdState()`, record per frame, then `cleanup(app)` while the device is valid. `cleanup()` is called exactly once; destructors are only null-safe fallbacks. Resources are destroyed in reverse creation order.
- **Threading** — `CommandBufferState` is not thread-safe; each concurrent recorder needs its own tracker, and worker-thread renderers leave `cmdState` null. `SlotAllocator` and `PackedSpaceAllocator` are mutex-guarded. `ChunkManager` uses a state mutex plus a separate swap mutex, and `processSwapQueue()`/`getSlotIndex()` are main-thread oriented.
- **Frames in flight** — per-frame targets and descriptor sets are sized `MAX_FRAMES_IN_FLIGHT` (3) and indexed by `VulkanApp::getCurrentFrame()`. Static set-0 writes are skipped via `StaticTextureSignature`; set-0 descriptor-buffer mirrors are neither allocated nor written while `SceneDescriptorLayout::descriptorBufferBindActive()` is false, and are populated on the same events as the classic sets once the bind path is active.
- **Descriptor sets** — the scene set is a fixed, non-array layout (frame UBO, albedo/normal/height/roughness/AO arrays, materials, sky, water params, hierarchical material-mixing noise + tables at 14–18, wind field, brush image table, all-sky photo, lunar albedo/normal/surface maps, GPU IFS aurora density texture at 33, surface mapping 42–44, procedural profile 45, Lab table 46, Surface Effects sidecar 47/48 and Phase 9 atmosphere LUTs 49/50). Bindings 4, 8, 9, 10, 11, 19 and 20 are deliberate holes (retired CSM cascades, retired water render UBO, retired 360° cubemap and removed SSR colour/depth sources). Binding 33 is the 256x256 RGBA32F 3-layer aurora 2D array, bound as a combined image sampler at `VK_IMAGE_LAYOUT_GENERAL` because the aurora compute resolve pass rewrites the current frame's layer in place; bindings 49/50 are the Phase 9 64×32 transmittance `sampler2D` and 32×24×24 sky-view `sampler3D` LUTs at `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`, updated in place by `SkyRenderer` without descriptor rewrites. When the Phase-1 descriptor-buffer path is active, `writeStaticDescriptorsToBuffers()` mirrors bindings 14–18, 33 and 49/50 (with the same layouts) and `initDescriptorBuffers()` queries offsets for all set-0 bindings including 49/50 (`kMaxBinding = 50`). The query-only layout exists solely for `vkGetDescriptorSetLayoutSizeEXT`/`vkGetDescriptorSetLayoutBindingOffsetEXT`, and set-0 descriptor-buffer buffers are neither allocated nor written while `descriptorBufferBindActive()` is false.
- **Chunk invariants** — slots and packed spans are never compacted; a slot/span is valid until explicitly freed. A replaced span is released only after the replacement upload retires, so in-flight frames never read freed data.
- **Related API** — [`brush/API.md`](brush/API.md), [`debug/API.md`](debug/API.md), [`foliage/API.md`](foliage/API.md), [`indirect/API.md`](indirect/API.md), [`octree/API.md`](octree/API.md), [`post/API.md`](post/API.md), [`sceneview/API.md`](sceneview/API.md), [`src/geometry/sdf/API.md`](src/geometry/sdf/API.md), [`tree/API.md`](tree/API.md), [`src/world/vegetation/API.md`](src/world/vegetation/API.md); overview in [`README.md`](README.md).

### SceneRenderer Phase 5 helper
- `void invalidateChunkPointerState(Layer::Id layer)` — clears CPU-only pointer-keyed per-layer chunk/pending-delete state and pending mesh queue entries for the layer; never frees GPU slots or changes `ChunkManager`/`IndirectRenderer` ownership.
