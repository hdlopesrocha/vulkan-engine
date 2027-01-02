# `src/geometry/octree/`

The octree world representation and its CPU build machinery. `Octree` stores one
SDF sample per node corner, subdivides only where a shape crosses a cell, and
publishes chunk metadata; the runtime triangle stream is produced later on the
GPU from these nodes.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `NodeID.hpp` | Shared `NodeID` (`uintptr_t`) identifier used by change handlers and per-node state keys. |
| `Octree.hpp` / `Octree.cpp` | Root `BoundingCube` plus `chunkSize`: `expand` grows the root around a shape, `apply`/`shape` run the recursive brush/SDF build, `intersect`/`getSdfAt` query the field, `heightRootToChunk` maps LoD levels to chunks. Owns the allocator, thread pool and `treeMutex`; hosts the `OctreeTransaction` access hooks and exact journal boundary. |
| `OctreeTransaction.hpp` | Bounded unit-of-mutation transaction at the `Octree::apply`/`shape`/`expand` boundary: copy-on-write node/child-block snapshots, transaction-owned allocation tracking, deferred pre-existing deletions, exact rollback/commit with exclusive `treeMutex` ownership and journal metrics. |
| `OctreeNode.*`, `OctreeNodePayload.*`, `OctreeNodePayloadPool.*`, `OctreeNodePayloadPoolStats.hpp`, `ChildBlock.*`, `OctreeAllocator.*`, `Allocator.*`, `AllocatorStats.hpp` | Node control record (block index, type bits, stored `lod`/`chunkLod`, version) with immutable shared SDF/material payload interned in the allocator-owned sharded `OctreeNodePayloadPool`; pooled node/child-block allocators recycle nodes by index using stable non-compacting slab slots with per-slot allocation state and explicit empty-slab reclamation. The pool is persistent and separate from `ShapeSdfCache`; float keys canonicalize `±0` and NaN patterns while preserving infinities. |
| `OctreeNodeFrame.*`, `OctreeNodeData.*`, `NodeOperationResult.hpp`, `SpaceType.hpp`, `BrushTally.hpp`, `SimplificationResult.hpp` | Per-recursion frame, traversal result, Empty/Surface/Solid classification, and the material aggregation results used when children collapse into a parent. |
| `ShapeArgs.hpp`, `ShapeSdfCache.hpp`, `OctreeThreadContext.hpp` | Inputs of one apply, the per-thread generation-tagged transient cache for lattice SDF values and heightfield columns, and the reusable thread-local context that owns it. `ShapeSdfCache` is not used for persistent node-payload deduplication. |
| `OctreeNodePayloadAnalysis.*`, `OctreeNodePayloadAnalysisResult.hpp` | Read-only measurement of full node payload sharing vs separate SDF-lattice and material-only sharing, reporting actual inline-baseline vs pooled node/payload bytes. |
| `Simplifier.*` | Decides whether eight children can collapse into their parent by re-interpolating the coarse field; tallies the parent's inherited brush/HSV/mapping. |
| `OctreeTriangleTessellator.*`, `EdgeCell.hpp`, `EdgeSpan.hpp`, `CellVertex.hpp`, `OctreeNodeTriangleHandler.hpp`, `Tesselator.*` | CPU adaptive Surface Nets topology walk: edge spans, LOD-aware cell lookup, triangle emission and the `Geometry` collector. Reference/offline path only (Blender export). |
| `IteratorHandler.*`, `ThreadPool.*`, `SmallFunction.hpp`, `OctreeSharedLock.hpp`, `UniqueChangeCollector.hpp` | Multithreaded traversal, cooperative fork-join thread pool, small-buffer task wrapper, recursive-read lock guard and deduplicated add/delete event collection. |
| `OctreeFile.*`, `OctreeNodeFile.*`, `OctreeNodeSerialized.hpp`, `OctreeSerialized.hpp` | Binary tree serialization: whole-tree streams plus per-node/chunk files, with a packed node record for disk. |
| `OctreeMemoryStats.hpp`, `OctreeRefinementControl.hpp` | Task 27 memory diagnostics (live/capacity slabs, payload sharing savings, budget denials) and per-apply refinement allowance/cancellation shared by recursive worker tasks. |
| `Model3DVersion.hpp` | Small `(meshId, version)` pair used to track a renderer mesh against its source node revision. |
| `compression/` | Adaptive SDF compression subsystem: structural DAG dedup, Symbol Dictionary, Fourier/Wavelet/LowRank, progressive residuals, Lorenzo, BlockFloat, AdaptiveQuant, memory-access-aware hybrid optimizer, error/LOD, CoW/incremental editor, validated serialization, GPU table packer with runtime direct/predecoded selection, cost/layout options and multi-scene benchmark; see [`compression/README.md`](compression/README.md) and [`docs/advanced_sdf_compression.tex`](../../../docs/advanced_sdf_compression.tex). |
| `residency/` | Vulkan-free native chunk storage, bounded parallel pager and persistence-aware residency lifecycle: Phases 1--2 stable integer `ChunkKey`, versioned `ChunkStoreManifest`/`ChunkStore` independent chunk files, fixed 136-byte header/CRC validation, canonical `OCTREE_GZIP` + verbatim `SDFCMP01_NATIVE` codecs, detached immutable `ChunkSnapshot`, shared-lock chunk capture, bounded save/load worker pools with revision ledger/coalescing/cancellation/atomic durable publication/diagnostics; Phase 4 `ChunkResidencyManager` orthogonal residency/durability/revision/access/representation ledger, octree mutation hooks, RAII pins/leases/reader guards, explicit `ChunkExternalConsumerGate` (no production provider yet), transactional `ChunkOctreeAttachment` page-out/page-in with exact restore/rollback, Task 27 authoritative regions + `Transient`/`Streaming` scratch admission/pressure maintenance and default-off `LocalScene` ownership; see [`residency/README.md`](residency/README.md), [`residency/API.md`](residency/API.md) and [`docs/specs/disk_backed_chunk_residency.md`](../../../docs/specs/disk_backed_chunk_residency.md). No Phase 5 renderer/GPU/ChunkManager integration or production page-out gate provider is implemented yet. |
| `morton/` | Vulkan-free Phase 6B Task A canonical Morton spatial index: octree/octant path codec, hierarchical prefix intervals and parent/child interval queries, world integer lattice and root-expansion helpers, `ChunkKey`/manifest lattice mapping without serialized-format changes, and optional default-off fixed cyclic-depth/Gray-code traversal orders; see [`morton/README.md`](morton/README.md) and [`morton/API.md`](morton/API.md). |
| `traversal/` | Vulkan-free Phase 6B Task B camera priority evaluation plus Task C hierarchical work scheduling: immutable validated/quantized `CameraPrioritySnapshot` (explicit zero-to-one projection contract, normalized world frustum planes), value-based `CellPriorityInput`, exact AABB distance/depth, conservative frustum classification, conservative projected pixel footprint, explicit readiness categories, deterministic `CellPriority` bands/comparator and pure `CameraPriorityEvaluator`; Task C `HierarchicalWorkScheduler` consumes Task B values for hierarchical frontier registration, per-epoch visibility/detail band queues, independent evaluation/expansion/selection/dispatch frame budgets, deterministic fairness accumulation/service quota, bounded hysteresis and resumable lifecycle states; see [`traversal/README.md`](traversal/README.md) and [`traversal/API.md`](traversal/API.md). |
| `raymarch/` | CPU-side flattened octree raymarch node/root records (`OctreeRaymarchNode` 96 B, `OctreeRaymarchRoot` 48 B) and `OctreeRaymarchTable`; nested `raymarch/progressive/` implements Phase 6B Task D progressive LOD refinement, immutable `ProgressiveNodeSet`/`NodeSetDelta`, fallback policy, deterministic versioning, last-valid controller, short-lock octree capture and CPU deterministic table bridge/parity; see [`raymarch/README.md`](raymarch/README.md), [`raymarch/progressive/README.md`](raymarch/progressive/README.md), [`raymarch/progressive/API.md`](raymarch/progressive/API.md). |

