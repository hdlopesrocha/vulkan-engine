# Incremental CPU-to-GPU progressive streaming contract (Phase 6B Task F)

Status: **Task F implemented** (production opt-in path; CPU planner/coordinator
and Vulkan renderer integration). Task G shader/raymarch traversal integration
and Task H final acceptance remain separate. Task F consumes Task A–E outputs
without changing their Morton, camera priority, scheduler, representation or
residency semantics; it introduces no shader/material ABI, no new storage/pager
format, no default-on GPU path and no blocking device wait on the normal path.

## Ownership and dependency boundary

- `src/geometry/octree/raymarch/progressive/gpu/` is a Vulkan-free CPU module:
  it never includes `LocalScene`, `ChunkResidencyManager`, `MyApp`, Vulkan or
  renderer headers and owns no scene/octree/chunk/node pointers. It consumes
  immutable Task D `ProgressiveNodeSet`/`ProgressiveTableBuilder` output and
  authoritative Task E `ProgressiveSourceIdentity` values.
- `src/render/passes/octree/OctreeRaymarchRenderer` remains the production GPU
  owner: immutable `SharedRevision` device buffers, per-frame descriptor sets,
  staging arena, transfer->shader barriers, frame-slot binding/retirement and
  scene clear/cleanup. Task F adds the opt-in
  `VULKAN_PROGRESSIVE_GPU_STREAMING=1` path and `uploadProgressive` /
  `pumpProgressiveGpuStreaming` / `invalidateProgressiveGpuSource` /
  `resetProgressiveGpuStreaming` hooks; default `upload()` full-table path is
  unchanged and remains the fallback.
- `MyApp` wires `pumpProgressiveGpuStreaming` into the frame update path only
  when the renderer opt-in is enabled and either the Task E coordinator holds a
  valid immutable representation or the explicitly opt-in headless diagnostic
  `VULKAN_PROGRESSIVE_GPU_STREAMING_TEST=1` captures an initial layer base
  through the real Task D capture API. It never enables paging/residency by
  default and does not duplicate Task E scheduling.

## Audited GPU table ABI

The existing production layout is authoritative and unchanged:

- `OctreeRaymarchNode` = **96 bytes** (6 x `vec4`): `sdf0`, `sdf1`,
  `cubeMinSize`, `meta` (`x` lod/resolved material, `y` compact child base,
  `z` brush index, `w` flags leaf/payload/pruned/child types in bits
  8..15/16..31), `hsv0`, `hsv1` (UV data, 1/Lipschitz, child mask).
- `OctreeRaymarchRoot` = **48 bytes**: `nodeIndex`, `layerId`, `kind`
  (0 solid/1 water), padding, `surfaceMin`, `surfaceMax`.
- Child addressing is canonical root order + BFS child order with contiguous
  stored children; a small logical change can shift downstream GPU indices.
  Task F therefore never maps `NodeSetDelta::changedNodes()` directly to GPU
  offsets: it builds the deterministic target via `ProgressiveTableBuilder` and
  compares actual node/root bytes against the tracked CPU mirror.

## Representation metadata and validity

`ProgressiveGpuRepresentationMetadata` tracks the exact Task D
`ProgressiveVersion`, full Task E `ProgressiveSourceIdentity`, scene binding
token, publication sequence, ABI version, table hash, node/root counts and
capacities, fresh-base/incremental flags, state and last GPU-use token. A
representation is publishable only after all operations completed, the CPU
mirror matches the target byte-exactly and passes `ProgressiveTableParity`,
and publication is not superseded/invalidated. Exact source/version values are
compared; hashes alone are never proof of equality.

## Upload planning, full replacement and CPU mirror

`ProgressiveGpuUploadPlanBuilder` emits owned immutable `NodeFull`/`NodeRange`/
`RootFull`/`RootRange` operations with byte offsets/sizes, 16-byte record
alignment, target version/source and staging payloads. Node/root bytes are
compared record-wise; changed records are coalesced when the unchanged gap is
within `coalesceGapBytes`, with exact changed/avoided byte accounting. Full
replacement is selected deterministically for: no base/initial upload, fresh
base recovery, ABI mismatch, logical truncation/count shrink, too many ranges
(`maxIncrementalRanges`), or changed bytes at/above
`fullReplacementByteFraction`. Capacity growth can stay incremental when the
changed fraction/range limits permit. Plan validation rejects unaligned,
out-of-bounds, overlapping/unordered or malformed operations.

`ProgressiveGpuTableMirror` reconstructs target bytes from base shape plus
operations with transactional failure semantics (failed apply leaves the
mirror unchanged). Final publication requires exact node/root byte equality
and `ProgressiveTableParity::compare(...).equal`, including host brush
provenance metadata; the mirror equals a fresh deterministic full build for
full, single/multiple incremental, root/node and growth/truncation cases.

