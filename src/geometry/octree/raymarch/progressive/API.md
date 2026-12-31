# `src/geometry/octree/raymarch/progressive/` API

Signature-level reference for Phase 6B Task D. Include only the owning header;
there is no umbrella header. All values are CPU-only; no Vulkan/GPU/renderer/
residency/thread/async types appear.

Task F downstream GPU streaming planner/mirror/coordinator public API lives in
[`gpu/API.md`](gpu/API.md); it consumes these Task D value contracts without
changing Task D semantics.

## Status/readiness/identity values

### `ProgressiveStatus` (`ProgressiveStatus.hpp`)
`enum class ProgressiveStatus : std::uint8_t { Ok, InvalidArgument,
InvalidSourceIdentity, InvalidRecord, NonFiniteRecord, InvalidBounds, InvalidRoot,
DuplicateRoot, MissingRoot, RootNotSurface, DuplicateNode, MissingNode,
InvalidIdentity, InvalidParent, InvalidChildGroup, IncompleteChildGroup,
UnknownChildClassification, StaleChildSource, InvalidChildData, InvalidChildSlot,
DuplicateChildSlot, InvalidChildMorton, InvalidChildBounds, NonDyadicChildBounds,
MissingChildRecord, UnexpectedChildRecord, UnreachableNode,
DuplicateChildReference, ParentAlreadyExpanded, ParentNotExpandable,
InvalidDelta, StaleBaseVersion, StaleSource, SourceMismatch, NodeCapExceeded,
RootCapExceeded, NoCurrentRepresentation, NoStagedCandidate, NotEligible,
InvalidState, TableBuildFailed }`; `progressiveStatusName(status)`.

### `ProgressiveDiagnostic` (`ProgressiveDiagnostic.hpp`)
`status`, `identity` (`WorkIdentity`), `slot` (`int32_t`), `ok()`, `clear()`.

### `RefinementReadiness` (`RefinementReadiness.hpp`)
`enum class RefinementReadiness : std::uint8_t { ExactSurface,
ExactNonSurfaceEmpty, ExactNonSurfaceSolid, KnownUnavailableSurface, Loading,
Unknown, StaleSource, InvalidData }`; names and inline predicates
`isExactChildReadiness`, `isCompleteChildClassification`,
`isFallbackReadiness`, `isDeferredReadiness`, `isInvalidReadiness`.

### `ProgressiveSourceIdentity` (`ProgressiveSourceIdentity.hpp`)
Value fields `contentEpoch`, `treeGeneration`, `sourceRevision`,
`sourceSnapshotId` (all `uint64_t`), equality/inequality.

### `ProgressiveVersion` (`ProgressiveVersion.hpp`)
Value fields `primary`, `secondary` (`uint64_t`), equality, `isZero()`,
lexicographic comparison.

## Records/nodes/groups

### `ProgressiveNodeRecord` (`ProgressiveNodeRecord.hpp/.cpp`)
Public fields: `cubeMin` (`glm::vec3`), `cubeSize` (`float`), `sdf`
(`std::array<float,8>`), `brushIndex`, `textureType` (`int32_t`), `hsv`
(`glm::vec3`), `uvData` (`glm::vec2`), `lod`, `chunkLod` (`uint8_t`),
`inverseLipschitz` (`float`), `resolvedMaterialIndex` (`int32_t`),
`payloadDerived`, `sourceChunk`, `sourceLeaf` (`bool`), `sourceType`
(`SpaceType`, must be `Surface` for stored records).
- `ProgressiveStatus validate(ProgressiveDiagnostic* = nullptr) const` — finite
  cube/material/UV/Lipschitz, `cubeSize > 0`, source type Surface; rejects NaN
  and `-INF`; preserves documented `+INF` (`RM_INF`) SDF-corner missing sentinel.
- Defaulted equality.

### `ProgressiveNode` (`ProgressiveNode.hpp`)
`WorkIdentity identity; ProgressiveNodeRecord record;` equality.

### `ProgressiveChildExpansion` (`ProgressiveChildExpansion.hpp`)
`ProgressiveChildGroup group; std::vector<ProgressiveNode>
directChildRecords;` — value-only input for deterministic batched Task D
expansion. Each group identifies its own canonical parent; records carry the
exact immutable child values captured for that parent.

