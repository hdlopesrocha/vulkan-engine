# Hierarchical work scheduling contract (Phase 6B Task C)

Status: **Task C implemented** (CPU-only, Vulkan-free). Phase 6B Task D
(progressive LOD refinement/publication and parent-to-child representation
transition) and later GPU/runtime streaming tasks remain separate. This module
implements deterministic hierarchical work queues, frontier registration,
independent frame budgets, fairness accumulation/service quotas, bounded
scheduling hysteresis, resumption/generation lifecycle and tests/benchmarks. It
does not duplicate Task B geometry, modify Task B comparator semantics or
implement Task D representation/visibility transitions.

Architecture contract:
`docs/camera_prioritized_morton_progressive_sdf_rendering_architecture.tex`.
Task B contract: `docs/specs/camera_priority_evaluation.md`.
Task C implementation report:
`docs/camera_prioritized_morton_task_c_implementation.tex`.

## Ownership boundary

Task A owns canonical `MortonCode` spatial identity and ancestor-first ordering.
Task B owns immutable camera snapshots, exact AABB distance/depth, conservative
frustum classification, projected footprint/LOD detail deficit, readiness
values, priority bands and `CellPriority::comparePriority`/`operator<`.
Task C owns only scheduling policy:

- value work identity = `(canonical Morton, layer ID, work ID)`;
- hierarchical parent/child scheduling association (same layer, strict Morton
  ancestor) and optional expansion requests;
- per-epoch visibility/detail-deficit band queues ordered by the unchanged
  Task B comparator;
- deterministic per-frame budgets, fairness accumulation/service and bounded
  hysteresis;
- work lifecycle, resumption and generation invalidation.

Task C never computes AABB distance/depth/frustum/footprint/readiness-priority/
LOD math; it calls `CameraPriorityEvaluator::evaluate` on a copy of the stored
value input with scheduler-fed `fairnessAgeBucket`. No `OctreeNode*`,
allocator address, insertion order, random value or wall-clock timestamp is
part of identity, priority or scheduling order.

## Value types and scheduling identity

- `WorkIdentity`: default construction is invalid (`kInvalidLayerId`,
  `kInvalidWorkId`). Ordering is canonical Task A Morton ancestor-first, then
  layer ID, then work ID.
- `WorkCandidateInput`: stores `CellPriorityInput`, optional parent identity,
  `WorkClass`, positive `estimatedCostUnits` and `expandable`. The caller's
  `cell.fairnessAgeBucket` is reset to zero at registration; Task C owns it
  thereafter.
- `WorkItem`: immutable value snapshot returned in selections, expansion
  requests and `findWork()`. Carries identity, optional parent, child count,
  effective state, class, cost, evaluated fairness-adjusted cell input, Task B
  `CellPriority`, fairness/hysteresis state, generation, revision and
  expansion flags.
- `WorkState`: internal `Pending` / `Ready` / `Selected` / `Completed` /
  `Cancelled` / `Invalid`; `Deferred` is the effective reported state of a
  valid queued item that survived a completed frame without selection.

## Hierarchical frontier and lifecycle

`insertCandidate` validates identity sentinels, work class enum, non-zero cost
and optional parent (parent must exist in the current generation, match layer,
and be a strict Morton ancestor). Duplicate current-generation identities
return `DuplicateWork`. Child relationships are retained in `childrenOf()` and
`childCount()`. Scheduling a child never removes the parent; completion or
cancellation of a parent never silently deletes children. Lazy frontier
expansion marks `expandable` valid evaluated entries; the expansion stage
emits each item once as an immutable `WorkItem` request
(`expansionRequested=true`) while the parent remains queued/eligible unless
cancelled/completed/invalidated. The caller may insert deferred children later.
No Task D representation publication or rendering visibility transition occurs.

Lifecycle operations (`expectedGeneration == 0` means current generation; any
non-zero mismatch returns `StaleGeneration` with no state change):

- `cancelWork`: Pending/Ready/Selected -> Cancelled (Cancelled idempotent;
  Completed/Invalid -> `InvalidState`); removes queue/expansion eligibility and
  clears sticky hysteresis if this was the sticky identity.
- `completeWork`: Selected -> Completed; otherwise `InvalidState`; removes
  expansion eligibility and clears sticky hysteresis if sticky identity.
- `resumeWork`: Selected/Cancelled -> Pending with fairness deferred/bucket
  reset (service count preserved), expansion eligibility reset and cell input
  fairness bucket zeroed; next evaluation re-evaluates through Task B. A
  Selected item is never re-dispatched automatically.
- `clear()` removes work/queues/fairness/hysteresis state while preserving
  generation and frame counters. `invalidateGeneration()` does the same and
  increments generation (starts at 1); old generation tokens are rejected.

## Hierarchical priority queues

Storage is incremental, not a global per-frame sort:

- entries are keyed by `WorkIdentity` in a deterministic ordered map;
- each evaluation epoch (caller snapshot ID) has nested ordered maps
  `visibilityBand -> detailDeficitBand -> set<QueueNode>`, where `QueueNode`
  order is Task B `CellPriority::comparePriority` with `WorkIdentity` as the
  final deterministic identity tie. The highest-priority current-epoch item is
  discovered from map/set begins without scanning other entries;
