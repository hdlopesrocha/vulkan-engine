# `src/render/scene/`

Scene rendering layer. `SceneRenderer` owns the shared scene state (layer chunk registries, publish queues, descriptor sets, per-frame UBOs) and the subsystem renderers; `MyApp` records the passes in `preRenderPass()` and `draw()`. Shared infrastructure here covers descriptor allocation, packed mesh pools, command-buffer state deduplication, profiling and queue-role assignment.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `Renderer.hpp` | Lifecycle interface for renderers: `cleanup(VulkanApp*)` and `setCmdState(CommandBufferState*)`. |
| `RendererUtils.hpp`, `.cpp` | Fullscreen pipeline builder (builds a canonical `GraphicsPipelineDesc`, shares shader modules/layouts and deduplicates through `PipelineManager`), layout transitions, dynamic-rendering scope helpers and blade constants; `.cpp` holds `BarrierStats::endFrameReport` and `createImage2DWithVma` (kept out of the header so VMA stays out of renderer include fan-out). |
| `SceneRenderer.hpp`, `.cpp` | Scene orchestrator: staged init (`beginInit`/`pollInit`/`finishInit`), layer state, chunk drain/publish, descriptor sets (including the material-mixing upload manager wiring, set-0 bindings 42–44 surface-mapping buffers via `setSurfaceMappingBuffers`, binding 45 procedural profile table via `setProceduralMaterialBuffer`, binding 46 lab composition table via `setProceduralLabBuffer`, bindings 47/48 Surface Effects sidecar buffers supplied by `MaterialManager`, and bindings 49/50 Phase 9 atmosphere transmittance/sky-view LUTs wired from `SkyRenderer` in `finishInit` and the descriptor-buffer static writes) and sub-renderer ownership. |
| `SceneDescriptorLayout.hpp`, `.cpp` | Builds the set-0 scene layout and per-frame/static sets (frame UBO, texture arrays, materials, sky, water params, wind field, hierarchical material-mixing noise + tables, surface-mapping tables 42–44, procedural profile table 45, lab composition table 46, Surface Effects sidecar buffers 47/48 and Phase 9 atmosphere LUTs 49/50); optional descriptor-buffer query layout. Bindings 4, 8, 9, 10, 11, 19 and 20 stay absent. |
| `SceneLayerState.hpp`, `.cpp` | Per-layer chunk map, deferred-delete map, recursive mutex and generation `ThreadPool`. |
| `SceneQueues.hpp` | Assigns scene roles (vegetation, SDF, bbox, brush, solid, sky) to parallel graphics queues. |
| `ChunkManager.hpp`, `ChunkState.hpp` | Chunk rebuild state machine (Clean -> Queued -> BuildingCPU -> UploadingGPU -> ReadyToSwap) with coalescing. |
| `ChunkMeshProfile*.hpp` | Per-chunk mesh-build telemetry: status, capacities/counts, overflow, aggregate, snapshot and utilization stats. |
| `StreamStats.hpp`, `StreamCounters.hpp` | Snapshot and relaxed atomics for the chunk-streaming diagnostics (`VULKAN_STREAM_DIAG`). |
| `BarrierStats.hpp` | Per-frame `vkCmdPipelineBarrier2` accounting, reported when `VULKAN_BARRIER_STATS` is set. |
| `CommandBufferState.hpp` | Per-command-buffer pipeline-bind cache; not thread-safe, so concurrent recorders use separate trackers. |
| `DescriptorAllocator.hpp` | Layout/pool/set creation helper that registers objects with the resource manager. |
| `DescriptorBuffer.hpp`, `DescriptorBufferHelper.hpp` | Non-owning host-visible descriptor-buffer view and `vkGetDescriptorEXT` write helpers. |
| `DescriptorWriter.hpp` | Fluent batched `vkUpdateDescriptorSets` writer with stable descriptor-info storage. |
| `Set0DescriptorBuffers.hpp` | Three per-frame host-visible set-0 descriptor buffers, addresses and binding offsets (`kMaxBinding = 50`, covering bindings 49/50 Phase 9 atmosphere LUTs). |
| `FullscreenPipelineOpts.hpp` | Fill/cull/depth/blend/format options for `RendererUtils::buildFullscreenPipeline`. |
| `SlotAllocator.hpp` | Stable, non-compacting draw-entry slots for the indirect renderer. |
| `PackedSpaceAllocator.hpp` | Best-fit free-space allocator for the shared vertex/index element pools. |
| `PendingDeleteEntry.hpp` | Deferred mesh-slot free aged out after `MAX_FRAMES_IN_FLIGHT` frames. |
| `StaticTextureSignature.hpp` | Sampler/view/buffer/version snapshot (including the binding 14–18 mixing sources, bindings 42–44 mapping buffers, binding 45 procedural profile table, binding 46 lab composition table and bindings 47/48 Surface Effects sidecar buffers) used to skip redundant set-0 descriptor refreshes. |
| [`brush/`](brush/README.md) | SDF brush preview pass and its params set. |
| [`debug/`](debug/README.md) | Wireframe bounding-box and SDF-sign cube overlays. |
| [`indirect/`](indirect/README.md) | Slotted packed-pool mesh renderer, GPU culling and upload integration. |
| [`octree/`](octree/README.md) | Octree SDF raymarch terrain path. |
| [`post/`](post/README.md) | Final composite of solid/water, vegetation, SDF, debug, video, brush and volumetric-sunlight targets. |
| [`volumetric/`](../passes/volumetric/README.md) | Shadow-aware volumetric sunlight / crepuscular-ray pass and HDR temporal history targets. |
| [`sceneview/`](sceneview/README.md) | Per-scene-window terrain and sky render path. |
| [`src/geometry/sdf/`](src/geometry/sdf/README.md) | Generic GPU-driven SDF renderer (surface, volume, emissive, transparent). |
| [`sky/`](sky/README.md) | Procedural sky, clouds, atmosphere, stars, moon and the GPU IFS aurora density compute chain. |
| [`solid/`](solid/README.md) | Offscreen solid color/depth targets and the embedded culling `IndirectRenderer`. |
| [`tree/`](tree/README.md) | Instanced tree-impostor quads drawn inside the solid pass. |
| [`foliage/`](foliage/README.md) | Instanced leaf-card foliage with atlas arrays, wind and alpha cutout, drawn inside the solid pass. |
| [`src/world/vegetation/`](src/world/vegetation/README.md) | Procedural grass blades and impostor capture. |
| [`video/`](video/README.md) | Analytic displaced video shapes rendered to their own targets. |
| [`water/`](water/README.md) | Water parameter service and ray-marched droplet billboards. |
| [`wind/`](wind/README.md) | Wind-trail particles and the wind-magnitude isosurface overlay. |

