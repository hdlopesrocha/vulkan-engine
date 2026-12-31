# `src/geometry/octree/raymarch/progressive/`

Vulkan-free Phase 6B Task D progressive LOD refinement and parent-to-child
representation transition model plus Task G shader-visible table validation.
This directory implements pure CPU value representation, validation, immutable
deltas/deterministic versioning, exact source capture from existing octree
data, fallback policy, a last-valid preserving transition controller and a
deterministic CPU bridge to the existing 96-byte `OctreeRaymarchTable` layout.
Task G adds `ProgressiveRaymarchTableValidator` and
`ProgressiveRaymarchShaderContract` as a host-only publication gate over the
complete shader-visible root/child graph; it changes no Task D representation,
delta, version, readiness or fallback semantics. It has no Vulkan/GPU, renderer,
frame-slot publication, residency manager, disk paging, worker-thread, async or
runtime enablement dependency.

**API reference:** [API.md](API.md)  
**Contract:** [`docs/specs/progressive_lod_refinement.md`](../../../../../docs/specs/progressive_lod_refinement.md)

**Task F GPU streaming:** [`gpu/README.md`](gpu/README.md) and [`gpu/API.md`](gpu/API.md)  
**Task G ray-marching integration:** [`docs/specs/progressive_raymarch_integration.md`](../../../../../docs/specs/progressive_raymarch_integration.md)

## Contents

| File | Purpose |
|---|---|
| `ProgressiveStatus.hpp` | Typed status diagnostics for capture, spatial validation, readiness, delta, controller and table bridge. |
| `ProgressiveDiagnostic.hpp` | Optional value diagnostic (status + offending identity/slot). |
| `RefinementReadiness.hpp` | Distinct direct-child readiness values: exact surface, exact empty/solid, known-unavailable surface, loading, unknown, stale, invalid; helpers. |
| `ProgressiveSourceIdentity.hpp` | Explicit content epoch / tree generation / source revision / source snapshot value token. |
| `ProgressiveVersion.hpp` | Deterministic dual-word content-derived node-set version. |
| `ProgressiveNodeRecord.hpp/.cpp` | Immutable exact source node payload record (SDF corners, cube, material/brush/HSV/UV, LOD/chunkLod, Lipschitz, derived-payload flags, source leaf/type); validates finite metadata/NaN rejection with documented +INF SDF sentinel preservation. |
| `ProgressiveNode.hpp` | Stable `WorkIdentity` + exact record value. |
| `ProgressiveChildExpansion.hpp` | Value input (`ProgressiveChildGroup` + exact captured child records) for deterministic batched Task D expansion. |
| `ProgressiveLayerRoot.hpp` | Root identity/layer ID/renderer kind value. |
| `ProgressiveChildGroup.hpp/.cpp` | Eight-slot readiness/child-identity classification, completeness, surface/fallback/pruned masks and child type codes. |
| `ParentFallbackDisposition.hpp`, `ParentFallbackPolicy.hpp/.cpp` | Pure policy preserving existing shader parent-field fallback semantics; unknown/loading/unavailable never map to Empty/Solid; node-cap pruning and progressive deferral remain distinct host dispositions. |
| `ProgressiveNodeSet.hpp/.cpp` | Immutable canonical node set (roots, exact node records, complete groups), structural/spatial/connectivity validation, parent expansion, content-derived version/hash and explicit full-content verification. |
| `ProgressiveDeltaOperationKind.hpp`, `ProgressiveDeltaOperation.hpp` | Deterministic ordered delta operations (replace group, insert children in `CUBE_CORNERS` slot order). |
| `NodeSetDelta.hpp/.cpp` | Immutable change set with previous/new versions, parent/record, group/records/masks/types, ordered operations, stale-base rejection, validation and atomic apply. |
| `ProgressiveRepresentationState.hpp` | Explicit lifecycle state enum (CoarseValid, DetailWanted, DataUnavailable, Staged, Eligible, Published, Retired, Rejected). |
| `ProgressiveRepresentationController.hpp/.cpp` | Controller preserving last-valid representation across staging/eligibility/commit/reject/cancel/source invalidation/fresh-base recovery, retaining retired immutable snapshots. |
| `ProgressiveOctreeCapture.hpp/.cpp` | Short-read-lock immutable capture adapter from existing `Octree`/`OctreeNode` values (root node set, direct children, and Task E path-based `captureDirectChildrenAtPath` under one shared lock); copies everything under lock and retains no pointers/locks. |
| `ProgressiveTableBuilder.hpp/.cpp` | CPU-only deterministic bridge to existing `OctreeRaymarchTable` (96-byte records, compact child masks/base, non-surface type bits, pruned/fallback bits, roots/surface AABB, host brush provenance), explicit cap failure with untouched output. |
| `ProgressiveTableParityResult.hpp`, `ProgressiveTableParity.hpp/.cpp` | Normalized semantic table parity comparison (canonical root/BFS addressing normalization, exact payload/mask/brush comparison). |
| `ProgressiveRaymarchShaderContract.hpp` | Task G audited shader contract constants: set 2 bindings 0/1, 96 B node / 48 B root ABI and alignment, `RM_MAX_ROOTS=32`, `RM_MAX_STACK=24`, leaf/payload/pruned/child-type bit shifts and buffer-size helpers. |
| `ProgressiveRaymarchTableValidationStatus.hpp` | Typed Task G validator rejection statuses (empty table, root limit/range/kind, unreachable/shared/cyclic node, child mask/base/range/type, pruned mask, leaf-with-children, non-finite node, non-dyadic child cube, depth exceeded). |
| `ProgressiveRaymarchTableValidationResult.hpp` | Validator result: valid/status/message, node/root/reachable counts, surface/pruned/non-surface slot counts, max depth and failing root/node/slot. |
| `ProgressiveRaymarchTableValidator.hpp/.cpp` | Complete CPU shader-table publication gate: validates every root node index/kind/bounds, unique reachable BFS graph, exact dyadic child cube/Morton layout, child mask/base contiguity and ranges, distinct stored/pruned/non-surface type bits, leaf consistency, finite SDF/cube values and depth <= shader stack. |

