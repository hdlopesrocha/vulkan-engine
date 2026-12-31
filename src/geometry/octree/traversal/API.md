# `src/geometry/octree/traversal/` API

Signature-level reference for Phase 6B Task B camera priority evaluation and Task C hierarchical work scheduling.
Include only the owning header needed; there is no umbrella header.

## Enums

### `CameraPriorityStatus` (`CameraPriorityStatus.hpp`)
```cpp
enum class CameraPriorityStatus : std::uint8_t {
    Ok = 0, NonFiniteCamera, InvalidBasis, NonOrthogonalBasis,
    InvalidViewport, UnsupportedProjectionType, IdentityProjection,
    InvalidProjection, UnsupportedProjection, AspectMismatch, InvalidFov,
    InvalidClipPlanes, DegenerateFrustum, InvalidFocalScale,
    InvalidLodTarget, NonFiniteBounds, InvertedBounds, InvalidDetail,
    InvalidLodScale, InvalidReadiness, InvalidLayerId, InvalidWorkId,
    InvalidSnapshot, InvalidMorton
};
inline constexpr const char* cameraPriorityStatusName(CameraPriorityStatus);
```

### `CameraProjectionType` (`CameraProjectionType.hpp`)
`enum class CameraProjectionType : std::uint8_t { Perspective = 0, Orthographic = 1 }`; `cameraProjectionTypeName()`.

### `FrustumClassification` (`FrustumClassification.hpp`)
`enum class FrustumClassification : std::uint8_t { Inside = 0, Intersecting = 1, Outside = 2 }`; numeric value is the visibility priority band (lower = higher priority). `frustumClassificationName()`.

### `CellReadiness` (`CellReadiness.hpp`)
`enum class CellReadiness : std::uint8_t { GpuPublished = 0, StagedForGpu = 1, CpuResident = 2, DiskPersisted = 3, Loading = 4, Unloading = 5, Unavailable = 6, CapPruned = 7 }`; numeric value is the readiness/work-class band (lower = preferred). `cellReadinessName()`. Values only; no manager/GPU dependency.

## Value inputs

### `CameraPrioritySnapshotParameters` (`CameraPrioritySnapshotParameters.hpp`)
Public fields: `std::uint64_t snapshotId = 0`; `glm::vec3 position`, `forward`, `up`, `right`; `CameraProjectionType projectionType = Perspective`; `glm::mat4 projection{1.0f}` (default identity rejected); `std::uint32_t viewportWidth = 0`, `viewportHeight = 0`; `double lodPixels = 8.0`.

### `CellPriorityInput` (`CellPriorityInput.hpp`)
Constants `kInvalidLayerId = UINT32_MAX`, `kInvalidWorkId = UINT64_MAX` (reserved invalid sentinels; 0 is valid).
Public fields: `glm::vec3 boundsMin`, `boundsMax`; `MortonCode morton = MortonCode::root()`; `std::uint32_t layerId = 0`; `std::uint64_t workId = 0`; `double currentEdgeLength = 1.0`, `desiredEdgeLength = 1.0`; `CellReadiness readiness = CpuResident`; `double lodTargetScale = 1.0`; `std::uint32_t fairnessAgeBucket = 0`.

## Classes

