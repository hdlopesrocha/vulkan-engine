# Residency-aware progressive scheduling and epoch integration contract (Phase 6B Task E)

Status: **Task E implemented** (CPU-only, Vulkan-free). Phase 6B Task F
(incremental CPU-to-GPU streaming) and later runtime/GPU publication remain
separate. Task E connects Task C hierarchical scheduling, Task D immutable
progressive representation lifecycle and the existing Phase 5B
`ChunkResidencyManager`/pager/lifecycle events/renderer quiescence binding. It
does not add GPU upload, Vulkan/shader/raymarch changes, a second residency
manager/pager/scheduler/controller, new disk formats/paging policy or default
automatic paging.

Architecture: `docs/camera_prioritized_morton_progressive_sdf_rendering_architecture.tex`;
Task C: `docs/specs/hierarchical_work_scheduling.md`; Task D:
`docs/specs/progressive_lod_refinement.md`; report:
`docs/camera_prioritized_morton_task_e_implementation.tex`.

## Ownership and dependency boundary

Task D core (`src/geometry/octree/raymarch/progressive/`) has no residency,
LocalScene, MyApp, RendererChunkQuiescenceGate or coordinator dependency. Task
E lives in `src/app/controllers/progressive/` and depends on Task C/D plus
Phase 5B public APIs. The coordinator owns one actual
`HierarchicalWorkScheduler`, one actual `ProgressiveRepresentationController`
and references the existing `ChunkResidencyManager` (LocalScene-owned in
production). It never creates a second manager, pager, scheduler or
representation state machine.

`LocalScene` remains the optional residency owner and existing
`MyApp::bindChunkResidency`/`unbindChunkResidency`/`pumpChunkResidency`
lifecycle remains authoritative. MyApp binds a coordinator only while that
active LocalScene has residency enabled; `unbindChunkResidency` unbinds/cancels
coordinator-owned tickets and removes listeners before manager/gate teardown;
`pumpChunkResidency` runs existing `LocalScene::pollChunkResidency` maintenance
first, then bounded coordinator pump, then existing invalidation consumption.
Coordinator has no default work bindings, so runtime paging defaults are
unchanged and unsupported/served scenes remain inactive.

## Source identity and epoch invalidation

`ProgressiveSourceIdentityProvider` deterministically aggregates:
`LocalScene::chunkContentEpoch` (or explicit provider), caller scene/layer
binding token, caller-owned source snapshot identity, and canonically sorted
`ChunkKey` components (`treeGeneration` from authoritative Octree structure
generation, current chunk revision). Insertion order is irrelevant; duplicate
keys and zero scene tokens reject. When all components share one nonzero tree
generation it is preserved in `ProgressiveSourceIdentity::treeGeneration` so
Task D capture validation passes; mixed tree generations are aggregated and
not silently treated as one tree. Exact sorted components are retained beside
the identity for full comparison (no hash-only proof).

Source identity changes on relevant chunk registration, dirty/revision change,
page-out request/commit/abort, page-in request/complete/failure, tree/reset,
scene binding token change, fresh coherent source capture replacement and
unbind/rebind. Coordinator pump compares authoritative relevant state
(residency, pending detach/page-out request, load/attach flags, revision,
record generation, tree generation, present/missing) and relevant lifecycle
transitions (`Registered, Dirty, PageOutRequested/Completed/Aborted,
PageInRequested/Completed/Failed, Unregistered`); SaveRequested/Saved/SaveFailed
do not invalidate source. Unrelated chunk lifecycle events/epoch bumps do not
invalidate coordinator work. Invalidation calls Task D `setSourceIdentity`
(preserving current valid snapshot and rejecting staged candidates),
increments Task C scheduler generation via `invalidateGeneration`, clears
active selected work, retains owned tickets only for chunks still Loading, and
marks all non-terminal bindings for re-registration. Fresh base recovery uses
`ProgressiveRepresentationController::installFreshBase` only after a complete
newly captured, validated, source-consistent base; retired snapshots remain
immutable/readable. Old work/generation tokens and stale candidates cannot
commit; cross-epoch records are never mixed.

## Residency-to-readiness mapping

`ProgressiveResidencyMapper` maps `ChunkResidencyRecord` (or missing record)
explicitly:

