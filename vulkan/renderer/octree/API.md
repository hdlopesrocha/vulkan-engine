# `vulkan/renderer/octree/` API

Octree SDF raymarch terrain path: revision-shared node-table buffers, set-2
descriptors, the traversal/shading split pair and the derive compute pass.

## Classes

### `OctreeRaymarchRenderer` (`OctreeRaymarchRenderer.hpp`) — public `Renderer`

Owns the set-2 node-table layout/sets, revision-shared node/root/payload
buffers, the fullscreen raymarch pipelines and the per-frame hit-record images.

- `static constexpr uint32_t RAYMARCH_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT`
- `static constexpr uint32_t HIT_RECORD_ATTACHMENTS = 3` — fixed hit-record attachment count, mirrored by the trace output locations and the set-3 sampler bindings.
- `static constexpr VkFormat HIT_RECORD_FORMAT = VK_FORMAT_R32G32B32A32_SFLOAT`
- `static constexpr size_t NODE_CAP = 3145728` — CPU-side node cap (96 B per record per slot, plus derived payload); sized for the wide Lisbon map, roads, monuments and global tree layers.
- `static constexpr size_t ROOT_CAP = 256` — one root per visible terrain layer; extra layers are ignored.
- `static constexpr uint32_t kPrimaryStepsMin = 64` / `kPrimaryStepsMax = 1024` / `kPrimaryStepsDefault = 1024` — clamp range and default for the primary camera-march step budget (`VULKAN_PRIMARY_STEPS`); the default equals the shader's `RM_MAX_STEPS`.
- `OctreeRaymarchRenderer()` / `~OctreeRaymarchRenderer() override`
- `void init(VulkanApp* app)` — build set-2 layout/pool/sets, the raymarch pipelines and the lazy per-frame table buffers.
- `void cleanup(VulkanApp* app) override`
- `size_t maxNodes() const` — largest node count addressable by the device's storage-buffer descriptor range; pass to `Scene::buildRaymarchTable`.
- `void setHiddenRootMask(uint32_t mask)` / `uint32_t hiddenRootMask() const` — per-frame root visibility bits; bit `i` silences table root `i` in every march. Recompute whenever the table revision changes.
- `void setVisibleRootCount(uint32_t count)` / `uint32_t visibleRootCount() const` — leading root entries the shader visits. `MyApp` trims a hidden scene-forest tail so those roots are not looped over at all; `UINT32_MAX` (default) uses the full revision root count.
- `void upload(uint32_t frameIndex, const OctreeRaymarchTable& table)` — publish a table into the frame slot; cheap when the slot already holds this revision. An actual upload stages the node/root arrays into device-local buffers via `createDeviceLocalBuffer()` and marks the slot for `recordDerive()`.
- `void recordDerive(VkCommandBuffer cmd, uint32_t frameIndex)` — publish the host writes and run the once-per-revision `OctreeDerive.comp` payload pass before the march; must be outside any dynamic-rendering scope.
- `void recordHostWriteBarrier(VkCommandBuffer cmd)` — compatibility hook; the node/root tables are immutable device-local uploads and the transfer→shader barrier is recorded by the upload submission, so this is a no-op for the current path.
- `void draw(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex, uint32_t width, uint32_t height, VkDescriptorSet mainSet, VkDescriptorSet brushSet)` — record the single-pass fullscreen march into an already-begun solid color+depth scope.
- `static bool needsMarchTelemetry(int debugMode)` — true for debug views that read march-local telemetry and therefore require the single-pass pipeline.
- `bool recordTraversalPass(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex, uint32_t width, uint32_t height, VkImageView depthView, VkDescriptorSet mainSet, VkDescriptorSet brushSet, int debugMode)` — pass 1: hit-record + depth scope, traversal draw and the record→shading barrier; leaves the hit-record images `SHADER_READ_ONLY_OPTIMAL`. Call outside dynamic rendering, before the solid scope. Returns true when the split path was recorded (then open the solid scope with `beginColorDepthPassLoadDepth()` and call `drawShading()`).
- `void drawShading(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex, uint32_t width, uint32_t height, VkDescriptorSet mainSet, VkDescriptorSet brushSet)` — pass 2: hit record → final color; records only the fullscreen draw and never touches depth.
- `void onSwapchainResized(VulkanApp* app, uint32_t width, uint32_t height)` — recreate the per-frame hit-record images; idle-safe.