## Notes

- Runtime chunk vertices are written by `shaders/computation/octree/OctreeTriangles.comp` through `src/render/passes/octree/OctreeTopologyCompute`; the CPU walker never runs per frame.
- `treeMutex` is shared for traversal and exclusive for `apply`. `OctreeSharedLock` only takes the shared lock at the outermost nesting depth because `std::shared_mutex` is not recursive.
- `OctreeTransaction::begin()` owns that exclusive lock through `commit()`/`rollback()` (rejecting nested same-thread begin before locking); `Octree::apply()` on the owning thread reuses the lock while another thread blocks normally. The journal snapshots only pre-existing nodes/child blocks actually touched, tracks transaction-owned allocations and defers pre-existing detaches, so rollback restores topology/payload/material/UV/HSV/flags/LOD/version/root/structure-generation state bit-exactly; successful commit frees deferred objects and emits one aggregated mutation notification after unlocking. Rollback emits no mutation callback and suppresses per-apply structure-generation bumps.
- A node materialized from an existing/interpolated surface without recursing (`frame.node == NULL`, shape does not reach the cell, terminal below the apply's `minSize`) keeps the brush/material state inherited from its parent frame. The internal-cell brush/LoD aggregation only runs when `shapeChildren` actually populated the children in that apply, so a terminal interpolated surface node can never inherit `DISCARD_BRUSH_INDEX` and punch a raymarch hole.
- A terminal cell promoted from an Empty/Solid centre fast path to Surface (its corner `resultSDF` crosses zero even though the shape centre test missed the surface) is a new surface of the current apply and receives the painter's material. Its paint gate uses the shape's own corner classification (`SDF::eval(r.shapeSDF)`), not the centre-overwritten `r.shapeType`, so coarse terrain/cliff cells never render with the invalid `-1` brush.
- Workers must use their own `OctreeThreadContext`; the shape cache is generation-tagged so a new apply invalidates it without clearing storage.
- Node payloads are immutable and interned in 16 shards; editing a node setter (`setSDF`, `setBrush`, `setHSV`, `setTextureType`, `setData`, `setState`) re-interns a new payload (copy-on-write), so concurrent node materialization is safe. `OctreeAllocator::allocate()` binds the pool before `init()`, `deallocate()`/`reset()` release references and the pool destructor frees entries. Under a mid-apply memory-budget denial, aborted newly created child subtrees are reported through `deleteHandler` before their slabs are recycled so `UniqueChangeCollector` removes their pending add events (preventing later dispatch from dereferencing a freed/uninitialized node; regression in `tests/memory_budget_test.cpp`). Serialization (`OctreeNodeFile`) packs/unpacks through the accessors unchanged. `Octree::payloadPoolStats()` exposes intern/reuse/uniqueness counters; measured repeated-shape trees demonstrate the dedup ratio under `logs/sdf-compression/octree_payload_pool.log`.
- Node addresses are recycled, so change collectors key on address and replace entries rather than comparing node versions.
- `Octree::expand` wraps the old root into a doubled root; the new root is initialized before allocating its child block so the previous subtree stays attached.
- Task 27 memory protection: `Allocator<T>` slab growth is admitted through
  `MemoryBudgetController` (AuthoritativeWorld/Octree); payload slabs are
  admitted as AuthoritativeWorld/SdfPayload. `Octree::apply` takes the
  controller pressure policy's detail scale (coarser `minSize` under High /
  Critical), a per-apply new-node allowance derived from free slots plus
  admission headroom, and an optional cooperative cancel flag. Budget denial or
  cancellation stops refinement without corrupting existing nodes; newly
  created nodes/blocks are recycled when a cell aborts. `Octree::memoryStats()`
  reports reserved vs used slab bytes, `countNodesByRegion()` reports
  on-demand per-region node counts, `Octree::estimatedBytesPerNode()` shares
  the node+child-block+payload byte estimate used by refinement admission
  (also reused by TASK A2 placement root-budget diagnostics, with no second
  accounting system), and `reducedApplyCount()`/`budgetDeniedApplyCount()`
  expose pressure outcomes. Existing octree data
  model, serialization format and SDF semantics are unchanged.
