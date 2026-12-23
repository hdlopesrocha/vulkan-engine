# `src/render/passes/vegetation/` API

Public surface of the procedural vegetation renderer and its Fibonacci-view impostor capture.

## Classes

### `VegetationRenderer` (`VegetationRenderer.hpp`)

Per-chunk legacy/selectable bladed-grass instance renderer with its own offscreen targets and the shared vector-fBm wind field; derives from `Renderer`. The default SDF-repetition grass/leaf path lives in `SdfRenderer`.
- `explicit VegetationRenderer()` — constructs an empty renderer.
- `~VegetationRenderer()` — empty destructor body; the caller must run `cleanup(app)`.
- `void init()` — leaves every tornado slot inactive (`TornadoSettings::active = false` for all four) so the shared field starts with ambient fBm wind only; funnels are opt-in from the Wind widget. The legacy default 35 m/s funnel at the origin is removed. Vertex wind sway/drag scales by `clamp(billboardScale/10, 0.05, 2.0)` in `VegetationRenderer.vert`.
- `void init(VulkanApp* app)` — stores `app` and creates the blade/depth and single-pass impostor color pipelines, VBOs, global/wind descriptor resources and wind UBOs. Blade/depth layouts are `{set 0 global, set 1 wind}`; the impostor layout is `{set 0 global, set 1 impostor (4 bindings), set 2 wind}`.
- `void cleanup(VulkanApp* app) override` — destroys per-chunk buffers, culling resources and wind buffers; the app pointer is taken from the preceding `init(VulkanApp*)`.
- `void setTextureArrayManager(TextureArrayManager* mgr)` — stores the texture-array manager pointer for the retained GPU-placement fallback only; the live blade pipelines bind no billboard texture descriptor set and there is no reallocation listener.
- `void setSolidIndirectRenderer(IndirectRenderer* ir)` — registers the solid `IndirectRenderer` whose merged dispatch also emits blade/impostor commands.
- `void setMaterialMixManager(MaterialMixManager* mgr)` — registers the GPU material-mix tables (`MaterialMixManager`) used by the retained `VegetationPlacement.comp` dispatch (bindings 14–17 of its own descriptor set). The live CPU path consumes the same data through `MaterialVegetationContext`; `SceneRenderer::finishInit()` calls this. Null-safe; the pointer must outlive the renderer.
- `void generateChunkInstancesCPU(NodeID chunkId, const std::vector<glm::vec3>& positions, const std::vector<glm::vec3>& normals, const std::vector<int>& brushIndices, const std::vector<uint32_t>& grassIndices, const glm::vec3& chunkCenter, uint32_t instancesPerTriangle, VulkanApp* app, uint32_t seed = 1337)` — enqueues CPU placement for one chunk; a chunk without grass triangles has its previous instances cleared.
- `void generateForSamples(VulkanApp* app, NodeID nid, const std::vector<glm::vec3>& positions, const std::vector<glm::vec3>& normals, const std::vector<int>& brushes)` — enqueues placement for host-sampled SDF surface points (degenerate triangle slots).
- `void generateForGpuChunk(VulkanApp* app, NodeID nid, uint32_t baseVertex, uint32_t vertexCount, uint32_t firstIndex, uint32_t indexCount, const glm::vec3& boundsMin, const glm::vec3& boundsMax)` — enqueues a GPU-resident chunk publish from the solid renderer's packed mesh span.
- `void processPendingChunks(uint32_t maxChunks)` — drains up to `maxChunks` queued chunks (GPU placement when available, otherwise CPU).
- `size_t pendingChunkCount() const` — chunks still waiting in the queue.
- `void clearAllInstances()` — drops every chunk's instance data and abandons in-flight consolidation generations.
- `void drawDepth(VulkanApp* app, VkCommandBuffer& commandBuffer, const glm::vec3& cameraPos)` — depth-only blade prepass (impostors are single-pass in `drawColor`).
- `void drawColor(VulkanApp* app, VkCommandBuffer& commandBuffer, const glm::vec3& cameraPos, bool drawBillboards = true, bool drawImpostors = true)` — color pass with `LESS_OR_EQUAL` and no depth write; flags skip the blade or captured-blade pass.
- `void recordReadBarriers(VkCommandBuffer& commandBuffer)` — records the chunk-buffer read barriers; thread-safe and version-gated.
- `bool hasDrawContent() const` — true iff a fence-complete consolidation exists and reports a non-zero chunk/instance set.
- `bool beginVegPass(bool wantDraw, bool hasContent)` — unified veg-pass skip arbiter with transition and warmup guards; false only for steady-empty frames.
- `void createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height)` — creates the per-frame vegetation color+depth images.
- `void destroyRenderTargets(VulkanApp* app)` — destroys the vegetation targets.
- `void preallocate(VulkanApp* app, uint32_t maxChunks = kMaxVegChunks, uint32_t maxInstancesPerChunk = kMaxVegInstancesPerChunk)` — allocates all culling buffers to worst-case capacity in one init-time burst; idempotent for equal sizes.
- `void consolidateChunks(VulkanApp* app)` — builds the concatenated instance buffer, per-chunk metadata and baked heights for GPU culling.
- `bool pollConsolidation()` — publishes a fence-complete consolidation generation; returns true when a new generation completed.
- `void prepareCull()` — publishes the flat chunk table and binds it to descriptor binding 24 of the solid merged cull dispatch (`IndirectRenderer::setMainVegChunkInfo`), then hands the chunk count and command buffers over; must be called outside any render pass and cycles the triple-buffered cull slots.
- `void updateWindParamsUBO(const glm::vec3& cameraPos)` — update the per-frame wind params UBO before any wind-consuming draw.
- `void updateWindFieldUBO()` — packs and uploads the shared wind-field UBO (set 0 binding 27) with write-on-change caching.
- `Buffer getWindFieldBuffer() const` — scene-owned shared wind-field buffer for binding into the main sets.
- `void setWindTime(float timeSeconds)` — sets the per-frame clock and runs `updateWindFieldUBO()`.
- `WindSettings& getWindSettings()` / `const WindSettings& getWindSettings() const` — blade/wind tuning accessors.
- `WindFieldSettings& getWindFieldSettings()` / `const WindFieldSettings& getWindFieldSettings() const` — shared wind-field tuning accessors.
- `DistanceDensitySettings& getDistanceDensitySettings()` / `const DistanceDensitySettings& getDistanceDensitySettings() const` — impostor distance-density accessors.
- `void setImpostorData(VulkanApp* app, VkImageView albedoArray60, VkImageView normalArray60, VkSampler sampler, VkImageView depthArray60, VkBuffer captureInvVPBuf, VkFence captureFence = VK_NULL_HANDLE)` — binds the 60-layer capture arrays, the required depth array (set 1 binding 2), the required per-layer inverse-VP buffer (set 1 binding 3) and the optional capture fence to wait before first sampling. All views/sampler/buffer must be non-null; missing resources are logged and ignored. The single-pass impostor color pipeline writes `gl_FragDepth`; there is no separate impostor depth pipeline.
- `void setImpostorDistance(float dist)` — distance beyond which blades become impostor quads; `0` disables impostors.
- `void setConsolidationWait(VkSemaphore sem, uint64_t value)` — cross-queue guard applied to the consolidation copy; `VK_NULL_HANDLE` skips the wait.
- `VkImageView getVegColorView(uint32_t frameIndex) const`, `VkImageView getVegDepthView(uint32_t frameIndex) const`, `VkImage getVegColorImage(uint32_t frameIndex) const`, `VkImage getVegDepthImage(uint32_t frameIndex) const` — offscreen target accessors, `VK_NULL_HANDLE` when the slot is out of range.
- `uint32_t getVegWidth() const` / `uint32_t getVegHeight() const` — offscreen target dimensions.
- `VkImageLayout getVegColorLayout(uint32_t frameIndex) const` / `VkImageLayout getVegDepthLayout(uint32_t frameIndex) const` — tracked layouts, `VK_IMAGE_LAYOUT_UNDEFINED` when out of range.
- `void setVegColorLayout(uint32_t frameIndex, VkImageLayout lay)` / `void setVegDepthLayout(uint32_t frameIndex, VkImageLayout lay)` — update tracked layouts; out-of-range slots are ignored.
- `size_t getChunkCount() const` / `size_t getInstanceTotal() const` — chunk and instance counts.
- `void logUtilization() const` — logs pool utilization against the fixed reservation.