| Record state | Availability | Task D readiness | Page-in? |
|---|---|---|---|
| Resident exact tree, no pending detach, matching revision | ResidentExact | Unknown unless authoritative evidence: Empty/Solid/Surface -> exact/known-safe respective | no |
| Resident native/unsupported representation or missing tree | UnsupportedRepresentation/InvalidRecord | InvalidData | no |
| Loading / pending attach | PageInLoading | Loading | no duplicate |
| Unloading / pending detach/page-out request | Unloading | Loading | no |
| PagedOut with exact persisted file (revision match) | PagedOutExact | Loading (KnownUnavailableSurface only with authoritative Surface evidence) | yes |
| Failed transient/lost source with exact persisted file | FailedRetryable | Loading (KnownUnavailableSurface only authoritative Surface) | retry bounded |
| Failed/missing persisted file | MissingPersisted | Unknown | no |
| Failed corrupt/check/size/decode snapshot | CorruptPersisted | InvalidData | no |
| Stale expected revision | StaleRevision | StaleSource | no |
| Missing manager record | MissingRecord | Unknown | no |

No missing/loading/unloading/paged-out/corrupt/stale/unsupported source maps to
`ExactNonSurfaceEmpty/Solid`. Exact Empty/Solid comes only from authoritative
resident octree evidence/capture; KnownUnavailableSurface only from
authoritative Surface evidence; unknown/loading/invalid preserve parent fallback
or defer without holes. Host mapping availability/diagnostic remains distinct
from Task D readiness and existing shader node-cap pruning fallback bits.

## Page-in demand, retries and tickets

Task C selected/expansion work bindings carry exact `WorkIdentity`, parent/root
identity and path, canonical `ChunkKey` set and base/refinement role. For each
required key coordinator consults mapper/manager record. PagedOutExact/retryable
failed keys call existing `ChunkResidencyManager::requestPageIn` within
explicit `maxPageInRequestsPerPump` and `maxPendingPageInTickets`; manager
coalescing (Loading) returns no duplicate request and coordinator tracks only
its own nonzero manager waiter ticket keyed by chunk. If another subsystem has
an in-flight load coordinator does not create a duplicate request; it waits for
events. Work remains Selected/deferred (or queued for expansion-only) while
Loading/Unloading; parent representation stays valid; no capture occurs on
partially attached tree. Tickets are cancelled only via coordinator-owned
handle (`cancelLoadRequest`) when last binding needing key is cancelled or on
teardown; other waiters/page-in workers are unaffected. `PageInFailed` events
increment binding retry counters; transient/retryable failures allow bounded
requests up to `maxLoadRetryAttempts`; exceeding cap becomes typed
TerminalFailed (cancelling selected Task C work) without Empty/Solid or
representation change. Missing/corrupt/unsupported sources become typed terminal
diagnostics; parent remains valid. Fresh base recovery requires a complete
source-consistent capture after page-in completion.

## Protection, capture and lock ordering

Capture acquires `ChunkResidencyLease` reader guards for all required chunks in
canonical key order through `tryAcquireReaderGuard`; failure releases any held
guards and defers work (`guardAcquireFailures`). While guards are held,
authoritative records are re-read and must remain Resident/revision/tree
generation/source state consistent and refer to one common capture tree.
Capture uses Task D short shared `Octree::treeMutex` capture
(`captureInitialNodeSet` or path-based direct-child capture under one short
lock). Guards are released deterministically at end of capture scope, before
Task D validation/staging/commit or returning to pump. Immutable
`ProgressiveNodeSet` values do not retain pointers, locks or residency
requirements; page-out can proceed after guard release subject to Phase 5B gate
and protection counts. Lock order is `Octree::treeMutex -> manager metadata
mutex -> pager/memory/controller locks`; no manager metadata lock is held while
acquiring tree lock, no tree lock held across async work/callbacks, and
listener callbacks only enqueue values into a bounded mutex-protected queue.

## Lifecycle events and pump ordering