## Notes

- Every subsystem renderer implements `Renderer` except `DropletRenderer` and the per-window `SceneViewRenderer`, which manage their own lifetime and are called directly.
- Lifecycle: construct, `init()`, optional `setCmdState()`, record per frame, then `cleanup(app)` while the device is valid; destructor cleanup is only a null-safe fallback.
- Passes use dynamic rendering; pipeline barriers and layout transitions are recorded outside rendering scopes.
- Per-frame targets and descriptor sets are sized `MAX_FRAMES_IN_FLIGHT` (3) and indexed by `VulkanApp::getCurrentFrame()`.

## Frame passes

The main frame is split into independently recorded passes; the cull and
composite run on the graphics queue, and the offscreen passes use the parallel
queue roles below when the device exposes them.

1. **Aurora compute** — when `SkySettings::aurora` is enabled with positive
   intensity, `SkyRenderer::recordAuroraCompute()` runs `AuroraAccumulate.comp`
   (4 chaos-game sample chains per bin, 64-thread groups, 4096 groups for the
   256x256 grid into the 512 KiB bins SSBO) then `AuroraResolve.comp` (16x16
   groups, 16x16 groups in x/y; 3x3 density smoothing + 5x5 glow resolve) into
   layer `frameIndex % 3` of the 256x256 RGBA32F 3-layer aurora array on the sky
   queue. It signals `tlAurora`; the sky probe and solid sky draw wait on it.
2. **Cull + early brush** — `IndirectRenderer.comp` frustum-culls and compacts the
   terrain, vegetation, SDF-cube and bounding-box streams; the brush preview
   records right after the cull.
3. **Sky probe** — `SkyRenderer` renders the 2048x1024 equirectangular probe on
   the sky queue (cached while clouds are disabled; waits `tlAurora` when the
   aurora pass ran).
4. **Solid** — the fullscreen sky, the octree trace pass (depth + hit record),
   the octree shade pass (color), tree impostors, leaf-card foliage and
   droplets, all in the solid color/depth scope (waits `tlAurora` when active).
   The optional shadow-aware volumetric sunlight pass follows the solid
   color/depth transition inside the same solid command buffer, before
   `tlSolid` is signaled; its `RGBA16F` result is consumed by the composite.
5. **Vegetation** — legacy/selectable blade color/depth and impostor color/depth into separate
   vegetation targets (the default SDF-repetition grass/leaves render in the SDF pass).
6. **SDF and debug** — the generic SDF renderer (fire, smoke, text and SDF-repetition vegetation) and debug SDF cubes on
   the SDF queue; bounding boxes on the bbox queue.
7. **Video layer** — analytic displaced video shapes into their own color/depth targets; skipped entirely while no video shape is active.
8. **Composite** — `PostProcessRenderer` resolves solid, vegetation, SDF/debug,
   video and brush layers into the swapchain.
9. **Overlays** — wind trails or the wind isosurface after the composite, then
   ImGui in release builds.

Passes synchronize through per-task timeline semaphores rather than a global
GPU stall; the composite waits on the producers it samples.

## Queue roles

`SceneQueues` assigns roles from the device's parallel graphics-queue pool and
falls back to the single graphics queue when fewer queues are exposed.

