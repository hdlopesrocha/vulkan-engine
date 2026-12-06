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
- `static constexpr size_t NODE_CAP = 4194304` — CPU-side node cap (96 B per record per slot ≈ 384 MiB, plus derived payload); raised for Madeira's 642 km of OSM road bench and 103 km of tunnel voids (~3.2M stored nodes), while Lisbon stays at ~2.43M. `upload()` refuses a larger table instead of truncating it.
- `static constexpr size_t SHADER_MAX_ROOTS = 16` — hard publish gate mirroring `RM_MAX_ROOTS` in `shaders/includes/octree/RaymarchPrelude.glsl` (fixed-size root-interval arrays). Lisbon sits exactly at 16/16; `upload()` refuses (and logs) a table with more roots. Raising this requires raising the GLSL constant and rebuilding the shaders.
- `static constexpr size_t ROOT_CAP = 256` — sized ceiling for the root buffer/descriptor model; inactive while `SHADER_MAX_ROOTS` is the publish gate (a future paged root table would use it as the page capacity).
- `static constexpr uint32_t kPrimaryStepsMin = 64` / `kPrimaryStepsMax = 1024` / `kPrimaryStepsDefault = 1024` — clamp range and default for the primary camera-march step budget (`VULKAN_PRIMARY_STEPS`); the default equals the shader's `RM_MAX_STEPS`.
- `OctreeRaymarchRenderer()` / `~OctreeRaymarchRenderer() override`
- `void init(VulkanApp* app)` — build set-2 layout/pool/sets, the raymarch pipelines and the lazy per-frame table buffers.
- `void cleanup(VulkanApp* app) override`
- `size_t maxNodes() const` — largest node count addressable by the device's storage-buffer descriptor range; pass to `Scene::buildRaymarchTable`.
- `void setHiddenRootMask(uint32_t mask)` / `uint32_t hiddenRootMask() const` — per-frame root visibility bits; bit `i` silences table root `i` in every march. Recompute whenever the table revision changes.
- `void setVisibleRootCount(uint32_t count)` / `uint32_t visibleRootCount() const` — leading root entries the shader visits. `MyApp` trims a hidden scene-forest tail so those roots are not looped over at all; `UINT32_MAX` (default) uses the full revision root count.
- `void upload(uint32_t frameIndex, const OctreeRaymarchTable& table)` — publish a table into the frame slot; cheap when the slot already holds this revision. A newly published revision logs one `budget revision=... roots=.../16 ... nodes=.../<NODE_CAP> ...` line (plus a `budget WARNING` line per metric at >= 80%). The first revision and every fallback case gather the full node table from the host into a persistent staging arena; later revisions gather only 64 KiB node pages that differ from the arena mirror and device-copy the unchanged ranges from the previous revision's node buffer, in one transfer submission. A byte-identical table is adopted (re-keyed version, no transfer). A table that exceeds `SHADER_MAX_ROOTS`, `NODE_CAP` or `maxNodes()` is refused: one `REFUSED revision=...` line on stderr, nothing published, the slot keeps its previous revision. Marks the slot for `recordDerive()` after an actual upload. `VULKAN_OCTREE_PARTIAL_UPLOAD=0` forces the full gather (A/B reference).
- `void recordDerive(VkCommandBuffer cmd, uint32_t frameIndex)` — run the once-per-revision `OctreeDerive.comp` payload pass before the first march that uses a new revision; must be outside any dynamic-rendering scope. The node/root upload and its barriers are already submitted by `upload()`.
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