### `CameraPrioritySnapshot` (`CameraPrioritySnapshot.hpp/.cpp`)
Immutable validated/quantized camera value; default construction is invalid. No pointers/references to camera/runtime state.
- Constants: `kBasisUnitTolerance = 1e-4`, `kBasisOrthogonalityTolerance = 1e-4`, `kProjectionStructureTolerance = 1e-4`, `kAspectTolerance = 1e-3`, `kMinFovYDegrees = 5.0`, `kMaxFovYDegrees = 170.0`, `kIdentityTolerance = 1e-6`, `kPositionQuantization = 1e-4`, `kBasisQuantization = 1e-6`, `kScalarQuantization = 1e-6`, `kFovQuantization = 1e-5`, `kAspectQuantization = 1e-6`, `kFocalQuantization = 1e-4`, `kLodPixelsQuantization = 1e-4`, `kFrustumTolerance = 1e-5`, `kFrustumPlaneCount = 6`.
- `static glm::mat4 vulkanPerspectiveMatrix(double fovYDegrees, double aspect, double nearPlane, double farPlane, bool yFlip = true)` — canonical right-handed Vulkan zero-to-one perspective matrix matching actual app `glm::perspective` + optional Y flip.
- `static glm::mat4 vulkanOrthographicMatrix(double width, double height, double nearPlane, double farPlane, bool yFlip = true)` — centered right-handed zero-to-one orthographic helper.
- `static CameraPriorityStatus validate(const CameraPrioritySnapshotParameters& params)`.
- `static bool tryCreate(const CameraPrioritySnapshotParameters& params, CameraPrioritySnapshot& out, CameraPriorityStatus* status = nullptr)` — on failure `out` untouched and status specific.
- Getters: `valid()`, `snapshotId()`, `position()/forward()/up()/right()` (`const glm::dvec3&`), `projectionType()`, `projectionMatrix()` (`const glm::dmat4&`), `isYAxisFlipped()`, `verticalFovDegrees()`, `horizontalFovDegrees()`, `nearPlane()`, `farPlane()`, `orthographicWidth()`, `orthographicHeight()`, `viewportWidth()`, `viewportHeight()`, `aspectRatio()`, `lodPixels()`, `focalPixelsX()`, `focalPixelsY()`, `maxProjectedPixels()`, `frustumPlanes()` (`const std::array<glm::dvec4,6>&`; indices left,right,bottom,top,near,far; inward normalized world planes with `n.point+d >= 0` inside).
- Validation rejects non-finite camera/basis/projection, zero/out-of-tolerance basis length, non-orthogonal/left-handed basis, zero viewport, unsupported projection enum, identity/default projection, unsupported matrix structure/signs, projection/viewport aspect mismatch, FOV outside 5..170 degrees, invalid near/far (`near<=0`, `far<=near`), degenerate planes, invalid focal scales, non-positive/non-finite LOD target.

### `CellPriority` (`CellPriority.hpp/.cpp`)
Immutable result values with getters: `valid()`, `status()`, `snapshotId()`, `mortonCode()`, `layerId()`, `workId()`, `frustumClassification()`, `squaredAabbDistance()`, `minCameraDepth()`, `maxCameraDepth()`, `projectedPixelFootprint()`, `currentEdgeLength()`, `desiredEdgeLength()`, `lodTargetScale()`, `targetPixelSize()`, `detailDeficitRatio()`, `screenSpaceErrorPixels()`, `readiness()`, `visibilityBand()`, `detailDeficitBand()`, `distanceBand()`, `depthBand()`, `readinessBand()`, `fairnessAgeBucket()`.
- `static std::strong_ordering comparePriority(const CellPriority& a, const CellPriority& b)` — ascending order where `less` means **higher priority**; valid precedes invalid. Valid fields in order: visibilityBand, detailDeficitBand, squaredAabbDistance (double), minCameraDepth (double), readinessBand, fairnessAgeBucket (descending), canonical Morton ancestor-first, layerId, workId, snapshotId. Invalid fields ordered by status, snapshotId, canonical Morton, layerId, workId.
- `static bool higherPriority(const CellPriority& a, const CellPriority& b)`, `operator<`/`operator>` (`a < b` means a has higher priority), defaulted full-value `operator==`/`operator!=`.

### `CameraPriorityEvaluator` (`CameraPriorityEvaluator.hpp/.cpp`)
Pure evaluator owning a snapshot copy; no allocation/state in `evaluate`.
- Constants: `kDetailBandMax = 4095`, `kDetailRatioSaturation = 17.0`, `kDetailBandStep = 1/256`.
- `explicit CameraPriorityEvaluator(const CameraPrioritySnapshot& snapshot)`; `const CameraPrioritySnapshot& snapshot() const`.
- `CellPriority evaluate(const CellPriorityInput& input) const`.
- Static pure helpers: `exactSquaredAabbDistance(const glm::dvec3& cameraPosition, const glm::vec3& boundsMin, const glm::vec3& boundsMax)`, `depthInterval(snapshot, min, max, double& minDepth, double& maxDepth)`, `classifyAabb(snapshot, min, max)`, `projectedPixelFootprint(snapshot, min, max, double minCameraDepth)`. Helpers expect a valid snapshot and finite bounds; invalid snapshot returns safe zero/Outside defaults.