Public fields: `float billboardScale = 10.0f`, `uint32_t billboardCount = 3` (blade variants: meadow, lawn, dry).

Public constants: `static constexpr uint32_t VEG_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT`, `kVegSkipWarmupFrames = 3`, `kInstanceStride = sizeof(glm::vec4) * 2`, `kMaxVegChunks = 65536`, `kMaxVegInstancesPerChunk = 128`, `kMaxVegInstances = kMaxVegChunks * kMaxVegInstancesPerChunk` (the total 8.4M-instance reservation is unchanged; the chunk ceiling now covers raymarch placement buckets, which reach ~36k in Madeira).

### `ImpostorCapture` (`ImpostorCapture.hpp`)

Captures 20 Fibonacci viewpoints for each of 3 billboard types into 60-layer albedo, normal and depth arrays; derives from `Renderer`.
- `static constexpr uint32_t NUM_VIEWS = 20`, `NUM_BILLBOARD_TYPES = 3`, `TOTAL_LAYERS = NUM_BILLBOARD_TYPES * NUM_VIEWS`, `TEX_SIZE = 256`, `NUM_INSTANCES = 1`, `kCaptureMips = 9`.
- `void init(VulkanApp* app)` — allocates capture images, depth, the single-set pipeline (set 0 dynamic per-view `CaptureUBO`), UBOs and its plain write-once descriptor pool/set (freeable for teardown, no `UPDATE_AFTER_BIND`). The capture path has no texture-sampler set and no wind-params set (`windEnabled` stays 0; the `VEG_CAPTURE` shader variant declares no wind-params binding).
- `void cleanup(VulkanApp* app) override` — destroys all capture resources.
- `VkFence captureAllAsync(VulkanApp* app, VkImageView albedoView, VkImageView normalView, VkImageView opacityView, VkSampler sampler, float billboardScale)` — stages all types and issues one submit for all 60 views; the returned fence signals when every layer is in `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`.
- `bool isReady() const` — true once at least one billboard type has been captured.
- `VkDescriptorSet getImGuiDescSet(uint32_t billboardType, uint32_t viewIdx) const` — ImGui descriptor set for an albedo view.
- `const glm::vec3& getViewDir(uint32_t viewIdx) const` — world-space direction from camera to billboard center for view `viewIdx`.
- `uint32_t closestView(const glm::vec3& dir) const` — view index with the greatest dot product against `dir`.
- `VkImageView getCaptureArrayView() const`, `VkImageView getCaptureNormalArrayView() const`, `VkImageView getCaptureDepthArrayView() const` — full 60-layer array views.
- `VkBuffer getCaptureInvVPBuffer() const` — per-layer capture inverse-VP storage buffer for depth reprojection.
- `VkSampler getCaptureArraySampler() const` — scene sampler created at init.
- `VkDescriptorSet getImGuiNormalDescSet(uint32_t billboardType, uint32_t viewIdx) const` / `VkDescriptorSet getImGuiDepthDescSet(uint32_t billboardType, uint32_t viewIdx) const` — ImGui descriptor sets for normal/depth views.
- `void destroyImGuiDescSets()` / `void invalidateImGuiDescriptors()` / `void recreateAllImGuiDescSets(VulkanApp* app)` — drop and rebuild the ImGui-only descriptor sets after array changes.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `VegetationRenderer::WindSettings` | `../../../weather/WindSettings.hpp` (aliased in `VegetationRenderer.hpp`) | `bool enabled`; `float speed`; `float fbmFrequency`; `int fbmOctaves`; `float fbmLacunarity`, `fbmGain`, `fbmAmplitude`, `fbmVertical`, `fbmSeed`; `float strength`, `leanVelocity`, `swirlVelocity`, `baseFrequency`, `gustFrequency`, `gustStrength`, `skewAmount`, `trunkStiffness`, `noiseScale`, `verticalFlutter`, `turbulence` | Shared vector-fBm field plus per-blade sway tuning. Declared in `src/world/weather/` (weather-owned block) and re-exported here as `using WindSettings = weather::WindSettings;`. |
| `VegetationRenderer::WindPushConstants` | `VegetationRenderer.hpp` | `float billboardScale = 1.0f`, `windEnabled = 1.0f`, `windTime = 0.0f`, `impostorDistance = 0.0f` | 16-byte push constant block shared by blade and impostor passes. |
| `VegetationRenderer::DistanceDensitySettings` | `VegetationRenderer.hpp` | `bool enabled`; `float fullDensityDistance = 1200.0f`, `minDensityDistance = 4096.0f`, `minDensityFactor = 0.50f` | Impostor-only distance thinning; blades never thin. |

