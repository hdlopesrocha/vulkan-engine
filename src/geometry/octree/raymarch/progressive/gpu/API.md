# `src/geometry/octree/raymarch/progressive/gpu/` API

Signature-level reference for Phase 6B Task F. CPU-only/Vulkan-free; include
the owning header only. The production Vulkan owner is documented separately
in [`src/render/passes/octree/API.md`](../../../../../../src/render/passes/octree/API.md).

## ABI and value types

### `ProgressiveGpuAbi` (`ProgressiveGpuAbi.hpp`)
- Constants: `kAbiVersion=1`, `kNodeBytes=96`, `kRootBytes=48`,
  `kNodeAlignment=16`, `kRootAlignment=16`.
- `static bool checkedBytes(size_t count, size_t recordBytes, size_t* outBytes)`
- `static bool validateTable(const OctreeRaymarchTable&, size_t maxNodes,
  size_t maxRoots, std::string* diagnostic=nullptr)`

### `ProgressiveGpuRepresentationState` / `ProgressiveGpuRepresentationMetadata`
State enum: `Empty, Uploading, UploadComplete, Published, Retired, Failed,
Cancelled`; `progressiveGpuRepresentationStateName`.
Metadata fields: `ProgressiveVersion version`, `ProgressiveSourceIdentity
sourceIdentity`, `uint64_t sceneBindingToken`, `publicationSequence`,
`tableHash`, `nodeCapacityBytes`, `rootCapacityBytes`, `lastGpuUseToken`,
`uint32_t abiVersion`, `nodeCount`, `rootCount`, `bool freshBase`, `incremental`,
`ProgressiveGpuRepresentationState state`; `initialized()`, `published()`.

### `ProgressiveGpuPlanFallbackReason` / `ProgressiveGpuUploadPlanBuilder`
Enum values: `None, InitialUpload, FreshBase, NoBaseRepresentation,
EmptyTarget, CapacityGrowth, NodeCountChanged, RootCountChanged,
StructuralChange, TooManyIncrementalRanges, ChangedByteFractionThreshold,
InvalidTarget`.
- `static ProgressiveGpuStreamingStatus build(const OctreeRaymarchTable*
  baseTable, const ProgressiveGpuRepresentationMetadata* baseMetadata,
  const OctreeRaymarchTable& targetTable, const ProgressiveVersion&
  targetVersion, const ProgressiveSourceIdentity& targetSourceIdentity,
  const ProgressiveGpuStreamingConfig&, bool freshBase,
  ProgressiveGpuUploadPlan& out, std::string* diagnostic=nullptr)`
- `static bool validatePlan(const ProgressiveGpuUploadPlan&,
  std::string* diagnostic=nullptr)`

### Upload plan/operations/batches
- `ProgressiveGpuUploadOperationKind`: `NodeFull, NodeRange, RootFull,
  RootRange`; `progressiveGpuUploadOperationKindName`.
- `ProgressiveGpuUploadOperation`: `kind`, `index`, `offset`, `size`,
  `requiredAlignment`, `targetVersion`, `targetSourceIdentity`,
  `shared_ptr<const vector<uint8_t>> data`; `isNode()`, `isRoot()`,
  `validData()`.
- `ProgressiveGpuUploadPlan`: target version/source, ABI, target/base node/root
  counts and byte sizes, `changedBytes`, `avoidedBytes`, `nodeRangeCount`,
  `rootRangeCount`, `fullReplacement`, `noOp`, `fallbackReason`, `operations`,
  `diagnostic`; `totalTargetBytes()`, `totalBaseBytes()`, `hasOperations()`.
- `ProgressiveGpuUploadBatch`: `id`, `targetVersion`, `targetSourceIdentity`,
  `operations`, `bytes`, `completionToken`, `submitted`.
- `ProgressiveGpuFrameSlot`: `slot`, `bound`, `publicationSequence`,
  `useToken`, `version`.
- `ProgressiveGpuRetiredRepresentation`: `metadata`, `remainingFrameUses`,
  `retiredSequence`.

