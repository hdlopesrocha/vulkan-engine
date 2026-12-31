# Camera priority evaluation contract (Phase 6B Task B)

Status: **Task B implemented** (CPU-only, Vulkan-free). Phase 6B Tasks C--H
remain separate. This module implements immutable camera snapshots and
deterministic cell priority evaluation; it does not implement traversal
queues, scheduling budgets, fairness accumulation, hysteresis, residency
integration, GPU streaming or ray-marching changes.

Task C (`docs/specs/hierarchical_work_scheduling.md`) consumes this module's
snapshot/evaluator/`CellPriority` comparator unchanged; its scheduler-owned
fairness state feeds `CellPriorityInput::fairnessAgeBucket` before evaluation
without changing Task B comparator semantics.

Architecture contract: `docs/camera_prioritized_morton_progressive_sdf_rendering_architecture.tex`.
Implementation report: `docs/camera_prioritized_morton_task_b_implementation.tex`.

## Actual engine projection contract (audited)

- `Camera` exposes `getPosition`, `getForward`, `getUp`, `getRight`,
  `getViewMatrix`, `getViewProjectionMatrix`, `getFovYDegrees`; it exposes no
  projection-matrix getter and no near/far getters. Its stored projection is
  identity by default and `getFovYDegrees()` returns a 60-degree fallback when
  no perspective matrix is set (`projection[1][1] <= 1e-6`). The snapshot
  requires an explicit projection matrix and rejects identity/default
  projection rather than using that fallback.
- MyApp builds right-handed projections with `glm::perspective` under
  `GLM_FORCE_DEPTH_ZERO_TO_ONE` (Vulkan zero-to-one depth), then applies the
  Vulkan Y flip `projection[1][1] *= -1`. FOV is clamped 5..170 degrees in
  animation paths; settings default near 0.1 / far 8092 with near<far
  validation. `CameraPrioritySnapshot::vulkanPerspectiveMatrix` and
  `vulkanOrthographicMatrix` reproduce the zero-to-one contract for validation
  and tests.
- Matrix convention is column-major `glm::mat4`, right-handed view space looking
  down `-Z`. Frustum extraction uses `near = clip.z >= 0` and
  `far = clip.w - clip.z >= 0` (not OpenGL near/far rows). Both Y-flipped and
  non-Y-flipped matrices are accepted; plane classification is invariant to
  the Y-flip sign for the same world bounds.

## Snapshot validation, quantization and determinism

`CameraPrioritySnapshotParameters` carries snapshot ID, position, explicit
forward/up/right basis, projection type (`Perspective` or centered
`Orthographic`), explicit matrix, viewport size and LOD pixel target.
`CameraPrioritySnapshot::tryCreate` validates and quantizes into an immutable
value:

- Rejects non-finite values; zero/out-of-tolerance basis lengths
  (`kBasisUnitTolerance=1e-4`), non-orthogonal (`1e-4`) or left-handed basis;
  zero viewport; unsupported projection enum; identity/default projection;
  unsupported or non-finite projection structure; projection/viewport aspect
  mismatch (`kAspectTolerance=1e-3`); FOV outside 5..170 degrees; invalid
  near/far (`near<=0`, `far<=near`); invalid focal scales; degenerate frustum;
  non-positive/non-finite `lodPixels` (default 8.0).
- Quantization grid: position 1e-4; basis components 1e-6 followed by
  deterministic normalization/re-orthonormalization; near/far/orthographic
  extents 1e-6; aspect 1e-6; FOV/horizontal FOV 1e-5 degrees; focal pixel
  scales 1e-4; LOD pixel target and projected-pixel conservative maximum
  1e-4. Rounding is `llround(value/step)*step` with zero normalized to +0;
  values beyond safe integer range reject. Frustum planes are derived from the
  quantized basis/position/projection values and normalized in double without
  an independent absolute coefficient grid, preserving tiny far-plane normals
  for large far/near ratios.
