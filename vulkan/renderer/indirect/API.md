# `vulkan/renderer/indirect/` API

Slotted, GPU-culled mesh renderer: stable draw-entry slots over one packed
vertex pool, one index pool and one indirect-command/bounds buffer set, with a
fused cull dispatch for terrain, SDF-cube and bounding-box streams.

## Classes

### `IndirectRenderer` (`IndirectRenderer.hpp`) — public `Renderer`

Owns the packed pools, slot allocators, per-frame cull buffers, indirect draw
path and `UploadManager` integration.

- `static constexpr uint32_t MAX_CULL_FRAMES = 3` — cull output slots.
- `IndirectRenderer()` / `~IndirectRenderer()`
- `void setUploadManager(streaming::UploadManager* mgr, streaming::StreamCategory category)` — route incremental per-chunk copies through the shared async uploader; the manager is required (nullptr is not allowed).
- `void init()` — create the compute pipeline and fixed resources.
- `void cleanup(VulkanApp* app) override` — release GPU objects.
- `void removeAllMeshes()` — remove every mesh and reset the slot pools.
- `void initSlots(VulkanApp* app, uint32_t maxActiveChunks, uint32_t totalVertexBytes, uint32_t totalIndexBytes)` — pre-allocate the draw-entry pool and the shared element pools; once on the main thread with no pending GPU work.
- `uint32_t addMeshSlotted(const Geometry& mesh, uint32_t chunkId, const glm::vec3* cubeMin = nullptr, const glm::vec3* cubeMax = nullptr, int level = 0, const glm::vec3* boundsBase = nullptr)` — add/update a chunk in a stable slot; returns the slot or `UINT32_MAX` on exhaustion. Re-publishing allocates a new span and defers the old one's free until the replacement upload completes.
- `void removeMeshSlotted(uint32_t slotIndex)` — free the chunk's draw entry and packed spans.
- `GpuMeshSpan reserveGpuMeshSpan(uint32_t chunkId, uint32_t spanVertexCapacity, uint32_t spanIndexCapacity, const glm::vec3* cubeMin, const glm::vec3* cubeMax, int level, const glm::vec3* boundsBase)` — reserve a worst-case span for a GPU topology pass and stage the previous span for deferred release.
- `bool publishGpuMeshSpan(uint32_t slotIndex, uint32_t vertexCount, uint32_t indexCount)` — trim the span to the reported counts and stage the draw command/bounds.
- `void releaseGpuMeshSpan(uint32_t slotIndex)` — free a reservation whose pass was skipped; the chunk stays undrawn.
- `void setMaxLodLevel(int l)` — real ladder depth, written as `lodMeta.z` and used by the distance-band clamp; must equal the tree's real depth.
- `float metaMaxLevel() const` — effective max level written into `lodMeta`; `VULKAN_NO_LADDER` forces 0.
- `static bool noLadderEnv()` — whether `VULKAN_NO_LADDER` is set.
- `void setLodRootMin(const glm::vec3& m)` — world-space octree-root min corner used by the hierarchical LoD gate; must match the source tree.
- `bool uploadSlot(VulkanApp* app, uint32_t slotIndex, float priority = 0.0f, std::function<void()> onComplete = nullptr)` — upload one chunk's vertex/index data and stage its indirect/bounds entry; `onComplete` fires after the transfer fence signals.
- `void setCullFrame(uint32_t frame)` — pick the per-frame cull slot in `[0, MAX_CULL_FRAMES)`; once per frame before `prepareCull`/`drawPrepared`.
- `void updateCoreComputeDescriptors(uint32_t f)` — re-point compute bindings 0..4 (in commands, out commands, bounds, visible count, visible LoDs) at frame `f`'s buffers.
- `bool ensureCapacity(size_t vertexCount, size_t indexCount, size_t meshCount)` — slotted mode is a pure check; exceeding pre-allocated capacity asserts.
- `void pollPendingTransfers(VulkanApp* app)` — no-op retained for API compatibility; `UploadManager` completion callbacks publish results.
- `void acquireBuffers(VkCommandBuffer cmd)` — record the transfer→vertex/index availability barrier; call once per frame before draws.
- `void prepareCull(VkCommandBuffer cmd, const glm::mat4& viewProj, glm::vec3 camPos = glm::vec3(0.0f), float lodBias = 8.0f, int maxTargetLod = 16, const glm::mat4* cascadeMatrices = nullptr, bool doCascade = false, bool doMain = true, bool doVegCascade = false, uint32_t vegChunkCount = 0, uint32_t targetLayer = 0)` — flush staged meta writes, then run the fused cull/compaction dispatch; must be outside any render pass.
- `void setSdfCubes(const std::vector<SdfCube>& cubes)` — supply SDF-cube AABBs to the fused cull.
- `uint32_t getMaxSdfCommands() const` — capacity of the SDF command stream, used to bound `maxDrawCount`.
- `VkBuffer getSdfCompactBuffer(uint32_t frame) const` / `VkBuffer getSdfCountBuffer(uint32_t frame) const` — SDF cull outputs (null for an invalid frame).
- `void setBoundingBoxes(const std::vector<BBox>& boxes)` — supply bbox AABBs to the fused cull.
- `uint32_t getMaxBboxCommands() const` — capacity of the bbox command stream, used to bound `maxDrawCount`.
- `VkBuffer getBboxCompactBuffer(uint32_t frame) const` / `VkBuffer getBboxCountBuffer(uint32_t frame) const` — bbox cull outputs.
- `void setVegetationCullData(const std::array<Buffer, MAX_CULL_FRAMES>& bbCompact, const std::array<Buffer, MAX_CULL_FRAMES>& bbCount, const std::array<Buffer, MAX_CULL_FRAMES>& impCompact, const std::array<Buffer, MAX_CULL_FRAMES>& impCount)` — bind `VegetationRenderer`-owned output buffers into the merged dispatch.
- `void setVegetationChunkInfo(const std::unordered_map<uint32_t, glm::vec4>& info)` — per-solid-chunk metadata (`instanceCount`, `firstInstance`) keyed by the solid draw entry.
- `void setMainVegChunkCount(uint32_t count)` — chunk count for the main-view vegetation cull.
- `void setMainVegChunkInfo(VkBuffer chunkInfo)` — bind the flat per-chunk vegetation table (`{aabbMin, aabbMax, {instanceCount, firstInstance}}`) to descriptor binding 24 for the main-view cull. Called by `VegetationRenderer::prepareCull()`; the table is the same one written by `writeVegChunkInfo()`.
- `void setVegCascadeData(VkBuffer chunkInfo, const std::array<std::array<VkBuffer, 3>, MAX_CULL_FRAMES>& bbCompact, const std::array<std::array<VkBuffer, 3>, MAX_CULL_FRAMES>& bbCount, const std::array<std::array<VkBuffer, 3>, MAX_CULL_FRAMES>& impCompact, const std::array<std::array<VkBuffer, 3>, MAX_CULL_FRAMES>& impCount)` — bind the per-cascade vegetation command/count streams.
- `void updateVegTable()` — rebuild the per-draw vegetation table from the per-chunk metadata map; called from `prepareCull`.
- `VkBuffer getVegBbCompact(uint32_t frame) const` / `VkBuffer getVegBbCount(uint32_t frame) const` / `VkBuffer getVegImpCompact(uint32_t frame) const` / `VkBuffer getVegImpCount(uint32_t frame) const` — merged vegetation outputs, valid after `prepareCull(frame)`.
- `uint32_t getCurrentCullFrame() const`
- `void drawPrepared(VkCommandBuffer cmd, uint32_t maxDraws = 0)` — issue the indexed-indirect draw from the compacted stream; inside a render pass.
- `void bindBuffers(VkCommandBuffer cmd)` — bind the shared vertex/index buffers.
- `void drawCascadeOnly(VkCommandBuffer cmd, uint32_t cascadeIndex)` — draw one cascade's compacted output.
- `size_t getMeshCapacity() const` — fixed slot-pool capacity.
- `size_t getMeshCount() const` — memoized active mesh count.
- `void logUtilization(const char* tag) const` — used/committed bytes per pool with a `<25 %` warning.
- `uint32_t readVisibleCount(VulkanApp* app) const` — host read of the GPU-visible count with per-frame fence pacing.
- `VkBuffer getVertexBufferHandle() const` / `VkBuffer getIndexBufferHandle() const`