## Behavior summary
- Exact squared AABB distance uses per-axis closest point in double; zero when camera inside/on box.
- Camera-space depth is positive along `forward`; complete AABB interval is `dot(center-camera, forward) ± (|fx|hx+|fy|hy+|fz|hz)`; negative/crossing intervals remain valid/evaluated.
- Frustum classification uses normalized inward planes and AABB support radius: `maxDist < -kFrustumTolerance` => Outside; otherwise if any `minDist <= kFrustumTolerance` => Intersecting; else Inside. Touching is Intersecting; Outside is priority-only.
- Perspective projected pixel footprint projects all 8 corners in front of near and takes max bounding extent, capped at viewport diagonal `maxProjectedPixels`; camera inside/behind/crossing camera or near plane returns `maxProjectedPixels` (conservative). Orthographic footprint = projected world extents × focal pixels/unit, capped.
- `targetPixelSize = snapshot.lodPixels() * lodTargetScale`; `deficitRatio = max(1, footprint/targetPixelSize, currentEdge/desiredEdge)` capped at 17.0; `level = floor((ratio-1)/step)` clamped 4095; `detailDeficitBand = 4095 - level` (more deficit -> smaller/better band). `screenSpaceErrorPixels = max(0, footprint - targetPixelSize)`.
- Invalid cells produce deterministic invalid lowest-priority results with specific `CameraPriorityStatus`; no NaN/exception; `evaluate` never mutates external state. `InvalidMorton` is a reserved defensive status: Task A `MortonCode` construction guarantees a valid canonical key and Task B does not duplicate Morton encoding.


# Phase 6B Task C API — hierarchical work scheduling

All Task C types are value-only or PIMPL scheduler types under
`src/geometry/octree/traversal/`; include only the owning header. No Vulkan,
renderer, GPU, residency, thread or async dependency is introduced.

## Enums (`WorkClass.hpp`, `WorkState.hpp`, `SchedulerStatus.hpp`)

```cpp
enum class WorkClass : std::uint8_t {
    Root = 0, Node = 1, Refinement = 2, Auxiliary = 3
};
constexpr const char* workClassName(WorkClass);

enum class WorkState : std::uint8_t {
    Pending = 0, Ready = 1, Deferred = 2, Selected = 3,
    Completed = 4, Cancelled = 5, Invalid = 6
};
constexpr const char* workStateName(WorkState);

enum class SchedulerStatus : std::uint8_t {
    Ok = 0, DuplicateWork, UnknownWork, StaleGeneration, InvalidState,
    InvalidIdentity, InvalidParent, InvalidWorkClass, InvalidCost,
    InvalidArgument, InvalidConfiguration, InvalidSnapshot
};
constexpr const char* schedulerStatusName(SchedulerStatus);
```

`Deferred` is the effective reported state for a valid queued item that
survived at least one completed frame without selection; internally it remains
queued/eligible. `Selected` means dispatched and awaiting `completeWork()`,
`cancelWork()` or `resumeWork()`.

## Value types

### `WorkIdentity` (`WorkIdentity.hpp/.cpp`)
- Constants `kInvalidLayerId = UINT32_MAX`, `kInvalidWorkId = UINT64_MAX`.
- `WorkIdentity()` is invalid; `WorkIdentity(MortonCode, std::uint32_t layerId, std::uint64_t workId)`.
- Getters `mortonCode()`, `layerId()`, `workId()`, `valid()`.
- Deterministic ordering `compare()`/`operator<` etc: canonical Task A Morton
  ancestor-first, then layer ID, then work ID. Equality compares all three.