### `ProgressiveLayerRoot` (`ProgressiveLayerRoot.hpp`)
`WorkIdentity identity; std::int32_t layerId; std::uint32_t rendererKind;`
(0 solid, 1 water); equality.

### `ProgressiveChildGroup` (`ProgressiveChildGroup.hpp/.cpp`)
Fields `parent` (`WorkIdentity`), `expanded` (`bool`), `slotReadiness[8]`,
`slotChild[8]` (`std::optional<WorkIdentity>`).
Methods `complete()`, `surfaceChildMask()`, `fallbackMask()`, `prunedMask()`,
`childTypeCodes()` (2-bit shader codes: Empty 0, Surface 1, Solid 2),
`validateStructure(diagnostic*)`; equality.

### `ParentFallbackDisposition` / `ParentFallbackPolicy`
`enum class ParentFallbackDisposition : std::uint8_t { StoreExactSurfaceChild,
EncodeExactEmptyChild, EncodeExactSolidChild,
ParentFieldFallbackProgressiveUnavailable, ParentFieldFallbackNodeCapPruned,
DeferLoading, DeferUnknown, RejectStale, RejectInvalid }`.
Static pure methods on `ParentFallbackPolicy`: `classify(readiness)`,
`isCompleteAndPublishable`, `usesParentFieldFallback`,
`canEncodeAsNonSurface`, `nodeCapPruned()`, `nonSurfaceType(readiness)`.

## Immutable node set and delta

### `ProgressiveNodeSet` (`ProgressiveNodeSet.hpp/.cpp`)
Immutable value; default uninitialized.
- `static ProgressiveStatus create(sourceIdentity, roots, nodes, groups, out,
  diagnostic=nullptr)` — canonical sorts inputs, validates roots/nodes/records/
  groups/connectivity/spatial exactness, computes deterministic version.
- `static ProgressiveStatus expandParentChildren(base, parent, group,
  directChildRecords, out, diagnostic=nullptr)` — validates complete direct-child
  group and exact child records against base parent record/cube/Morton/layer,
  returns new immutable candidate (base untouched).
- `static ProgressiveStatus expandParentChildrenBatch(base, expansions, out,
  diagnostic=nullptr)` — validates one or more `ProgressiveChildExpansion`
  inputs against the same immutable base, canonically sorts parents so an
  ancestor-before-descendant batch is accepted regardless of capture order,
  applies all expansions atomically and creates one immutable candidate.
  Deterministically equivalent to repeated single-parent expansion in canonical
  order; rejects duplicate/already-expanded parents, missing parents,
  incomplete/invalid groups and duplicate records with the same status codes;
  any failure leaves `base` and `out` unchanged.
- Getters `initialized()`, `sourceIdentity()`, `version()`, `roots()`, `nodes()`,
  `childGroups()`, counts, `findNode`, `findChildGroup`, `findLayerRoot`.
- `verifyVersion()`, `validate(diagnostic*)`, `sameContent(other)`, equality.

### `ProgressiveDeltaOperationKind` / `ProgressiveDeltaOperation`
`ReplaceDirectChildGroup`, `InsertChildRecord`; operation has `kind`,
`identity`, `slot`; equality.

### `NodeSetDelta` (`NodeSetDelta.hpp/.cpp`)
Immutable value; getters `initialized()`, `sourceIdentity()`,
`previousVersion()`, `newVersion()`, `parent()`, `parentRecord()`,
`childGroup()`, `changedNodes()`, `operations()`, `surfaceChildMask()`,
`fallbackMask()`, `prunedMask()`, `nonSurfaceTypeCodes()`, `baseNodeCount()`,
`baseRootCount()`.
- `static ProgressiveStatus create(base, candidate, parent, out,
  diagnostic=nullptr)` — requires candidate differ from base only by atomic
  parent group replacement and exact surface children; records changed nodes in
  slot order and deterministic operations.
- `ProgressiveStatus validateAgainst(base, candidate=nullptr,
  diagnostic=nullptr) const` — checks source/previous version/base counts/parent
  record/no existing group; rebuilds exact expected candidate and verifies
  `newVersion` and full content (not hash-only); rejects stale bases
  (`StaleBaseVersion`/`StaleSource`).
- `ProgressiveStatus apply(base, out, diagnostic=nullptr) const`.
- Equality.