Public field: `bool noLadderEnv_` (snapshot of `noLadderEnv()`).

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `LevelData` | `LevelData.hpp` | `allocated`, `baseVertex`, `vertexCount`, `firstIndex`, `indexCount`, `level`, `oldVertexBase`, `oldVertexCount`, `oldIndexBase`, `oldIndexCount`, `boundsMin`, `boundsMax` | One chunk mesh's packed span; `UINT32_MAX` old base means nothing pending. |
| `MeshInfo` | `MeshInfo.hpp` | `boundsMin`, `boundsMax`, `drawIndex`, `slotIndex`, `active`, `boundsBase`, `LevelData level_` | One registered chunk (`drawIndex`/`slotIndex` default `UINT32_MAX`). |
| `GpuMeshSpan` | `GpuMeshSpan.hpp` | `slotIndex`, `baseVertex`, `vertexCapacity`, `firstIndex`, `indexCapacity`, `vertexBuffer`, `indexBuffer` | Reservation handed to the topology compute pass. |
| `SdfCube` | `SdfCube.hpp` | `minp`, `maxp`, `cellSize`, `level`, `base` | One SDF debug cube submitted to the fused SDF cull. |
| `BBox` | `BBox.hpp` | `minp`, `maxp`, `cellSize`, `level`, `base` | One debug bounding box submitted to the fused bbox cull. |
| `SpanReservation` | `SpanReservation.hpp` | `slotIndex`, `MeshInfo* info`, `baseVertex`, `firstIndex` | Pending publish target for a span. |
| `CascadeCullFrame` | `CascadeCullFrame.hpp` | `std::array<Buffer, 3> compactBuffers`, `std::array<Buffer, 3> countBuffers` | Per-frame, per-cascade DEVICE_LOCAL cull outputs. |
| `MetaStageRecord` | `MetaStageRecord.hpp` | `entryIndex`, `VkDrawIndexedIndirectCommand cmd`, `glm::vec4 bounds[4]`, `boundsValid` | One staged draw-command/meta write awaiting flush. |
| `PendingSpanFree` | `PendingSpanFree.hpp` | `baseVertex`, `vertexCount`, `firstIndex`, `indexCount` | Replaced span waiting for the next staged meta flush. |