### `FairnessState` (`FairnessState.hpp`)
`std::uint32_t deferredFrames = 0`, `bucket = 0`, `serviceCount = 0`.

### `HysteresisState` (`HysteresisState.hpp`)
`bool retained = false`, `std::uint32_t remainingFrames = 0`.

### `WorkCandidateInput` (`WorkCandidateInput.hpp`)
Public fields: `CellPriorityInput cell`; `bool hasParent = false`;
`WorkIdentity parent`; `WorkClass workClass = WorkClass::Node`;
`std::uint32_t estimatedCostUnits = 1` (must be >0);
`bool expandable = false`. The caller's `cell.fairnessAgeBucket` is reset and
owned by the scheduler.

### `WorkItem` (`WorkItem.hpp`)
Immutable value snapshot: `identity()`, `hasParent()`, `parentIdentity()`
(`std::optional<WorkIdentity>`), `childCount()`, `state()`, `workClass()`,
`estimatedCostUnits()`, `cellInput()` (last Task B evaluation input including
the scheduler-fed fairness bucket), `priority()`, `hasEvaluatedPriority()`,
`fairnessState()`, `hysteresisState()`, `generation()`, `revision()`,
`expandable()`, `expansionRequested()`. Selected/cancelled/completed snapshots
retain the evaluated input; resume resets the pending input bucket to zero.

### `FrameBudget` (`FrameBudget.hpp`)
- `static constexpr std::uint64_t kUnlimited = UINT64_MAX`.
- Defaults (policy defaults, configurable): `priorityEvaluation=256`,
  `frontierExpansion=32`, `workSelection=16`, `dispatchUnits=256`.
- `constexpr FrameBudget(priorityEvaluation, frontierExpansion, workSelection, dispatchUnits)`;
  `static FrameBudget unlimited()`; `static FrameBudget zero()`.
- Getters `priorityEvaluation()`, `frontierExpansion()`, `workSelection()`,
  `dispatchUnits()` and `...Unlimited()` predicates; equality.
- Zero is a valid disabled/finite limit; `kUnlimited` is explicit unlimited.
  No wall-clock budget or implicit reset on resumption.

### `SchedulerConfig` (`SchedulerConfig.hpp/.cpp`)
Public fields and defaults:
`fairnessBucketPerDeferredFrame=1`, `fairnessBucketCap=1000000`,
`fairnessQuotaPeriodFrames=8` (0 disables cross-band quota),
`fairnessQuotaMinDeferredFrames=1`, `hysteresisRetentionFrames=2` (0 disables).
`SchedulerStatus validateSchedulerConfig(const SchedulerConfig&)` rejects
zero `fairnessBucketPerDeferredFrame` or `fairnessBucketCap`.

### `FrameScheduleResult` (`FrameScheduleResult.hpp`)
Getters: `status()`, `snapshotValid()`, `schedulerGeneration()`, `frameIndex()`,
`snapshotId()`, `initialBudget()`, `consumedBudget()`, `remainingBudget()`,
`candidatesExamined()`, `candidatesEvaluated()`, `frontierExpansions()`,
`selectedItemCount()`, `deferredItems()`, `invalidItems()`,
`priorityEvaluationExhausted()`, `frontierExpansionExhausted()`,
`workSelectionExhausted()`, `dispatchExhausted()`, `selected()`
(`const std::vector<WorkItem>&`), `expansionRequests()` (`const std::vector<WorkItem>&`).

Counter semantics: examined = evaluation source candidates examined
(pending-new, stale-epoch and fairness-refresh); evaluated = Task B
`evaluate()` calls; frontierExpansions = emitted expansion requests (parent
stays queued); selectedItemCount = `selected().size()`; deferredItems =
pending + valid queued work remaining after the frame; invalidItems = invalid
Task B evaluations during the frame. `remainingBudget` retains finite
`max(0, initial - consumed)` and `kUnlimited` for unlimited fields; consumed
always counts actual operations. Exhausted flags are true for reached finite
limits (including zero) or when the next valid dispatch cost exceeds the
remaining dispatch budget; unlimited never reports exhausted.