## Free functions

None declared in this folder.

## Contracts

- `drawDepth()`/`drawColor()` require an active vegetation rendering scope and are recorded on the vegetation worker; the composite resolves occlusion against solid depth in `PostProcessRenderer`, so no depth is shared with the solid pass.
- `preallocate()` runs once during `SceneRenderer` init before scene loading; `consolidateChunks()` runs after chunk generation. `prepareCull()` must run outside any render pass (compute). Culling and compaction consume only a fence-complete consolidation generation; `pollConsolidation()` publishes generations independently of later chunk publishes.
- `processPendingChunks()` is main-thread; it batches one staging buffer per drain and defers publishes behind a fence. `clearAllInstances()` abandons in-flight generations.
- `setImpostorData()`'s `captureFence` and `captureAllAsync()`'s returned fence must be waited (via `VulkanApp::waitFence`) before first sampling; frame fences do not cover capture. The impostor set 1 layout unconditionally declares four bindings (albedo, normal, depth, inverse-VP), so depth and inverse-VP are mandatory.
- Descriptor set layout: blade/depth pipelines use set 0 (scene/global) and set 1 (wind params); the impostor pipeline uses set 0 (global), set 1 (impostor color: albedo/normal/depth/inverse-VP) and set 2 (wind params). No legacy billboard texture set (set 1 for blades) exists and no `UPDATE_AFTER_BIND` descriptor resources are used by this renderer.
- The shared `WindField` buffer (set 0 binding 27) is owned here and bound by every wind consumer; `updateWindFieldUBO()` writes only on change.
- The retained GPU placement set is a private layout (bindings 0–3 plus 14–17) created by `ensurePlacementPipeline()`; `setMaterialMixManager()` must be called before the first dispatch so those descriptors can be written. It is not the live path: `init(VulkanApp*)` forces `useGpuPlacement = false` and live grass comes from CPU placement backed by `MaterialVegetationContext`.
- Instance records are 32 B (`kInstanceStride = sizeof(glm::vec4) * 2`); `vec4[1].w` carries the dominant terrain material for the blade tint. Adding a per-instance field means changing `src/world/vegetation/GrassPlacement.cpp`, `VegetationPlacement.comp` and `VegetationRenderer.frag` together.
- `init()` starts with no active tornado (ambient shared wind only); the vertex shader multiplies the shared drag offset and `windParams.windStrength` amplitude by `clamp(billboardScale/10, 0.05, 2.0)` so sub-metre diorama tufts stay proportional while normal-scale grass keeps the authored sway.
- See [`README.md`](README.md), [`../solid/API.md`](../solid/API.md), [`../wind/API.md`](../wind/API.md), [`../../ubo/WindField.hpp`](../../ubo/WindField.hpp) and [`../../../docs/specs/material_mixing.md`](../../../docs/specs/material_mixing.md).