Nested `PushConstants`: `glm::vec4 viewport` (`xy` = solid extent), `uint32_t rootCount`, `uint32_t tableVersion` (low 32 bits), `uint32_t nodeCount`, `uint32_t flags` (bit 1 = cheap child-exit test), `uint32_t hiddenRootMask`, `uint32_t primarySteps` (`VULKAN_PRIMARY_STEPS`, 64..1024, default 1024); `static_assert`s pin `hiddenRootMask` at offset 32 and `primarySteps` at offset 36 to match `OctreeRaymarchPush`.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `OctreeRaymarchRenderer::PushConstants` | `OctreeRaymarchRenderer.hpp` | `viewport`, `rootCount`, `tableVersion`, `nodeCount`, `flags`, `hiddenRootMask`, `primarySteps` | Must stay layout-identical to the GLSL push-constant block. |

## Free functions

None.

## Contracts

- **Table lifetime** — each immutable revision is shared by every frame slot displaying it; a user count reaches zero only after the last slot's fence, then the buffers are destroyed. `upload()` must run after the frame-slot fence wait (host rewrites mapped buffers).
- **Synchronization** — `recordDerive()` and the host-to-GPU publish barrier are recorded before `vkCmdBeginRendering`; the node buffer is persistently mapped and written with plain `memcpy`. The split pair uses two dynamic-rendering scopes because the hit-record layout transition needs a pipeline barrier, which is illegal inside a rendering instance.
- **Path selection** — debug views whose pixels read march-local telemetry (`needsMarchTelemetry()`) use the single-pass pipeline; every other view uses the traversal + shading pair. `VULKAN_OCTREE_SINGLE_PASS=1` forces the single-pass path for every frame. `DebugMode::PrimaryMarchIterations` (64) is deliberately not a telemetry view: the traversal writes its counter into the hit record, so the split pair renders it (the forced single-pass escape hatch falls back to normal shading, like any mode it does not implement).
- **Primary step budget** — `VULKAN_PRIMARY_STEPS` is read once in `init()`, clamped to `[kPrimaryStepsMin, kPrimaryStepsMax]`, logged (one line per run, so an A/B log states its variant) and pushed as `PushConstants::primarySteps` by all three raymarch draws. Default 1024 reproduces the shader's `RM_MAX_STEPS`; the displaced-band cap (`RM_DISPLACEMENT_STEPS` 512) and the shadow/reflection budgets are unchanged. Invalid values log a warning and keep the default.
- **Content** — the table covers every terrain layer (Solid + Water); the shader marches all roots and keeps the nearest hit, so solid and water occlude each other in one pass. `setHiddenRootMask()` hides a root without a table rebuild or upload.
- **Cap behavior** — the breadth-first table build stores shallow levels whole and prunes the deepest surface children past `NODE_CAP`; if the global cap would prune any layer, `LocalScene` retries with an equal per-layer budget and logs a hard error if the cap cannot hold every layer. The parent's trilinear field keeps pruned regions continuous. `maxNodes()` reflects the device limit and must be passed to the CPU table builder.
- **Related API** — [`../API.md`](../API.md), [`../sceneview/API.md`](../sceneview/API.md), [`../post/API.md`](../post/API.md); design notes in [`../../../docs/raymarch-octree.tex`](../../../docs/raymarch-octree.tex) and [`../../../docs/gpu_octree_meshing.tex`](../../../docs/gpu_octree_meshing.tex); overview in [`README.md`](README.md).

- `VULKAN_WATER_DISTANCE_CAPS=1` sets `kFlagsWaterDistanceCaps` in `PushConstants::flags`; the water shading body then applies the opt-in `RM_WATER_*` distance caps. Default off keeps the pre-T2 water image.