## `HierarchicalWorkScheduler` (`HierarchicalWorkScheduler.hpp/.cpp`)

Non-copyable/non-movable PIMPL scheduler.

```cpp
explicit HierarchicalWorkScheduler(const SchedulerConfig& config = {});
~HierarchicalWorkScheduler();

SchedulerStatus configStatus() const;
const SchedulerConfig& config() const;
std::uint64_t generation() const;   // starts at 1, increments on invalidation
std::uint64_t frameIndex() const;   // increments only on successful beginFrame

SchedulerStatus insertCandidate(const WorkCandidateInput& candidate,
                                std::uint64_t expectedGeneration = 0);
SchedulerStatus cancelWork(const WorkIdentity& identity,
                           std::uint64_t expectedGeneration = 0);
SchedulerStatus completeWork(const WorkIdentity& identity,
                             std::uint64_t expectedGeneration = 0);
SchedulerStatus resumeWork(const WorkIdentity& identity,
                           std::uint64_t expectedGeneration = 0);

FrameScheduleResult beginFrame(const CameraPrioritySnapshot& snapshot,
                               const FrameBudget& budget,
                               std::uint64_t expectedGeneration = 0);

std::optional<WorkItem> findWork(const WorkIdentity& identity) const;
std::vector<WorkIdentity> childrenOf(const WorkIdentity& identity) const;
std::size_t workCount() const;
std::size_t pendingCount() const;
std::size_t queuedValidCount() const;
std::uint64_t invalidWorkCount() const;
void clear();
void invalidateGeneration();
```

- `expectedGeneration == 0` means the current generation; any non-zero mismatch
  returns `StaleGeneration` before state lookup or mutation. `beginFrame`
  rejects invalid config (`InvalidConfiguration`) and invalid snapshot
  (`InvalidSnapshot`) with an empty result and no state changes. Validation
  order in `beginFrame`: stale generation, config, snapshot.
- `insertCandidate` rejects invalid identity sentinels (`InvalidIdentity`),
  unknown enum work classes (`InvalidWorkClass`), zero cost (`InvalidCost`),
  missing/wrong-layer/non-strict-ancestor/self parents (`InvalidParent`) and
  duplicate current-generation identities (`DuplicateWork`). Parent/child
  associations persist in `childrenOf()` and `childCount()`; parent work is not
  removed when children are inserted or selected.
- Lifecycle: `cancelWork` accepts Pending/Ready/Selected (Cancelled is
  idempotent; Completed/Invalid return `InvalidState`); `completeWork` only
  accepts Selected; `resumeWork` accepts Selected/Cancelled and re-registers as
  Pending for fresh Task B evaluation (no duplicate auto-dispatch).
- Frame stage order: priority evaluation → frontier expansion → selection and
  weighted dispatch. Evaluation alternates deterministically between stale-epoch
  refresh, pending-new evaluation and rolling fairness-bucket refresh within
  the evaluation budget. Expansion emits immutable current-epoch expandable
  requests once per item without removing the parent queue entry. Selection
  chooses fairness service quota first on due frames, then bounded sticky group
  hysteresis when active, otherwise the best current-epoch Task B queue item.
  Dispatch stops without skipping when the next candidate's cost exceeds the
  remaining dispatch budget. Invalid evaluations are stored `Invalid`, counted
  and never queued/dispatched. `Outside` cells remain valid/queued/resumable.
- `findWork` returns the current immutable value snapshot including effective
  `Deferred` state, lazy fairness deferred/bucket counters and effective
  hysteresis state. `clear()` removes work/queues/state while preserving
  generation/frame counters; `invalidateGeneration()` also increments
  generation and clears all active scheduling state.

See [`docs/specs/hierarchical_work_scheduling.md`](../../../../docs/specs/hierarchical_work_scheduling.md)
for budget/fairness/hysteresis policy details and the implementation report
`docs/camera_prioritized_morton_task_c_implementation.tex`.