- a `FairnessIndex` set orders queued entries by `(queuedStartFrame ascending,
  Task B priority, WorkIdentity)`; deferred age is represented by the static
  start frame, so the index does not need re-sorting as frames advance;
- current-epoch queued identities are kept in an ordered set with a rolling
  cursor for bounded fairness-bucket refresh; per-epoch expansion sets are
  ordered by Task B priority;
- pending-new identities are kept in a sorted set; stale epochs remain in
  their old queues until refreshed, and only current-epoch queues are
  selectable.

When `snapshot.snapshotId()` changes, a new evaluation epoch starts and old
queued entries become stale. Selection considers only the current epoch, so
stale entries cannot dispatch under an incompatible snapshot. Evaluation
alternates deterministically among stale-epoch refresh, pending-new evaluation
and rolling fairness-bucket refresh within the evaluation budget; refreshed
entries move to the current epoch queue. Task B comparator semantics (ascending
less = higher priority, valid before invalid, visibility/detail/exact
distance/depth/readiness/fairness-bucket-descending/Morton/layer/work/snapshot
tie-breakers) are never changed.

`FrustumClassification::Outside` is valid priority information only; outside
cells are queued, deferred and selectable/resumable, never auto-discarded.
Invalid Task B results are stored in state `Invalid` with diagnostics, counted
in `invalidItems`/`invalidWorkCount`, removed from queue/expansion eligibility
and never dispatched (including under fairness/hysteresis).

## Frame budgets

`FrameBudget` has four independent integer limits: `priorityEvaluation`,
`frontierExpansion`, `workSelection` and `dispatchUnits`. Defaults are policy
defaults `(256, 32, 16, 256)`; `kUnlimited = UINT64_MAX` is explicit unlimited,
zero is a valid finite disabled limit, and no wall-clock time or machine-speed
metric is used. Each frame stage runs only within its own budget:

1. **Priority evaluation**: each Task B `evaluate()` consumes one priority
   evaluation unit. Sources are stale refresh, pending-new and fairness refresh,
   rotated deterministically.
2. **Frontier expansion**: each emitted expansion request consumes one
   expansion unit; parent remains queued.
3. **Selection and dispatch**: each selected item consumes one selection unit
   and `estimatedCostUnits` dispatch units. If the next valid candidate's cost
   exceeds remaining dispatch units, selection stops (`dispatchExhausted`,
   blocked-by-cost) rather than skipping to a cheaper lower-priority item.

A finite stage reports its exhausted flag when consumed reaches its limit
(including zero limit); unlimited never reports exhausted. `remainingBudget` is
`max(0, initial-consumed)` for finite fields and `kUnlimited` for unlimited
fields; `consumedBudget` records actual operations even for unlimited fields.
Counters in `FrameScheduleResult`:

- `candidatesExamined`: evaluation source candidates examined (pending-new,
  stale and fairness refresh).
- `candidatesEvaluated`: Task B `evaluate()` calls.
- `frontierExpansions`: expansion requests emitted.
- `selectedItems`: `selected().size()`.
- `deferredItems`: pending-new + valid queued work remaining after the frame
  (including stale valid queued work not yet refreshed).
- `invalidItems`: invalid Task B evaluations during this frame.

No hidden unlimited loop exists: finite budgets bound each stage; unlimited is
explicit and still terminates over finite entries/queues. Budgets reset only
when a new `beginFrame` call supplies its budget; resumption across frames is
incremental and carries queued/pending state.

`beginFrame` validation order: stale expected generation, invalid config,
invalid snapshot. Any rejected frame returns an empty result with the diagnostic
status, no frame-index increment and no scheduler state change. Successful
frames increment `frameIndex` once (including zero-budget frames, advancing
deterministic fairness time).

## Fairness accumulation and starvation prevention

Task B exposes only `CellPriorityInput::fairnessAgeBucket` as input and
`CellPriority::fairnessAgeBucket()` in the comparator (larger bucket ranks
higher only as a tie-break after geometry/readiness fields). Task C owns the
deterministic state:

- `bucket = min(cap, deferredFrames * fairnessBucketPerDeferredFrame)` with
  overflow-safe integer arithmetic; `deferredFrames` is computed lazily from
  frame progression (`lastCompletedFrame - queuedStartFrame + 1`) while queued
  and saturated to `uint32`.
- Before every Task B evaluation, the copy of `CellPriorityInput` receives the
  computed bucket. Pending/resumed work uses bucket zero; queued refresh uses
  accumulated deferred frames. Refresh is bounded by the priority-evaluation
  budget; fairness service quota uses lazy deferred frames directly, so
  starvation prevention does not depend on every queued item being refreshed
  every frame.
- On selection, fairness `deferredFrames` and `bucket` reset to zero and
  `serviceCount` saturates/increments; `serviceCount` is preserved across
  cancel/complete/resume.
