# `src/app/controllers/progressive/`

CPU-only Phase 6B Task E coordination bridge connecting Task C
`HierarchicalWorkScheduler`, Task D `ProgressiveRepresentationController` and
Phase 5B `ChunkResidencyManager`/`ChunkResidencyLease`/lifecycle events. Task D
core under `src/geometry/octree/raymarch/progressive/` keeps no residency or
runtime dependency; this app-layer bridge owns no second manager/pager/
scheduler/controller and performs no GPU upload/publication, frame-slot work,
Vulkan calls, shaders or blocking disk IO.

**API reference:** [API.md](API.md)
**Contract:** [`docs/specs/progressive_residency_integration.md`](../../../../docs/specs/progressive_residency_integration.md)

## Contents

| File | Purpose |
|---|---|
| `ProgressiveResidencyAvailability.hpp` | Explicit availability enum distinguishing resident exact, page-in loading, unloading, paged-out exact, retryable failed, missing record/file, corrupt/unsupported/stale/invalid sources. |
| `ProgressiveGeometryEvidence.hpp` | Optional authoritative geometry classification (Empty/Solid/Surface/Unknown) used only by safe mapping rules. |
| `ProgressiveResidencyMapping.hpp` | Value mapping result (availability, Task D readiness, residency state, revisions, requestable flag, diagnostics). |
| `ProgressiveResidencyMapper.hpp/.cpp` | Pure mapping layer from `ChunkResidencyRecord` to Task D `RefinementReadiness`; missing/loading/unloading/paged-out/corrupt/stale/unsupported sources never map Empty/Solid; KnownUnavailableSurface only with authoritative Surface evidence. |
| `ProgressiveSourceComponent.hpp`, `ProgressiveSourceIdentityRequest.hpp`, `ProgressiveSourceIdentityComponents.hpp`, `ProgressiveSourceIdentityResult.hpp`, `ProgressiveSourceIdentityProvider.hpp/.cpp` | Deterministic canonical multi-chunk source identity provider for Task D `ProgressiveSourceIdentity` with exact sorted component set retained for validation beyond hash equality. |
| `ProgressiveResidencyWorkRequest.hpp` | Value binding of WorkIdentity to parent/root identity, required canonical `ChunkKey` set, parent CUBE_CORNERS path, renderer kind, base-capture flag. |
| `ProgressiveResidencyCoordinatorConfig.hpp` | Explicit bounded pump budgets (lifecycle queue/events, completions, page-in requests/tickets, retained work bindings across generations, source captures, retry policy, ChunkPriority, scheduler config). |
| `ProgressiveResidencyWorkPhase.hpp`, `ProgressiveResidencyWorkDiagnostic.hpp`, `ProgressiveResidencyPumpResult.hpp` | Work phase/diagnostics and bounded pump counters/result. |
| `ProgressiveResidencyCoordinator.hpp/.cpp` | Thread-safe listener event queue, main-thread pump, source identity/epoch invalidation, Task C generation/re-registration, reader-guard protected capture, page-in demand/ticket ownership/cancel/retry, Task D fresh-base/stage/eligibility/commit orchestration and teardown. |

## Ownership and integration

- `LocalScene` continues to own the opt-in `ChunkResidencyManager`; MyApp binds
  the production `RendererChunkQuiescenceGate` and a coordinator lifetime token
  only while that active local scene has residency enabled. `MyApp::unbindChunkResidency`
  unbinds the coordinator, cancels coordinator-owned page-in tickets, removes
  listeners and clears work before manager/gate teardown. `MyApp::pumpChunkResidency`
  runs existing bounded manager maintenance/completion handling first, then the
  coordinator's bounded event/demand/capture pump, then consumes queued
  invalidation events. Coordinator has no bindings by default, so no automatic
  paging or runtime behavior is enabled.
- Lock order is preserved: `Octree::treeMutex -> manager metadata mutex ->
  pager/memory/controller locks`. Protection leases are acquired before capture
  and released before Task D validation/stage/commit or any return; no tree or
  manager lock is held across async loads/events or immutable snapshot lifetime.
  Lifecycle callbacks only enqueue compact event values into a bounded mutex-
  protected queue and never touch scheduler/controller/scene/renderer.

## Verification

- `scripts/test_progressive_residency_integration.sh` →
  `tests/progressive_residency_integration_test.cpp` + support header: real
  manager/store/pager, Task C/D APIs, mapping/page-in/events/protection/epoch/
  teardown/concurrency matrix; logs under
  `logs/camera-prioritized-morton/task-e/`; optional ASan/UBSan and TSan build
  flags (TSan requires a runtime-compatible host).
- `scripts/bench_progressive_residency_integration.sh` → median/p95 micro
  metrics and resident/mixed-paged-out/deferred/invalidation/failure-heavy
  workloads; JSON/log under the same log directory.