Coordinator registers as existing `ChunkLifecycleListener`; callbacks from
arbitrary pager threads enqueue compact `ChunkLifecycleEvent` values into a
bounded queue. Queue overflow sets a flag; next main pump clears queue and
performs authoritative state resync (comparison against current manager
records) so source invalidation is not silently lost. Main `pump` order:
optional bounded `manager.processCompletions` -> drain up to
`maxLifecycleEventsPerPump` events/overflow resync -> authoritative source
identity/state refresh + invalidation if needed -> auto re-register eligible
bindings (base root first; refinements only once fresh valid base matches active
source) -> retry active selected deferred work -> optional bounded Task C
`beginFrame` with supplied snapshot/budget -> residency mapping/page-in demand
-> protected capture -> Task D installFreshBase/stage/evaluateEligibility/commit
-> scheduler complete/cancel/resume. No blocking IO/decompression/full-tree scan
occurs in pump; manager maintenance/completion processing remains bounded and
caller/main-thread driven.

Page-out request marks source Unloading/unavailable for new capture and
invalidates staged/incompatible work while preserving current immutable
representation. PageOutCompleted invalidates detached source, retains retired
snapshots and requires fresh capture after future page-in. PageOutAborted
re-reads authoritative record; changed or restored state triggers fresh coherent
source identity/recovery (never assumes unchanged). PageInRequested keeps work
deferred/Loading; PageInCompleted re-reads restored Resident record, verifies
revision/generation/restored tree, invalidates old generation and recovers
fresh base; PageInFailed records typed diagnostics/bounded retry and preserves
parent. Unregistered rejects affected work and preserves current until fresh
source/base; unbind clears work/listener/tickets/leases and rejects late
callbacks via binding lifetime token.

## Exclusions and Task F handoff

No GPU progressive upload/publication, Vulkan descriptor/buffer/command changes,
renderer frame-slot publication/retirement changes, shaders, raymarch algorithm
changes, new parent fallback bits, new scheduler fairness/queue algorithms, new
residency manager/pager/disk format/protocol, automatic global paging/default
residency change, procedural synthesis, Task D versioning/fallback semantic
change, QEF/MC/Surface Nets, or `vkDeviceWaitIdle`/sync disk IO in pump.

Task F handoff: consume current immutable `ProgressiveNodeSet`, validated
`NodeSetDelta`, controller published version/retired snapshots, active
`ProgressiveSourceIdentity`/content epoch, coordinator/scheduler generation and
work identity, residency mapping availability/diagnostics, pump counters,
`ProgressiveTableBuilder` CPU output and fresh-base recovery state. Task F owns
incremental CPU-to-GPU progressive streaming/publication and must not duplicate
Task E residency/page-in/epoch coordination or Task D representation/versioning
semantics. No Task F implementation is present here.


## Verification and benchmark

The dedicated CPU suite (`tests/progressive_residency_integration_test.cpp`,
`tests/progressive_residency_test_support.hpp`,
`scripts/test_progressive_residency_integration.sh`) uses the real Phase 5B
store/pager/manager and actual Task C/D APIs across the A--H matrix
(residency mapping, page-in demand/coalescing/external tickets/retry/terminal
failures, reader protection and page-out blocking/release, deterministic source
identity and epoch invalidation, last-valid/retired snapshots and fresh-base
recovery, Task C generations/fairness/cancel, lifecycle queue overflow resync,
bind/unbind/rebind teardown and concurrent listener delivery). It records
**184 checks, 0 failures** in normal and ASan/UBSan builds (logs under
`logs/camera-prioritized-morton/task-e/`). TSan builds but its runtime is
unavailable in this container (`unexpected memory mapping`), documented in the
Task E report. The CPU benchmark
(`tests/progressive_residency_integration_bench.cpp`,
`scripts/bench_progressive_residency_integration.sh`) records mapping,
source-identity, event-queue and reader-guard micro medians plus resident-only,
mixed-paged-out, deferred-resumption, epoch-invalidation and failure-heavy
coordinator workloads (median/p95 and counters) under the same log directory;
measurements are host-dependent CPU orchestration timings, not GPU or runtime
frame-time claims.


## Task G consumer boundary
Task G preserves Task E source-identity/epoch invalidation and fresh-base recovery semantics and uses those Task E/F boundaries in the opt-in production progressive ray-marching validation driver; it adds no residency demand, paging or replacement scheduler. See `docs/specs/progressive_raymarch_integration.md`.