## Free functions

None.

## Contracts

- **Stable slots** — slots and packed spans are never compacted. A slot/span stays valid until explicitly freed; reuse is explicit and thread-safe through `SlotAllocator`/`PackedSpaceAllocator`. Updating a chunk touches only its own entry and spans, never the whole scene.
- **Upload publication** — per-chunk copies go through `streaming::UploadManager`; its `onComplete` publishes the indirect/bounds entry, so a draw never references a buffer still being written. `setUploadManager()` is mandatory before `uploadSlot()`.
- **Staged meta writes** — host-side draw-command/bounds publishes are queued and copied into the GPU buffers via `vkCmdCopyBuffer` at the top of the next `prepareCull`; the host never memcpys directly into a live HOST_VISIBLE cull input.
- **GPU-resident sequence** — `reserveGpuMeshSpan()` → compute writes `baseVertex`/`firstIndex` plus counts → `publishGpuMeshSpan()` → or `releaseGpuMeshSpan()` when the pass was skipped. No vertex/index data crosses the bus host-ward.
- **Cull layout** — triple-buffered (`MAX_CULL_FRAMES = 3`); `setCullFrame()` selects the slot and debug renderers must read the same one. The fused dispatch emits solid, vegetation, SDF and bbox streams in one compute pass.
- **LoD metadata** — `setMaxLodLevel()` must equal the tree's real ladder depth and `setLodRootMin()` must match the source octree; a mismatch culls whole regions or selects the wrong parent cell.
- **Recording order** — `prepareCull()` outside a render pass; `drawPrepared()`/`drawCascadeOnly()` inside it. `acquireBuffers()` once per frame before draws.
- **Related API** — [`../API.md`](../API.md), [`../debug/API.md`](../debug/API.md), [`../octree/API.md`](../octree/API.md), [`../../streaming/README.md`](../../streaming/README.md); overview in [`README.md`](README.md).