## Task E integration boundary

The CPU-only Phase 6B Task E bridge lives under
`src/app/controllers/progressive/` and consumes this module's public value
interfaces (`ProgressiveRepresentationController`, `ProgressiveOctreeCapture`,
`RefinementReadiness`, `ProgressiveSourceIdentity`, `NodeSetDelta`,
`ProgressiveTableBuilder`). It supplies deterministic residency-derived source
identities, maps Phase 5B chunk residency to readiness, protects capture with
existing reader leases and recovers fresh bases; this core keeps no residency,
LocalScene, MyApp, renderer or Vulkan dependency. See
[`docs/specs/progressive_residency_integration.md`](../../../../../docs/specs/progressive_residency_integration.md)
and [`src/app/controllers/progressive/README.md`](../../../../app/controllers/progressive/README.md).

## Scope exclusions

No Vulkan/GPU/shader/raymarch algorithm change, renderer or MyApp/LocalScene
production lifecycle integration, GPU frame-slot publication, automatic chunk
paging, `ChunkResidencyManager`, disk IO/decompression, threads/async callbacks,
Phase 5B changes, Task A Morton or Task B priority semantics, Task C
queue/budget/fairness/hysteresis semantics, `OctreeNode`/`ChunkKey`/persistent
serialization format changes, procedural geometry synthesis, SDF recompression,
QEF, Marching Cubes or Surface Nets generation. No default runtime behavior is
enabled.

## Verification

- `scripts/test_progressive_lod_refinement.sh` →
  `tests/progressive_lod_refinement_test.cpp` (990 checks, 0 failures, normal
  and `PROGRESSIVE_LOD_SANITIZE=1` ASan/UBSan; logs under
  `logs/camera-prioritized-morton/task-d/`).
- `scripts/bench_progressive_lod_refinement.sh` →
  `tests/progressive_lod_refinement_bench.cpp` (median + p95 timings:
  deterministic model depths 1/2/3 with 9/73/585 base nodes plus actual
  two-layer octree fixture capture, baseline vs progressive table build,
  normalized parity, repeated refinement and readiness policy; raw JSON/log
  under `logs/camera-prioritized-morton/task-d/`).
- `scripts/test_progressive_raymarch_integration.sh` →
  `tests/progressive_raymarch_integration_test.cpp` (Task G shader contract,
  full table graph validator, parent-fallback/classification bounds, immutable
  revision/frame-slot coherence, fresh-base recovery and all shader consumer
  bindings; 70 checks, 0 failures normal + ASan/UBSan; TSan runtime unavailable
  in this container with `unexpected memory mapping`; logs under
  `logs/camera-prioritized-morton/task-g/`).
- `scripts/test_progressive_task_h.sh` → `tests/progressive_task_h_test.cpp`
  (Task H deterministic batched expansion equivalence/failure atomicity plus
  malformed shader-table and Task F stale-source/frame-slot failure injection;
  logs and failure-injection JSON under
  `logs/camera-prioritized-morton/task-h/validation/`).


## Task F GPU streaming boundary

`gpu/` contains the Vulkan-free Task F planner/mirror/coordinator that converts
this module's immutable `ProgressiveNodeSet`/`ProgressiveTableBuilder` output
into exact incremental/full upload plans and GPU representation metadata. Task
F never changes Task D node-set/delta/readiness/version/fallback semantics; the
production Vulkan owner executes the validated plan through the existing
immutable raymarch table revision transfer. See
[`docs/specs/progressive_gpu_streaming.md`](../../../../../docs/specs/progressive_gpu_streaming.md).


## Task G ray-marching integration boundary

`ProgressiveRaymarchTableValidator` inspects the complete shader-visible
`OctreeRaymarchTable` before the renderer may publish a progressive immutable
revision. It enforces the existing 96 B/48 B ABI, 16 B record alignment,
`RM_MAX_ROOTS`/stack bounds, root range/kind, unique reachable graph, contiguous
child indices, exact dyadic child cubes, mutually exclusive stored/pruned/
non-surface child encoding and finite payload/cube values. The shader traversal
continues to use the validated Task D table encoding: stored surface children
descend, pruned/unavailable surface slots keep parent trilinear fallback,
exact Empty/Solid children skip by classification and invalid tables never
publish. Task G adds no second revision/upload/frame-slot system and preserves
Task F's opt-in default-off production lifecycle and full-table fallback. See
[`docs/specs/progressive_raymarch_integration.md`](../../../../../docs/specs/progressive_raymarch_integration.md).