- Near/far are recovered from the supplied matrix; because the app matrix is
  single-precision float, extreme far/near ratios (e.g. 0.1/8092) can shift
  recovered far by a fraction of a percent. This is documented as a numerical
  limitation; no synthetic near/far fallback is invented.
- Snapshot ID is caller-supplied and preserved; the module has no global
  counter, clock, random state or mutable cache.

## Cell contract and evaluation

`CellPriorityInput` carries world AABB min/max (non-cubic allowed), canonical
Task A `MortonCode`, layer ID, stable work ID, current/desired edge lengths
(world units, finite >0), explicit `CellReadiness`, per-layer `lodTargetScale`
(finite >0; solid 1.0, water 0.25) and caller-supplied fairness-age bucket.
Reserved invalid ID sentinels are `UINT32_MAX` / `UINT64_MAX`.

Geometry and bands:

- Exact squared AABB distance uses per-axis closest point in double; 0 inside
  or on the box. Centre/sphere distances are benchmark comparison baselines
  only, never production inputs.
- Depth interval is the full AABB support along `forward` (positive in front,
  negative behind); crossing camera/near planes and negative depths remain
  evaluated.
- Frustum classification uses six normalized inward world planes: whole box
  outside a plane by more than `kFrustumTolerance=1e-5` -> Outside; touching or
  uncertain -> Intersecting; strictly inside -> Inside. Outside is a priority
  class only.
- Perspective footprint projects all eight corners when the whole box is in
  front of near and takes the maximum projected extent, capped at viewport
  diagonal; camera inside/behind/crossing camera or near plane returns the
  conservative maximum. Orthographic footprint uses projected world extents
  times focal pixels per unit, capped.
- Target pixels = snapshot `lodPixels * lodTargetScale`;
  `deficitRatio = max(1, footprint/target, currentEdge/desiredEdge)` capped at
  17.0; `level = floor((deficitRatio-1)/(1/256))` clamped 4095;
  `detailDeficitBand = 4095 - level` (more deficit -> smaller/better band);
  `screenSpaceErrorPixels = max(0, footprint - target)`. Default 8 px and
  water 0.25 preserve existing shader LOD semantics without changing shader or
  octree LOD fields.
- Readiness categories are values only: GpuPublished(0), StagedForGpu(1),
  CpuResident(2), DiskPersisted(3), Loading(4), Unloading(5), Unavailable(6),
  CapPruned(7). Lower value = preferred/cheaper to complete; no residency
  lookup or mutation occurs.

## Comparator and invalid behavior

`CellPriority::comparePriority` is an ascending lexicographic ordering where
`less` means higher priority. Valid results precede invalid. Valid key order:
visibility band, detail-deficit band, exact squared AABB distance, exact min
camera depth, readiness band, fairness-age bucket descending (older/larger
first), canonical Morton ancestor-first (Task A), layer ID, work ID, snapshot
ID. No pointers, insertion order, random values, clock or NaN ordering enter.
Invalid cells are deterministic lowest-priority results carrying a
`CameraPriorityStatus` diagnostic; `evaluate` is pure, allocation-free and
stateless. `InvalidMorton` is reserved/defensive because Task A `MortonCode`
values are always valid canonical keys and Task B does not duplicate encoding.

## Exclusions

No traversal/priority queues, scheduler, per-frame budgets, fairness/hysteresis
state, residency manager calls, page-in/page-out, Phase 5B/MyApp/SceneServer
integration, GPU/Vulkan/shader/streaming work, Hi-Z, camera-relative Morton,
3D Hilbert, `OctreeNode`/`ChunkKey`/format changes or LOD metadata changes.

## Verification

- `scripts/test_camera_priority.sh` → `tests/camera_priority_test.cpp`
  (6,373 checks, normal + ASan/UBSan).
- `scripts/bench_camera_priority.sh` → `tests/camera_priority_bench.cpp`
  (`camera_priority_benchmark.json` + readable `benchmark.log`).
- Regression runs include `scripts/test_morton_spatial_index.sh` and the
  existing octree/residency suites; logs under
  `logs/camera-prioritized-morton/task-b/`.
