# `src/geometry/octree/traversal/`

Vulkan-free, value-based Phase 6B traversal modules for camera-prioritized
octree scheduling. Task B provides immutable validated camera snapshots,
value-based cell inputs and deterministic Task B priority evaluation. Task C
consumes those values through a deterministic hierarchical work scheduler with
frontier management, priority-band queues, frame budgets, fairness accumulation,
bounded hysteresis and resumable work selection. The folder has no renderer,
camera-object, Vulkan, GPU, residency-manager, worker-thread or ray-marching
dependency.

**API reference:** [API.md](API.md)
**Task B contract:** [`docs/specs/camera_priority_evaluation.md`](../../../../docs/specs/camera_priority_evaluation.md)
**Task C contract:** [`docs/specs/hierarchical_work_scheduling.md`](../../../../docs/specs/hierarchical_work_scheduling.md)

## Contents — Task B camera priority evaluation

| File | Purpose |
|---|---|
| `CameraPriorityStatus.hpp` | Validation/evaluation status enum and name helper (snapshot errors and invalid-cell diagnostics). |
| `CameraProjectionType.hpp` | Perspective / Orthographic snapshot mode enum and name helper. |
| `FrustumClassification.hpp` | Conservative AABB classification Inside/Intersecting/Outside (also visibility band 0/1/2). |
| `CellReadiness.hpp` | Explicit readiness/work-class categories (GPU published, staged, CPU resident, disk persisted, loading, unloading, unavailable, cap-pruned) and names. Values only; no residency lookup. |
| `CameraPrioritySnapshotParameters.hpp` | Raw value parameters: snapshot ID, position/basis, explicit projection type and matrix, viewport, LOD pixel target. Default matrix is identity and is rejected rather than fabricated. |
| `CameraPrioritySnapshot.hpp/.cpp` | Immutable quantized snapshot: validates basis/orthogonality/handedness, matrix structure/non-identity, zero-to-one near/far/FOV/aspect/focal scales, derives normalized inward world-space frustum planes, quantizes values and exposes snapshot getters. |
| `CellPriorityInput.hpp` | Value-based cell input: world AABB min/max, canonical `MortonCode`, layer/work IDs, current/desired edge detail, explicit readiness, per-layer LOD scale, fairness-age bucket. |
| `CellPriority.hpp/.cpp` | Immutable result values, integer bands, exact metrics and deterministic ascending priority comparator (valid precedes invalid; ancestor-first canonical Morton tie-break). |
| `CameraPriorityEvaluator.hpp/.cpp` | Pure evaluator plus static pure component helpers (exact squared AABB distance, complete-AABB depth interval, conservative frustum classification, projected pixel footprint). No allocation/state in evaluate(). |

## Contents — Task C hierarchical work queues and frame budgets

| File | Purpose |
|---|---|
| `WorkIdentity.hpp/.cpp` | Stable value identity `(canonical Morton, layer ID, work ID)` with deterministic canonical Morton ancestor-first ordering; reserved invalid sentinels; no pointer or insertion order. |
| `WorkClass.hpp` | Caller-supplied logical work-class metadata (`Root`, `Node`, `Refinement`, `Auxiliary`) and names. |
| `WorkState.hpp` | Explicit lifecycle states (`Pending`, `Ready`, `Deferred`, `Selected`, `Completed`, `Cancelled`, `Invalid`) and names. |
| `FairnessState.hpp` | Value snapshot of scheduler-owned fairness: deferred frames, accumulated bucket and service count. |
| `HysteresisState.hpp` | Value snapshot of per-item scheduling hysteresis (`retained`, `remainingFrames`). |
| `WorkCandidateInput.hpp` | Value registration input: `CellPriorityInput`, optional parent identity, work class, positive estimated cost units and expandable flag. |
| `WorkItem.hpp` | Immutable value snapshot of registered work (identity, optional parent, child count, effective state, class, cost, evaluated fairness-adjusted cell input, Task B priority, fairness/hysteresis state, generation, revision, expansion flags). No pointers escape. |
| `FrameBudget.hpp` | Deterministic integer per-stage budgets (`priorityEvaluation`, `frontierExpansion`, `workSelection`, `dispatchUnits`), explicit `kUnlimited`, zero-is-disabled, policy defaults (256/32/16/256) and `unlimited()`/`zero()` factories. |
| `SchedulerStatus.hpp` | Deterministic scheduler operation/frame status enum and names. |
| `SchedulerConfig.hpp/.cpp` | Explicit fairness and hysteresis policy configuration plus validation (`fairnessBucketPerDeferredFrame`, cap, quota period/min deferred frames, hysteresis retention frames). Invalid bucket-per-frame or cap rejects operations with `InvalidConfiguration`. |
| `FrameScheduleResult.hpp` | Immutable frame result: status/snapshot/generation/frame/snapshot ID, initial/consumed/remaining budgets, counters (examined/evaluated/expansions/selected/deferred/invalid), exhausted flags, selected `WorkItem` values and frontier expansion request `WorkItem` values. |
| `HierarchicalWorkScheduler.hpp/.cpp` | PIMPL scheduler: incremental frontier registration/validation, per-epoch visibility×detail band queues ordered by Task B comparator, stale-epoch refresh, pending-new queue, deterministic fairness index and quota, bounded hysteresis, stage budgets and weighted dispatch, explicit lifecycle operations and generation invalidation. |

