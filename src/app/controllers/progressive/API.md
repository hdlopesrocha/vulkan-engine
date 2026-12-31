# `src/app/controllers/progressive/` API

Signature-level reference for Phase 6B Task E. Include only owning headers;
no umbrella header. CPU-only; no Vulkan/GPU types.

## Mapping and source identity values

### `ProgressiveResidencyAvailability` (`ProgressiveResidencyAvailability.hpp`)
Enum: `ResidentExact`, `PageInRequested`, `PageInLoading`, `Unloading`,
`PagedOutExact`, `FailedRetryable`, `MissingRecord`, `MissingPersisted`,
`CorruptPersisted`, `StaleRevision`, `UnsupportedRepresentation`, `InvalidRecord`;
`progressiveResidencyAvailabilityName()`.

### `ProgressiveGeometryEvidence` (`ProgressiveGeometryEvidence.hpp`)
Enum: `Unknown`, `Empty`, `Solid`, `Surface`; name helper.

### `ProgressiveResidencyMapping` (`ProgressiveResidencyMapping.hpp`)
Fields: `key`, `availability`, `readiness` (`RefinementReadiness`), `residency`,
`representation`, `currentRevision`, `persistedRevision`, `canRequestPageIn`,
`residentExact`, `hasPersistedExact`, `pendingDetach`, `loadInFlight`,
`diagnostic`.

### `ProgressiveResidencyMapper` (`ProgressiveResidencyMapper.hpp/.cpp`)
- `static ProgressiveResidencyMapping map(key, const ChunkResidencyRecord*,
  expectedRevision=0, evidence=Unknown)`.
- `static ProgressiveResidencyMapping mapFromManager(
  const ChunkResidencyManager&, key, expectedRevision=0, evidence=Unknown)`.
Missing/loading/unloading/paged-out/corrupt/stale/unsupported never map to
`ExactNonSurfaceEmpty/Solid`; `KnownUnavailableSurface` only with authoritative
Surface evidence; exact Empty/Solid only resident authoritative evidence;
transient failed loads map `FailedRetryable`; missing/corrupt persisted file map
`MissingPersisted`/`CorruptPersisted`.

### Source identity values/provider
`ProgressiveSourceComponent { ChunkKey key; uint64_t treeGeneration; uint64_t
revision; }`; `ProgressiveSourceIdentityRequest { sceneBindingToken,
contentEpoch, sourceSnapshotId, vector<ProgressiveSourceComponent> components; }`;
`ProgressiveSourceIdentityComponents { sceneBindingToken, contentEpoch,
sourceSnapshotId, sorted components; }`; `ProgressiveSourceIdentityResult { ok,
identity, components, error; }`.
`ProgressiveSourceIdentityProvider::build(request)` sorts components by
`ChunkKey`, rejects duplicates/zero scene token, preserves common exact
`treeGeneration` (required by Task D capture checks) and deterministically
aggregates scene/layer/key/tree/revision/snapshot identity into
`ProgressiveSourceIdentity` while returning exact components for full
verification.

## Coordinator values

### `ProgressiveResidencyWorkRequest` (`ProgressiveResidencyWorkRequest.hpp`)
Fields: `workIdentity`, `parentIdentity`, `requiredChunks`, `parentPath`,
`rendererKind`, `baseCapture`.

### `ProgressiveResidencyCoordinatorConfig` (`...Config.hpp`)
Fields/defaults: `maxLifecycleQueueEvents=256`,
`maxLifecycleEventsPerPump=64`, `maxCompletionsPerPump=16`,
`maxPageInRequestsPerPump=2`, `maxPendingPageInTickets=32`,
`maxPendingWorkBindings=4096`, `maxSourceCapturesPerPump=2`,
`maxLoadRetryAttempts=2`,
`pageInPriority=ChunkPriority::Normal`, `pollManagerCompletions=true`,
`SchedulerConfig schedulerConfig`.

### `ProgressiveResidencyWorkPhase` / `ProgressiveResidencyWorkDiagnostic`
Phases: `Registered, Scheduled, AwaitingPageIn, DeferredBudget,
DeferredCapture, Capturing, Captured, Completed, Cancelled, TerminalFailed`.
Diagnostic fields: `phase`, `availability`, `readiness`, `progressiveStatus`,
`chunkError`, `retryCount`, `ownedTicket`, `schedulerSelected`,
`representationDone`, `blockingChunk`, `message`.

### `ProgressiveResidencyPumpResult` (`...Result.hpp`)
Counters: `bound`, `schedulerStatus`, lifecycle processed/dropped/relevant,
overflow resyncs, source invalidations, scheduler generation invalidations,
fresh bases installed, source capture attempts/successes/failures, guard acquire
failures, page-in requests issued/coalesced/deferred budget/cap, tickets
cancelled, load failures observed, stale completions rejected, work
registered/completed/deferred/rejected, staging attempts, representation
commits, scheduler selected/expansion counts, active selected pending, owned
pending tickets, pending work bindings, scheduler generation, source content
epoch, progressive version, `pageInRequestedKeys`.

## `ProgressiveResidencyCoordinator`

Implements `ChunkLifecycleListener`. Non-copyable/non-movable.
- `ProgressiveResidencyCoordinator(ChunkResidencyManager&, uint64_t
  sceneBindingToken, ContentEpochProvider = {}, Config = {})`;
  destructor calls `unbind()`.
- `ProgressiveStatus bind()` / `void unbind()`; `bool bound() const`.
  `bind` registers listener and increments scene binding token; `unbind`
  removes listener first, cancels coordinator-owned page-in tickets only,
  clears bindings/events/work, invalidates scheduler generation and resets
  coordinator-owned Task D controller state.
- `ProgressiveResidencyPumpResult pump(
  const CameraPrioritySnapshot* snapshot = nullptr,
  const FrameBudget* budget = nullptr)` — bounded deterministic main-thread
  pump: manager completion polling (if configured), bounded lifecycle queue
  drain/overflow authoritative resync, source identity/epoch refresh and
  invalidation, Task C work re-registration, active selected work retry,
  optional `scheduler.beginFrame`, selected/expansion work residency mapping,
  bounded page-in demand (`requestPageIn`, coalescing/ownership/budget/cap),
  reader-guard protected capture, source revalidation, Task D fresh-base or
  stage/evaluate/commit, Task C completion/cancel/resume.
- `SchedulerStatus registerWork(const WorkCandidateInput&,
  const ProgressiveResidencyWorkRequest&, expectedSchedulerGeneration=0)`.
  Rejects duplicate work identity (`DuplicateWork`), stale generation
  (`StaleGeneration`), duplicate/empty chunk keys (`InvalidArgument`) and
  binding capacity exhaustion (`InvalidState` once `bindingCount()` reaches
  `maxPendingWorkBindings`, bounding work retained across generations).
- `SchedulerStatus completeWork/cancelWork/resumeWork(identity,
  expectedSchedulerGeneration=0)`.
- Getters: `activeSourceIdentity()`, `activeSourceComponents()`,
  `scheduler()` (const/nonconst), `progressiveController()` (const/nonconst),
  `config()`, `workDiagnostic(identity)`, `bindingCount()`,
  `ownedTicketCount()`, `activeSelectedCount()`, `lastDiagnostic()`.
- `void onChunkLifecycleEvent(const ChunkLifecycleEvent&) override` — bounded
  thread-safe enqueue only; overflow sets authoritative resync flag; ignored
  after unbind.