## Controller

### `ProgressiveRepresentationState` (`ProgressiveRepresentationState.hpp`)
`enum class ProgressiveRepresentationState : std::uint8_t { CoarseValid,
DetailWanted, DataUnavailable, Staged, Eligible, Published, Retired, Rejected }`;
name helper.

### `ProgressiveRepresentationController`
(`ProgressiveRepresentationController.hpp/.cpp`)
- `ProgressiveRepresentationController()`;
  `ProgressiveRepresentationController(ProgressiveNodeSet initial,
  ProgressiveSourceIdentity source)`.
- Getters `hasValidRepresentation()`, `state()`, `current()`, `sourceIdentity()`,
  `lastDiagnostic()`, `hasStagedCandidate()`, `stagedDelta()`,
  `stagedCandidate()`, `detailTarget()` (`optional<WorkIdentity>`),
  `retiredSnapshots()`, `retiredSnapshotCount()`, `findRetired(version)`,
  `stateOfVersion(version)` (`optional<ProgressiveRepresentationState>`).
- `setSourceIdentity(source)` — source change invalidates incompatible staged
  candidate (`StaleSource`), preserves current.
- `installFreshBase(freshBase, freshSource)` — recovery after content epoch/tree
  generation change; requires fresh base source token match, retires previous
  valid snapshot into `retiredSnapshots()`, installs fresh current, clears
  incompatible staged state.
- `markDetailWanted(parent)`, `markDataUnavailable(parent)`.
- `stageRefinement(parent, group, directChildRecords, capturedSource)` —
  checks source/base/parent/group; incomplete (`Loading`/`Unknown`) moves to
  `DataUnavailable`, stale/invalid/spatial errors move to `Rejected`, all preserve
  current; complete candidate -> `Staged`.
- `applyRefinementBatch(expansions, capturedSource)` — deterministic atomic
  batch counterpart of stage/commit for callers holding exact direct-child
  expansions: validates source then expands via
  `ProgressiveNodeSet::expandParentChildrenBatch`, installs the new immutable
  current on success and retains the previous snapshot in `retiredSnapshots()`;
  incomplete groups set `DataUnavailable`, stale/invalid batches set `Rejected`
  and preserve current; detail target is the canonical-largest expanded parent.
- `evaluateEligibility(currentSource)` -> `Eligible` or `Rejected` preserving
  current; `commit(currentSource)` only from `Eligible`, revalidates source/delta/
  candidate, moves previous snapshot to retired and candidate to current
  (`Published`); `rejectStaged()`, `cancelStaged()`, `clearRetiredSnapshots()`.

## Source capture

### `ProgressiveOctreeCapture` (`ProgressiveOctreeCapture.hpp/.cpp`)
Static methods:
- `captureNodeRecord(node, cube, out, diagnostic=nullptr)`.
- `captureInitialNodeSet(tree, layerId, rendererKind, rootIdentity,
  sourceIdentity, out, diagnostic=nullptr)` — validates tree generation token,
  copies root under short shared `tree.treeMutex` lock.
- `captureDirectChildren(tree, parent, parentCube, parentIdentity,
  childIdentities[8], expectedSource, outGroup, outExactChildren,
  diagnostic=nullptr)` — copies parent/children under short shared lock; no
  pointer/reference/lock retained after return. Exact surface children require
  identity/Morton/layer/bounds match; stored non-surface uses stored SpaceType;
  absent child slots classify via exact parent-lattice interpolation (crossing ->
  `KnownUnavailableSurface` fallback; non-crossing -> exact Empty/Solid).
- `captureDirectChildrenAtPath(tree, parentPath, parentIdentity,
  childIdentities[8], expectedSource, outGroup, outExactChildren,
  diagnostic=nullptr)` — Task E path-based overload: walks `parentPath`
  (`CUBE_CORNERS` child slots from the tree root) under one short shared
  `tree.treeMutex` lock and captures direct children under the same rules above
  without retaining pointers/locks; Task E coordinator uses this for resident
  captures located by stable `WorkIdentity`.

## Table bridge and parity