- `OctreeNodePayloadPool` remains the exact persistent SDF/material payload
  deduplicator (canonical ±0/NaN keys, all payload fields in the hash/equality
  check, shared references counted once in memory accounting).
- Phase 4 persistence-aware residency hooks: `Octree::setMutationCallback` /
  `setResetCallback` report changed node cubes after releasing `treeMutex`
  (no-op applies do not report), `structureGeneration()` / `noteStructureChanged()`
  track structural invalidation/attach/detach generations, and
  `claimResidencyOwner`/`releaseResidencyOwner` enforce a single owning
  `ChunkResidencyManager` per octree. `Octree::apply` collects mutation cubes
  from actual field/topology changes; `Octree::reset` fires the reset hook
  after clearing/reinitializing the root. `ChunkResidencyManager` (in
  `residency/`) uses these hooks for monotonic chunk revisions, transactional
  page-out/page-in and Task 27 integration; `LocalScene` owns an optional
  default-off manager (`enableChunkResidency`, `registerChunkInLayer` rejecting
  global/Video layers, `pollChunkResidency`) and shuts it down before scene
  reset/replacement/destruction. See
  `docs/reports/persistence_aware_chunk_residency_implementation.tex`.
- Stable-slab reclamation (Phase 3 Option A): each `Allocator<T>` slab table
  entry keeps its immutable `startIndex = blockIdx * blockSize`, active flag,
  live object count, per-slot live bitmap and reserved bytes; slabs are never
  moved or compacted. `allocate()`/`emplace()` construct T in the slot and
  `deallocate()` destroys T once before returning the slot to the index free
  list. Completely empty slabs are released explicitly through
  `Allocator::reclaimEmptySlabs()`, `OctreeAllocator::reclaimEmptySlabs()` or
  `Octree::reclaimEmptySlabs()` (payload slabs also reclaim automatically on
  their final entry release); their free-list indices, debug tracking and
  backing storage (`mmap`/`munmap` on POSIX, `malloc`/`free` fallback) are
  removed without erasing or shifting the slab table, so empty table slots are
  reused with their original index ranges and all surviving
  `ChildBlock::children`/`OctreeNode::blockId` indices stay valid. `getIndex`,
  `getFromIndex` and `getFromIndices` reject inactive slabs, unallocated slots
  and stale indices while the slot is released. `reset()` destroys live objects
  and releases all slabs; allocator/performances/accounting are covered by
  `OctreeMemoryStats`, `OctreeNodePayloadPoolStats` and `AllocatorStats`
  (active/empty/reclaimed slabs, reserved/live/reclaimed bytes, budget denials
  and allocation failures). Task 27 slab accounting records capacity release
  exactly once and keeps object counters balanced. See
  `docs/reports/allocator_slab_reclamation_implementation.tex` and
  `scripts/test_allocator_slab_reclamation.sh`.
