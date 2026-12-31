# `src/geometry/octree/traversal/`

Vulkan-free, value-based Phase 6B Task B camera priority evaluation. This
module turns an explicit validated camera state into immutable
`CameraPrioritySnapshot` values and evaluates value-based spatial cells into
deterministic `CellPriority` results for later hierarchical scheduler tasks.
It has no renderer, camera-object, Vulkan, GPU, residency manager, queue,
scheduler or budget dependency.

**API reference:** [API.md](API.md)  
**Contract:** [`docs/specs/camera_priority_evaluation.md`](../../../../docs/specs/camera_priority_evaluation.md)

## Contents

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

## Scope exclusions

No traversal queues, priority queues, scheduler, budgets, fairness/hysteresis
state, residency manager calls, page-in/page-out, Phase 5B integration,
renderer/GPU/Vulkan/shader changes, Hi-Z, camera-relative Morton rotation,
3D Hilbert traversal, `OctreeNode` or `ChunkKey`/format changes. Fairness-age
bucket is caller-supplied input only.

## Verification

- `scripts/test_camera_priority.sh` → `tests/camera_priority_test.cpp`
  (normal and `CAMERA_PRIORITY_SANITIZE=1` ASan/UBSan runs; logs under
  `logs/camera-prioritized-morton/task-b/`).
- `scripts/bench_camera_priority.sh` → `tests/camera_priority_bench.cpp`
  (`camera_priority_benchmark.json` + readable `benchmark.log` under the log
  directory; CPU-only wall-clock measurements, not frame time).