- **Table lifetime** — each immutable revision is shared by every frame slot displaying it; a user count reaches zero only after the last slot's fence, then the buffers are destroyed. `upload()` must run after the frame-slot fence wait.
- **Synchronization** — `recordDerive()` and the derive barrier are recorded before `vkCmdBeginRendering`. Revision node/root buffers are device-local immutable uploads: the publish submit carries a `HOST -> TRANSFER` availability barrier, the device/staging copies, and a `TRANSFER_WRITE -> SHADER_READ` barrier for the fragment march and the derive compute pass. The split pair uses two dynamic-rendering scopes because the hit-record layout transition needs a pipeline barrier, which is illegal inside a rendering instance.
- **T7 budget gate** — once per published revision: `[OctreeRaymarchRenderer] budget revision=<v> roots=<r>/<16> (<pct>%) nodes=<n>/<NODE_CAP> (<pct>%)`, then `[OctreeRaymarchRenderer] budget WARNING revision=<v> roots at <pct> (>= 80% of RM_MAX_ROOTS=16); ...` and/or `... nodes at <pct> (>= 80% of NODE_CAP); ...`. An over-budget table logs `[OctreeRaymarchRenderer] REFUSED revision=<v>: roots=<r> > RM_MAX_ROOTS=16 ... table not published; keeping the slot's previous revision` (or the `NODE_CAP` / device `maxNodes()` variant) once and is then ignored until a different revision arrives. No silent truncation remains; a failed revision-buffer allocation or transfer also logs once, keeps the previous revision, and does not retry that version until a new revision arrives or the table clears.
- **T8 partial publish** — `SharedRevision` buffers are immutable; a new revision still allocates fresh node/root buffers, but the host gather covers only the node pages (64 KiB) whose bytes differ from the persistent staging mirror. Unchanged node ranges are device-copied from the base revision's node buffer (`TRANSFER_SRC`), the roots are always gathered (tiny), and one transfer submission carries everything. Full gather falls back to: the first revision; a staging-arena reallocation; a base revision that is no longer owned by a slot; a base whose `OctreeDerive.comp` dispatch has not yet been confirmed complete by the next fence-waited `upload()` for its slot; a changed set above 75% of the node bytes or 256 ranges; a missing host staging allocation. An index-shifting splice rewrites later `meta.y` fields, which the page diff sees as a changed tail and promotes to the full gather. Copied records are re-derived in the new revision, so the image matches a full upload; an adopted (byte-identical) revision skips the derive.
- **Staging memory** — one persistent host-visible `HOST_COHERENT` arena per renderer, sized to the largest table it publishes (`NODE_CAP * 96 B` ≈ 384 MiB at the cap), released when a cleared table ends the revision lineage and in `cleanup()`. It replaces the old per-publish full-size staging buffer, so publish peak memory is unchanged; between publishes it is one extra host allocation (one per scene-view pane).
- **Path selection** — debug views whose pixels read march-local telemetry (`needsMarchTelemetry()`) use the single-pass pipeline; every other view uses the traversal + shading pair. `VULKAN_OCTREE_SINGLE_PASS=1` forces the single-pass path for every frame. `DebugMode::PrimaryMarchIterations` (64) is deliberately not a telemetry view: the traversal writes its counter into the hit record, so the split pair renders it (the forced single-pass escape hatch falls back to normal shading, like any mode it does not implement).
- **Primary step budget** — `VULKAN_PRIMARY_STEPS` is read once in `init()`, clamped to `[kPrimaryStepsMin, kPrimaryStepsMax]`, logged (one line per run, so an A/B log states its variant) and pushed as `PushConstants::primarySteps` by all three raymarch draws. Default 1024 reproduces the shader's `RM_MAX_STEPS`; the displaced-band cap (`RM_DISPLACEMENT_STEPS` 512) and the shadow/reflection budgets are unchanged. Invalid values log a warning and keep the default.
- **Content** — the table covers every terrain layer (Solid + Water); the shader marches all roots and keeps the nearest hit, so solid and water occlude each other in one pass. `setHiddenRootMask()` hides a root without a table rebuild or upload.
- **Cap behavior** — the breadth-first table build stores shallow levels whole and prunes the deepest surface children past `NODE_CAP`; if the global cap would prune any layer, `LocalScene` retries with an equal per-layer budget and logs a hard error if the cap cannot hold every layer. The parent's trilinear field keeps pruned regions continuous. `maxNodes()` reflects the device limit and must be passed to the CPU table builder; a table that still exceeds it (or `NODE_CAP`, or `SHADER_MAX_ROOTS`) is refused by `upload()` and logged, never silently truncated.
- **Related API** — [`../API.md`](../API.md), [`../sceneview/API.md`](../sceneview/API.md), [`../post/API.md`](../post/API.md); design notes in [`../../../docs/raymarch-octree.tex`](../../../docs/raymarch-octree.tex) and [`../../../docs/gpu_octree_meshing.tex`](../../../docs/gpu_octree_meshing.tex); overview in [`README.md`](README.md).

- `VULKAN_WATER_DISTANCE_CAPS=1` sets `kFlagsWaterDistanceCaps` in `PushConstants::flags`; the water shading body then applies the opt-in `RM_WATER_*` distance caps. Default off keeps the pre-T2 water image.