| Role | Work |
|------|------|
| `vegetation` | Legacy/selectable bladed grass + impostor color/depth (default SDF-repetition grass/leaves render in the SDF pass) |
| `sdf` | Generic SDF effect renderer |
| `bbox` | Debug bounding-box overlay |
| `brush` | SDF brush preview (color + front depth) |
| `solid` | On-screen sky, octree raymarch, tree impostors and droplets |
| `sky` | Offscreen equirectangular sky probe + GPU IFS aurora density compute |

Culling, the video shape pass and the final composite run on the graphics queue.

## Scene descriptor set

The main scene set is a fixed layout (no descriptor arrays). Bound resources:

| Binding | Content |
|---------|---------|
| 0 | Per-frame scene UBO (transforms, camera, light, debug flags) |
| 1, 2, 3 | Albedo, normal and height texture arrays |
| 5 | Materials SSBO |
| 6 | Sky / cloud / atmosphere UBO |
| 7 | Water parameters SSBO |
| 12, 13 | Roughness and ambient-occlusion texture arrays |
| 14 | Precomputed seamless material-mixing noise array (R8 `sampler2DArray`) |
| 15 | `MaterialGroupGpu[]` — level-1 mixers, variations, vegetation density/tint |
| 16 | `TerrainMixerGpu[]` — level-2 mixers and their group entries |
| 17 | `MaterialMixRefGpu[]` — per-brush resolution table (direct / group / terrain mix) |
| 18 | Explicit Texture Mixer records |
| 27 | Shared wind-field UBO |
| 28 | Per-brush image-source table |
| 29 | Equirectangular all-sky photograph |
| 30, 31, 32 | Lunar albedo, normal and packed surface maps |
| 33 | GPU IFS aurora density: 256x256 RGBA32F 3-layer 2D array, sampled at `GENERAL` layout (written in place by the resolve compute pass) |
| 42, 43, 44 | Surface-mapping data, grid and stats SSBOs (`SurfaceMappingManager`) |
| 45 | Procedural material profile table (`ProceduralMaterialGenerator`) |
| 46 | Procedural Texture Lab composition/graph table |
| 47 | `SurfaceEffectStackGpu[]` per-material Surface Effects directory (`MaterialManager`) |
| 48 | `SurfaceEffectLayerGpu[]` flat Surface Effects layer pool (`MaterialManager`) |
| 49 | Phase 9 atmospheric transmittance LUT (64×32 RGBA32F `sampler2D`, owned/updated in place by `SkyRenderer`) |
| 50 | Phase 9 atmospheric sky-view LUT (32×24×24 RGBA32F 3D `sampler3D`, owned/updated in place by `SkyRenderer`) |

Bindings 4, 8 and 9 (retired CSM cascades), 10 (retired water render UBO),
11 (retired 360° environment cubemap) and 19/20 (removed SSR colour/depth
sources) are deliberate holes, which is why the mixing tables were appended at
14–18 instead of inserted: every existing descriptor-buffer offset and
shadow-set comment assumes the numbering. Bindings 14–17 are written for
**every** pipeline at init, with valid fallbacks (the texture arrays and the
materials buffer) before `MaterialMixManager` is ready, and replaced by
`updateTextureDescriptorSet()` once the tables exist. Binding 33 is the aurora
density array: its sampled descriptor pins `VK_IMAGE_LAYOUT_GENERAL` because the
compute resolve pass writes a layer in place each frame and the image is never
layout-transitioned per frame.

Set 0 is bound through classic descriptor sets. The Phase-1
`VK_EXT_descriptor_buffer` query layout and mirror path remain in place behind
`SceneDescriptorLayout::descriptorBufferBindActive()`, which is false while the
main set-0 layout stays classic, so no set-0 descriptor buffers are allocated
or written. The post-process set has its own descriptor-buffer path with a
per-slot write cache. The required descriptor-indexing features are queried at
runtime; no update-after-bind binding remains.

`SceneViewRenderer` copies bindings 1, 2, 3, 5, 6, 7, 12, 13, 14, 15, 16, 17,
18, 27, 28, 42–48 and 49/50 into each per-window set, so the material-mixing
tables (including the explicit Texture Mixer records at binding 18) and the
Phase 9 atmosphere LUTs are available to any per-window solid draw. Its descriptor pool reserves 32
storage-buffer descriptors for the three per-window sets. When the Phase-1
descriptor-buffer bind path is active, `writeStaticDescriptorsToBuffers()`
mirrors 14–18 with exact byte ranges (`vkGetDescriptorEXT` forbids
`VK_WHOLE_SIZE`), mirrors bindings 49/50 with their fixed views/samplers and
skips a write when the corresponding source is missing;
while the bind path is inactive it is a no-op.

Phase 5 pointer-safety: `SceneRenderer::invalidateChunkPointerState(layer)` clears CPU per-layer chunk/pending-delete maps and drops pending mesh entries for a layer before detach; GPU span/indirect ownership and `ChunkManager` semantics are unchanged. `SceneDebugOverlayController::recollect` keeps one shared tree lock across reemit and debug walks.