- See `docs/handbook/chapters/geometry/09-octree-and-meshing.tex`, `docs/specs/blender_export.md` and `docs/specs/sdf_compression.md`; the adaptive compression architecture/report lives in `docs/advanced_sdf_compression.tex`.

## Adaptive compression boundary

The compression subsystem under `compression/` consumes an immutable snapshot
(`SdfSourceTree`) and keeps the original octree/raymarch table untouched as the
exact fallback. Scene bundle V7 and the Blender sidecar v2 carry per-scene
compression selection and optional compressed layer documents; the primary
raymarch traversal remains the existing 96-byte node path (GPU compressed
representation/packer and GLSL evaluation library are compiled and
experimental; see the report limitations).

Phase 5: `Octree::intersectLocked()` lets a caller-held shared lock cover an intersection plus subsequent SDF queries; `UniqueChangeCollector::discardCube()` drops pending raw-node events by copied cube bounds without dereferencing nodes.

## Clipped regional refinement

`Octree::shape` treats a non-finite (INFINITY) shape-centre sample as a
possible clipped/regional field: when `SignedDistanceFunction::check(cube)`
reports the cube is not disjoint, traversal still descends so a bounded
`MoonTerrainRegionSdf` inside a much larger root cube can refine its local
region without touching existing nodes outside it.