## Actual engine contract used

- `Camera` exposes position, orientation-derived forward/up/right, view matrix,
  view-projection matrix and vertical FOV only; it has no projection-matrix
  getter and no near/far getter, and its projection defaults to identity with
  `getFovYDegrees()` returning a 60-degree fallback. The snapshot therefore
  requires an **explicit** projection matrix; identity/default projection is
  rejected (`IdentityProjection`). Callers obtain the matrix from the actual
  app construction (`glm::perspective` with Vulkan zero-to-one depth and the
  Y flip `proj[1][1] *= -1`) or equivalently from
  `camera.getViewProjectionMatrix() * inverse(camera.getViewMatrix())` after
  verifying consistency. Near/far are recovered from that matrix (subject to
  single-precision matrix precision for extreme far/near ratios); no magic
  default near/far or FOV is substituted.
- Projection convention is right-handed view space looking down `-Z`, Vulkan
  zero-to-one depth, column-major `glm::mat4`. Both normal and Y-flipped
  matrices are accepted; frustum extraction uses `near = clip.z >= 0` and
  `far = clip.w - clip.z >= 0`, not OpenGL near/far formulas.
- Existing ray-march LOD is distance-adaptive (`raymarchLodPixels` default 8,
  water scale 0.25). The evaluator preserves this by carrying
  `snapshot.lodPixels` and per-cell `lodTargetScale`; it does not modify shader
  or octree field semantics.
- Task C consumes `CameraPrioritySnapshot`, `CellPriorityInput`,
  `CameraPriorityEvaluator::evaluate()`, `CellPriority` and
  `CellPriority::comparePriority`/`operator<` unchanged. It never computes AABB
  distance, depth, frustum classification, projected footprint, detail bands,
  readiness ordering or LOD math itself. `OctreeNode*`/allocator addresses are
  deliberately not used as identity; canonical Task A Morton + layer/work IDs
  are the stable scheduling identity.

## Scope exclusions

No traversal queues, priority queues, scheduler, budgets, fairness/hysteresis
state, residency manager calls, page-in/page-out, Phase 5B integration,
renderer/GPU/Vulkan/shader changes, Hi-Z, camera-relative Morton rotation,
3D Hilbert traversal, `OctreeNode` or `ChunkKey`/format changes were added by
Task B. Task C remains CPU-only and adds no Task D progressive LOD
refinement/publication, parent-to-child rendering visibility transition,
GPU queue/submission, worker threads, async loading, disk paging/residency
integration, Phase 5B or epoch/quiescence integration. Task B fairness-age
bucket is caller-supplied input only; Task C accumulates it deterministically
and feeds a copy of `CellPriorityInput` before calling Task B.

## Verification

- `scripts/test_camera_priority.sh` → `tests/camera_priority_test.cpp`
  (Task B; 6,373 checks, normal and `CAMERA_PRIORITY_SANITIZE=1` ASan/UBSan;
  logs under `logs/camera-prioritized-morton/task-b/`).
- `scripts/bench_camera_priority.sh` → `tests/camera_priority_bench.cpp`
  (`camera_priority_benchmark.json` + readable `benchmark.log`; CPU-only
  wall-clock measurements, not frame time).
- `scripts/test_hierarchical_work_queue.sh` →
  `tests/hierarchical_work_queue_test.cpp` (Task C; 3,670 checks, 0 failures,
  normal and `WORK_QUEUE_SANITIZE=1` ASan/UBSan; logs under
  `logs/camera-prioritized-morton/task-c/`).
- `scripts/bench_hierarchical_work_queue.sh` →
  `tests/hierarchical_work_queue_bench.cpp` (`hierarchical_work_queue_benchmark.json`
  + readable `benchmark.log`; deterministic candidate sets 64–65,536 with a
  benchmark-only global-sort reference; CPU-only, not frame time).
