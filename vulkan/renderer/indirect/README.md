# `vulkan/renderer/indirect/`

Slotted, GPU-culled mesh renderer used for octree chunk geometry and the vegetation/debug streams that piggyback on its cull. `IndirectRenderer` owns one large vertex pool, one index pool and one indirect-command/bounds buffer set; each chunk gets a stable draw-entry slot and reserves only the packed span its mesh needs, so updating a chunk never rebuilds the whole scene. A compute dispatch (`../../../shaders/computation/indirect/IndirectRenderer.comp`) performs frustum, LoD-band and compaction work before the indexed-indirect draw.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `IndirectRenderer.hpp`, `.cpp` | Slot/pool ownership, `initSlots`, `addMeshSlotted`/`removeMeshSlotted`, GPU-span reserve/publish/release, cull dispatch, indirect draw and `UploadManager` integration. |
| `LevelData.hpp` | One chunk mesh's packed span plus its old span awaiting deferred release. |
| `MeshInfo.hpp` | Registered chunk: bounds, draw/slot index, base corner and level data. |
| `GpuMeshSpan.hpp` | Reservation handed to the topology compute pass: slot, pool offsets, capacities and target buffers. |
| `SdfCube.hpp` | One SDF debug cube submitted to the folded SDF cull, with clipmap LoD metadata. |
| `BBox.hpp` | One debug bounding box submitted to the folded bbox cull, with the same LoD metadata. |
| `SpanReservation.hpp` | Slot index, `MeshInfo` pointer and pool offsets for a pending publish. |
| `CascadeCullFrame.hpp` | Per-cascade compact and visible-count buffers for one cull frame slot. |
| `MetaStageRecord.hpp` | One staged indirect command plus bounds awaiting the meta flush. |
| `PendingSpanFree.hpp` | A replaced packed-pool span queued for release after the new upload completes. |

## Notes

- Slots and packed spans are never compacted; reuse is explicit and thread-safe (`SlotAllocator`, `PackedSpaceAllocator`).
- Per-chunk copies are enqueued through `streaming::UploadManager`; `onComplete` publishes the indirect/bounds entry, so a draw never references a buffer still being written.
- The cull output layout is triple-buffered (`MAX_CULL_FRAMES = 3`); `setCullFrame()` picks the slot and the debug renderers read the same one.
- The main-view vegetation cull reads the flat per-chunk table from descriptor binding 24 (`setMainVegChunkInfo`), not the per-solid-draw table at binding 9; the terrain is raymarched and has no solid draw entries. `VegetationRenderer::prepareCull()` rebinds it every time its chunk-info buffer changes.
- Octree topology details and the packed-pool contract are described in `../../../docs/gpu_octree_meshing.tex`.
