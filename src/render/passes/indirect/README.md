# `src/render/passes/indirect/`

Slotted, GPU-culled command store used for the vegetation/debug streams that piggyback on its cull. `IndirectRenderer` owns one large vertex pool, one index pool and one indirect-command/bounds buffer set; each chunk gets a stable draw-entry slot and reserves only the packed span its GPU topology pass writes, so updating a chunk never rebuilds the whole scene. A compute dispatch (`../../../shaders/computation/indirect/IndirectRenderer.comp`) performs frustum, LoD-band and compaction work for the vegetation, SDF-cube and bounding-box streams.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `IndirectRenderer.hpp`, `.cpp` | Slot/pool ownership, `initSlots`, `removeMeshSlotted`, GPU-span reserve/publish/release, fused cull dispatch and debug/vegetation output buffers. |
| `LevelData.hpp` | One chunk mesh's packed span plus its old span awaiting deferred release. |
| `MeshInfo.hpp` | Registered chunk: bounds, draw/slot index, base corner and level data. |
| `GpuMeshSpan.hpp` | Reservation handed to the topology compute pass: slot, pool offsets, capacities and target buffers. |
| `SdfCube.hpp` | One SDF debug cube submitted to the folded SDF cull, with clipmap LoD metadata. |
| `BBox.hpp` | One debug bounding box submitted to the folded bbox cull, with the same LoD metadata. |
| `SpanReservation.hpp` | Slot index, `MeshInfo` pointer and pool offsets for a pending publish. |
| `MetaStageRecord.hpp` | One staged indirect command plus bounds awaiting the meta flush. |
| `PendingSpanFree.hpp` | A replaced packed-pool span queued for release after the new upload completes. |

## Notes

- Slots and packed spans are never compacted; reuse is explicit and thread-safe (`SlotAllocator`, `PackedSpaceAllocator`).
- Chunk geometry reaches the pools directly from the GPU topology compute pass (`reserveGpuMeshSpan`/`publishGpuMeshSpan`); the host never uploads vertex/index data through this renderer.
- The cull output layout is triple-buffered (`MAX_CULL_FRAMES = 3`); `setCullFrame()` picks the slot and the debug renderers read the same one.
- The main-view vegetation cull reads the flat per-chunk table from descriptor binding 24 (`setMainVegChunkInfo`), not the per-solid-draw table at binding 9; the terrain is raymarched and has no solid draw entries. `VegetationRenderer::prepareCull()` rebinds it every time its chunk-info buffer changes.
- Octree topology details and the packed-pool contract are described in `../../../docs/handbook/chapters/geometry/09-octree-and-meshing.tex`.