- Cross-band starvation prevention: when `fairnessQuotaPeriodFrames > 0` and
  `frameIndex % period == 0`, one pending fairness service opportunity is
  requested. Selection tries the oldest deferred current-epoch valid queued
  item (via the fairness index) whose deferred frames reach
  `fairnessQuotaMinDeferredFrames` before normal Task B/hysteresis selection.
  This can select a lower visibility/detail band item over sustained
  higher-priority arrivals without altering the Task B comparator. If no
  eligible starved item exists, the pending flag resets. Invalid work is never
  in the index/queue and cannot become executable via fairness. With
  `period == 0` the quota is disabled, while bucket accumulation and refresh
  still occur.

## Scheduling hysteresis

Hysteresis is a scheduling-policy preference, never a Task B priority change.
The sticky group is the `(visibilityBand, detailDeficitBand)` pair of the
normal (non-fairness) selection that activated it; `hysteresisRetentionFrames`
(R, default 2, 0 disables) is bounded and explicitly configured.

- After a normal selection at frame `f`, the sticky group/identity is activated
  for follow-up frames `f+1 .. f+R` (`untilFrame = f+R`). Repeated service in
  active frames updates the sticky identity to the selected item in the group
  but never extends `untilFrame`.
- During active retention frames, selection prefers the sticky identity if it
  is still valid/queued in the current epoch and sticky group; otherwise it
  selects the best Task B priority item in the sticky group. This can prefer a
  sticky-group item over a higher-priority item outside the group only for the
  bounded retention frames; after expiry normal Task B selection resumes.
- Fairness quota takes precedence over hysteresis when due, and a fairness
  selection does not alter sticky state. Snapshot/epoch change, generation
  invalidation, expiry, empty sticky group, cancellation/completion of the
  sticky identity, or invalidation of that identity clear hysteresis.
- Effective `HysteresisState::retained` is reported for the sticky identity
  while active; `remainingFrames` is R on activation and counts the active
  follow-up frames remaining including the current active frame.

## Determinism and complexity

All container iteration/order uses explicit keys/comparators; no hash-map
iteration, pointer ordering, random IDs, timestamps or insertion-order
tie-breakers enter scheduling. Identical initial state, candidates, snapshot
sequence, budget/config and lifecycle calls produce identical selected
sequences, accounting, fairness/hysteresis state and queue contents, including
under insertion order permutations.

Data structures use ordered maps/sets (`std::map`/`std::set`) and nested band
queues; no global per-frame sort occurs. Registration/evaluation/queue
insertion/removal and selection lookup are `O(log n)` per item (plus
`O(1)` band/epoch begin lookup). Evaluation work per frame is bounded by the
evaluation budget; selection by selection/dispatch budgets. Fairness refresh is
bounded by evaluation budget with a rolling cursor; fairness quota selection
scans the fairness index only on due frames to find an eligible current-epoch
entry. Expansion emission is bounded by expansion budget. Memory is per-entry
value state plus ordered-node overhead; no raw octree pointers are retained.

## Tests and benchmark

- `scripts/test_hierarchical_work_queue.sh` →
  `tests/hierarchical_work_queue_test.cpp`: 3,670 checks, 0 failures, normal and
  `WORK_QUEUE_SANITIZE=1` ASan/UBSan. Covers hierarchical frontier/root/child/
  multi-level/duplicate/parent validation/lifecycle; Task B priority integration
  (inside/intersecting/outside, detail/readiness/tie-break/direct comparator,
  fairness bucket feeding, invalid, snapshot epoch refresh); independent
  budgets/zero/exact/weighted/cost blocking/overflow/unlimited/deferred; fairness
  accumulation/saturation/reset/quota/no-quota/invalid; hysteresis activation/
  group retention/expiry/snapshot/cancel/empty-group/fairness precedence/disabled;
  resumption/generation rejection/clear/invalid config/snapshot; determinism
  and insertion permutations; 512-cell bounded stress.
- `scripts/bench_hierarchical_work_queue.sh` →
  `tests/hierarchical_work_queue_bench.cpp`: deterministic sizes 64–65,536,
  median wall-clock timings for registration, direct Task B evaluation,
  scheduled evaluation+queue insertion, hierarchical extraction, benchmark-only
  full global-sort reference, expansion, full/bounded frame, fairness refresh,
  hysteresis enabled/disabled selection, resumption and approximate allocator
  heap overhead. Raw results under `logs/camera-prioritized-morton/task-c/`.
  The reference is benchmark-only, never production scheduling code.

## Exclusions and Task D handoff

Excluded from Task C: progressive LOD refinement/publication, parent-to-child
rendering visibility transitions, GPU/Vulkan/shader/renderer/ray-march
integration, camera-relative Morton/Hilbert, `OctreeNode`/serialization/
allocator/`ChunkKey` changes, disk paging/residency manager/Phase 5B/epoch
integration, worker threads/async loading and runtime enablement by default.

Task D consumes this scheduler's immutable `WorkItem` values/selections and
`expansionRequests()` to decide progressive refinement and safe parent/child
representation transitions; it owns child candidate generation/insertion and
last-valid-representation guarantees. Task D must not modify Task B priority
semantics or Task C's deterministic ordering contract. Task C intentionally
does not publish or hide representations or remove parents when children are
selected.