### `ProgressiveTableBuilder` (`ProgressiveTableBuilder.hpp/.cpp`)
`kDefaultMaxRoots = 32`.
- `static ProgressiveStatus build(nodeSet, maxNodes, out, diagnostic=nullptr)`
- `static ProgressiveStatus build(nodeSet, maxNodes, maxRoots, out,
  diagnostic=nullptr)` — validates node set, explicit `RootCapExceeded`/
  `NodeCapExceeded` failure with output untouched; deterministic canonical root
  order and BFS node/child-index assignment; emits existing 96-byte
  `OctreeRaymarchNode` records, compact child mask/base, exact Empty/Solid type
  bits, pruned fallback bits for `KnownUnavailableSurface`, `FLAG_LEAF` for
  source leaves and coarse unexpanded parents, payload/derived flags, 48-byte
  `OctreeRaymarchRoot` entries with conservative surface AABB, host brush
  provenance lists and deterministic table version.

### `ProgressiveTableParityResult` / `ProgressiveTableParity`
(`ProgressiveTableParityResult.hpp`, `ProgressiveTableParity.hpp/.cpp`)
Result fields `equal`, `structureValid`, `brushMetadataEqual`, `comparedNodes`,
`comparedRoots`, `mismatchedNodes`, `mismatchedRoots`.
- `static bool normalize(input, out)` — canonical root sort/BFS reindexing,
  normalizing `meta.y` childBase and root `nodeIndex`; ignores version/
  incremental-signature; preserves exact records/roots/masks/brush metadata.
- `static ProgressiveTableParityResult compare(progressive, baseline)`.


## Task G shader-table validation contract

### `ProgressiveRaymarchShaderContract` (`ProgressiveRaymarchShaderContract.hpp`)
Header-only constants mirroring the production shader ABI:
- `kSetIndex=2`, `kNodeBufferBinding=0`, `kRootBufferBinding=1`;
- `kMaxRoots=32`, `kMaxStackDepth=24`;
- `kNodeBytes=ProgressiveGpuAbi::kNodeBytes` (96), `kRootBytes` (48),
  `kNodeAlignment=16`, `kRootAlignment=16`;
- `kFlagLeaf`, `kFlagPayload`, `kPrunedChildShift=8`,
  `kChildTypeShift=16`, `kTypeEmpty=0`, `kTypeSurface=1`, `kTypeSolid=2`;
- `rootCountFor(table)`, `nodeCountFor(table)`, `nodeBufferBytes(table)`,
  `rootBufferBytes(table)`.

### `ProgressiveRaymarchTableValidationStatus` (`ProgressiveRaymarchTableValidationStatus.hpp`)
`enum class ProgressiveRaymarchTableValidationStatus : std::uint8_t { Ok,
EmptyTable, TooManyRoots, RootIndexOutOfRange, InvalidRootKind,
UnreachableNode, SharedOrCyclicNode, InvalidChildMask, InvalidChildBase,
ChildOutOfRange, InvalidPrunedMask, InvalidChildType, LeafWithChildren,
NonFiniteNode, InvalidChildCube, DepthExceeded }`; name helper
`progressiveRaymarchTableValidationStatusName(status)`.

### `ProgressiveRaymarchTableValidationResult` (`ProgressiveRaymarchTableValidationResult.hpp`)
Fields `status`, `valid`, `message`, `nodeCount`, `rootCount`,
`reachableNodes`, `surfaceChildLinks`, `nonSurfaceChildSlots`,
`prunedChildSlots`, `maxDepth`, `failingRoot`, `failingNode`, `failingSlot`.

### `ProgressiveRaymarchTableValidator` (`ProgressiveRaymarchTableValidator.hpp/.cpp`)
- `static ProgressiveRaymarchTableValidationResult validate(const
  OctreeRaymarchTable& table, std::uint32_t maxRoots =
  ProgressiveRaymarchShaderContract::kMaxRoots, std::uint32_t maxStackDepth =
  ProgressiveRaymarchShaderContract::kMaxStackDepth)` — validates host layer
  provenance counts, each root index/kind/surface AABB, finiteness and exact
  cube/SDF values, leaf/presence consistency, child base/count and index
  bounds, no shared/cyclic/unreachable nodes, exact dyadic child cubes,
  stored surface children with non-surface type bits rejected, pruned stored
  conflicts rejected, absent slots only Empty/Solid unless marked pruned/
  unavailable surface fallback, and depth within the shader traversal stack.