### `ProgressiveGpuStreamingConfig` (`ProgressiveGpuStreamingConfig.hpp`)
Fields/defaults: `maxNodes=7340032`, `maxRoots=32`,
`maxUploadOpsPerPump=512`, `maxUploadBytesPerPump=768 MiB`,
`maxOutstandingBatches=8`, `maxStagingBytes=1024 MiB`,
`maxStagingBlocks=4096`, `maxUnpublishedRepresentations=2`,
`maxRetiredRepresentations=8`, `fullReplacementByteFraction=0.75`,
`maxIncrementalRanges=256`, `coalesceGapBytes=4096`.

### `ProgressiveGpuStreamingStatus` / `ProgressiveGpuStreamingResult`
Status enum: `Ok, NoOp, InvalidArgument, InvalidSource, StaleSource,
FreshBaseRequired, InvalidNodeSet, TableBuildFailed, InvalidPlan, BudgetBlocked,
StagingCapExceeded, UploadTooLarge, PendingLimitReached, UnknownBatch,
UploadFailed, RetiredCapReached, InvalidState`;
`progressiveGpuStreamingStatusName`.
Result fields: `status`, `operationsPlanned`, `operationsSubmitted`,
`batchesSubmitted`, `batchesCompleted`, `uploadBytesSubmitted`,
`stagingBytesUsed`, `deferredByBudget`, `deferredByOutstandingCap`,
`supersededPending`, `cancelledPending`, `failureCount`, `publications`,
`noOpPublications`, `retiredCreated`, `retiredFinalized`,
`publicationsDeferredByRetiredCap`, `sourceInvalidations`,
`activeFrameUses`, `planChangedBytes`, `planAvoidedBytes`,
`publicationSequence`, `submittedBatchIds`.

### `ProgressiveGpuTableMirror` (`ProgressiveGpuTableMirror.hpp`)
- `void clear()`, `bool initialized() const`
- `bool initialize(const OctreeRaymarchTable* baseTable,
  const ProgressiveGpuUploadPlan&, const OctreeRaymarchTable& targetTable,
  std::string* diagnostic=nullptr)`
- `bool applyOperations(const std::vector<ProgressiveGpuUploadOperation>&,
  std::string* diagnostic=nullptr)` — transactional; failure preserves bytes.
- `bool exactMatches(const OctreeRaymarchTable&) const`
- `bool semanticMatches(const OctreeRaymarchTable&) const`
- `nodeCount()`, `rootCount()`, `const OctreeRaymarchTable& table() const`.

## `ProgressiveGpuStreamingCoordinator`

Vulkan-free coordinator; non-copyable by design (header currently default
copy/move disabled? see header; use one instance per renderer/scene binding).
- `explicit ProgressiveGpuStreamingCoordinator(ProgressiveGpuStreamingConfig
  config = {})`
- `const ProgressiveGpuStreamingConfig& config() const`
- `ProgressiveGpuStreamingStatus submitNodeSet(const ProgressiveNodeSet&,
  const ProgressiveSourceIdentity& authoritativeSource,
  uint64_t sceneBindingToken, bool freshBase,
  ProgressiveGpuStreamingResult* result=nullptr)`
- `progressive pump(...)`, `completeUpload(batchId, success,
  completionToken, result)`, `publishReady(result)`, `bindFrameSlot(slot,
  useToken, result)`, `completeFrameUse(useToken, result)`,
  `releaseFrameSlot(slot, result)`, `cancelPending(result)`,
  `invalidateSource(sceneBindingToken, contentEpoch, result)`, `reset()`.
- State getters: `hasPublished`, `publishedMetadata`, `publishedTable`,
  `hasPending`, `pendingReadyToPublish`, `pendingPlan`, `pendingTargetTable`,
  `pendingMetadata`, `outstandingBatchCount`, `retiredRepresentationCount`,
  `retiredRepresentations`, `activeFrameUseCount`, `boundFrameSlotCount`,
  `stagingBytesUsed`, `stagingBlockCount`, `freshBaseRequired`,
  `publicationSequence`, `lastBindingToken`, `lastDiagnostic`.