## Staging, budgets and scheduling

`ProgressiveGpuStreamingConfig` bounds max node/root records, upload ops and
bytes per pump, outstanding batches, staging bytes/blocks, unpublished and
retired representations, full-replacement fraction, incremental range count
and coalescing gap. `ProgressiveGpuStreamingCoordinator` owns immutable staging
vectors per plan, submits deterministic batches within budgets, defers safely
when outstanding budgets are full, supports completion/failure/cancellation
and latest-wins supersession, and frees staging on publish/fail/cancel/unbind.
No source chunk, reader guard, scene/octree pointer or disk IO is retained; all
upload bytes are copied owned values before asynchronous completion.

## Publication, frame slots and retirement

`ProgressiveGpuStreamingCoordinator` keeps unpublished plans invisible until
`publishReady`; completion verifies mirror parity before becoming ready. Frame
slots bind a published sequence with a unique use token (multiple slots and
multiple in-flight uses supported). A new publication retires the previous
representation metadata/resource token, but the retired entry remains alive
while any active frame use token or bound frame-slot descriptor references its
publication sequence. Completion/rebinding finalizes retirement only when all
references are gone. The retired queue is bounded by
`maxRetiredRepresentations`; if full, `publishReady` returns
`RetiredCapReached` and keeps the ready pending representation unpublished
without destroying any in-use resource.

In the production renderer, `uploadProgressive` validates/publishes through the
coordinator and executes the existing immutable `SharedRevision` transfer
(device-copy unchanged ranges from the previous revision + host staging copies
for changed ranges; explicit HOST->TRANSFER and TRANSFER_WRITE->
FRAGMENT/COMPUTE_SHADER barriers; no `vkDeviceWaitIdle`/`vkQueueWaitIdle`).
The new revision is bound to the current frame slot only after the transfer
succeeds, while other slots continue referencing their complete old immutable
revision until their own frame-safe rebind. Existing `SharedRevision::users`
counts descriptor references; the slot fence wait in the update contract
ensures a released slot's submitted work has completed. Source invalidation
cancels unpublished work and preserves published/in-flight revisions; recovery
requires a fresh full base.

## Task integration

- **Task D:** consumes `ProgressiveNodeSet`, version, exact source identity,
  controller current/published snapshots and `ProgressiveTableBuilder`/parity;
  staged candidates are never uploaded unless they become controller current.
  Task D set/delta/version/readiness/fallback semantics are unchanged.
- **Task E:** consumes source identity, content epoch and scene binding token;
  invalidation requires fresh base; Task F never requests page-in, owns tickets,
  acquires residency leases, polls pager or infers missing geometry.
- **Task C/A/B:** unchanged; source identity includes task-provided content/
  revision metadata, no new Morton/priority/scheduler behavior.

## Exclusions and Task G handoff

No Task G shader/raymarch traversal/read-loop changes, Task H acceptance, new
material/shader ABI, new storage or pager formats, procedural geometry, QEF/MC/
Surface Nets, automatic default-on paging/GPU streaming, blocking disk IO,
`vkDeviceWaitIdle`/`vkQueueWaitIdle` on the normal progressive path, or
unrelated renderer refactoring. Task G must consume the Task F published
immutable GPU resources/metadata (per-slot revision selection, source/version/
publication sequence, completion state) and add its shader/traversal runtime
integration without duplicating Task F upload planning, staging, frame-slot
retirement or Task E residency/epoch coordination.


## Task G integration follow-up

Task G keeps this Task F contract (including its planner/mirror/coordinator,
owned staging, immutable revision transfer and frame-slot retirement) intact.
It adds the pre-publication `ProgressiveRaymarchTableValidator` gate in the
renderer and validates real successive Task D/E/F refinements through all
production ray-marching consumers; see
`docs/specs/progressive_raymarch_integration.md` and
`docs/camera_prioritized_morton_task_g_implementation.tex`.

## Task H lifecycle validation diagnostics

Task H changes no Task F planner/mirror/coordinator, staging owner, revision
transfer or frame-slot retirement semantics. It adds opt-in diagnostic fields
used to validate them on the production GPU path: `publishMs` and `tableHash`
on Task F publication logs, `bindMs` on Task G frame-slot binding logs, and
progressive `publicationSeq`/`sourceEpoch`/node count on revision-release logs.
The production stress driver publishes bounded chunks and verifies from the
ordered log that old revisions stay alive while any slot references them and
are released only after the last slot migrates; full evidence and closure are
in `docs/camera_prioritized_morton_task_h_implementation.tex`.
