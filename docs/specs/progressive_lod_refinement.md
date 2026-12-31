# Progressive LOD refinement and parent-to-child representation transition contract (Phase 6B Task D)

Status: **Task D implemented** (CPU-only, Vulkan-free). Task E residency-aware
scheduling/epoch integration is implemented separately in
`docs/specs/progressive_residency_integration.md`; GPU/renderer Task F/G remain
separate. Task D core remains independent of residency/runtime headers. Task D
consumes Task A canonical Morton identity, Task B immutable camera/priority
values and Task C hierarchical work scheduler public APIs unchanged; it does
not modify their semantics, shaders, raymarch algorithms, `OctreeNode` layout,
`ChunkKey`/serialization formats or production runtime.

Architecture contract:
`docs/camera_prioritized_morton_progressive_sdf_rendering_architecture.tex`.
Task B contract: `docs/specs/camera_priority_evaluation.md`.
Task C contract: `docs/specs/hierarchical_work_scheduling.md`.
Task D implementation report:
`docs/camera_prioritized_morton_task_d_implementation.tex`.

## Existing audited CPU raymarch contract

The existing table/record source was audited and is authoritative:
- `OctreeRaymarchNode` (`src/geometry/octree/raymarch/OctreeRaymarchNode.hpp`)
  is 96 bytes (6 x vec4/ivec4): `sdf0` (sdf[0..3]), `sdf1` (sdf[4..7]),
  `cubeMinSize` (xyz min, w edge length), `meta` (x = host lod or derived
  resolved material, y = compact childBase, z = brushIndex, w = flags), `hsv0`
  (hsv xyz, textureType), `hsv1` (data/UV xy, z = 1/Lipschitz derived, w =
  8-bit stored surface child mask). `meta.w` flags: bit0 leaf, bit1 derived
  payload valid, bits8..15 pruned surface child mask, bits16..31 two-bit
  SpaceType per child slot (Empty=0, Surface=1, Solid=2). Stored surface
  children are contiguous from `meta.y`; slot s resolves to
  `base + popcount(mask & ((1<<s)-1))`.
- `OctreeRaymarchRoot`
  (`src/geometry/octree/raymarch/OctreeRaymarchRoot.hpp`) is 48 bytes:
  `nodeIndex`, `layerId`, `kind` (0 solid, 1 water), `pad`, conservative
  `surfaceMin`/`surfaceMax` vec4. `OctreeRaymarchTable` owns nodes, roots,
  host-only brush provenance lists, deterministic table hash and
  version/incremental metadata.
- The existing shader/march contract (`RaymarchNodeRecord.glsl`,
  `RaymarchTable.glsl`, `RaymarchPrimary.glsl`, `RaymarchShadow.glsl`,
  `RaymarchHitRing.glsl`) stores only surface cells. Exact Empty/Solid child
  slots are skipped without storage; absent stored-surface slots with the
  pruned bit fall back to the parent node's trilinear field in the shared
  primary/water/shadow traversal path and hit-ring descent. There is no shader
  bit that distinguishes node-cap pruning from progressive-unavailable
  fallback; both use the existing parent-field fallback bit. Unknown/loading/
  invalid classifications are therefore never encoded as Empty/Solid.
- `LocalScene::buildRaymarchTable` is coupled to `LocalScene` layers/octrees
  and file-local static BFS helpers. Task D does not modify LocalScene. The
  CPU bridge builds the existing `OctreeRaymarchTable` layout directly; parity
  tests use a standalone test-side mirror of the audited LocalScene BFS record/
  mask/root algorithm over actual `Octree` fixtures and the real table structs/
  patchers, plus explicit normalized addressing comparison.

## Task D values and readiness

- `RefinementReadiness`: distinct `ExactSurface`, `ExactNonSurfaceEmpty`,
  `ExactNonSurfaceSolid`, `KnownUnavailableSurface`, `Loading`, `Unknown`,
  `StaleSource`, `InvalidData`. Absent child data is never inferred as a single
  Empty/Solid sentinel.
- `ProgressiveSourceIdentity`: explicit value token with content epoch, tree
  structure generation, source revision and source snapshot ID; core has no
  LocalScene/residency dependency.
- `ProgressiveNodeRecord`: immutable exact copied payload: cube min/edge,
  eight SDF corners (preserving exact bits including -0 and the existing
  documented +INF `RM_INF` missing-corner sentinel; NaN and -INF rejected),
  brush, texture, HSV, UV/data, stored lod/chunkLod, inverse Lipschitz,
  resolved-material/derived-payload flags, source chunk/leaf/type. Stored node
  records must be Surface. No recomputation/approximation of SDF or LOD.
- `ProgressiveNode`: `WorkIdentity` + exact record; `ProgressiveLayerRoot`:
  root identity/layer ID/renderer kind.
- `ProgressiveChildGroup`: eight slots indexed by existing `CUBE_CORNERS`
  order (`(x<<2)|(y<<1)|z` bits matching `BoundingCube::getChild` and Task A
  Morton child octants), each with readiness and optional exact child identity.
  `complete()` requires all eight slots classified as exact surface, exact
  non-surface Empty/Solid, or known-unavailable surface; exact surface slots
  require valid child identity. Masks/type codes follow existing table bit
  semantics.
- `ParentFallbackPolicy`: pure dispositions distinguish exact stored surface,
  exact Empty/Solid type bits, progressive parent-field fallback (known
  unavailable surface), node-cap pruned fallback, loading/unknown deferral,
  stale/invalid rejection. Never maps unknown/loading/invalid/unavailable to
  Empty/Solid.

## ProgressiveNodeSet and NodeSetDelta

`ProgressiveNodeSet` is an immutable complete canonical value representation:
canonical sorted roots, exact node records and complete direct-child groups;
source identity; deterministic content-derived dual-word version. `create`
validates:
- nonempty roots/nodes; root identity valid canonical root Morton, layer ID
  matches layer root, renderer kind 0/1, unique roots/layers, root node Surface;
- unique valid node identities, valid records, same layer root exists;
- complete groups, parent non-leaf, exact child slot Morton (Task A
  `tryChild`), same layer, strict depth/ancestry, exact expected dyadic child
  cube (`size = 0.5*parent`, `min = parentCube.getChild(slot).getMin()`),
  unique child references, no missing/duplicate/unreachable nodes, connectivity
  from roots through exact surface slots.

`expandParentChildren(base, parent, group, directChildRecords, out)` validates
exact spatial/group/record/partition relationships and returns a new immutable
candidate; base and prior snapshots are untouched. Direct child records may be
passed in any order; missing/extra/duplicate records are rejected with typed
statuses.

Task H adds `ProgressiveChildExpansion` (one `ProgressiveChildGroup` plus its
exact captured child records) and
`ProgressiveNodeSet::expandParentChildrenBatch(base, expansions, out)`: it
sorts parent groups by canonical `WorkIdentity` order (ancestor before
descendant, independent of capture order), applies every complete group
atomically against the immutable base, and constructs one validated candidate.
Any failure — duplicate/already-expanded parent, missing parent, incomplete or
invalid group, duplicate record — returns the same typed status as the
single-parent path and leaves `base` and `out` untouched. Equivalence, content
and version identity with canonical sequential expansion are covered by
`tests/progressive_task_h_test.cpp`. This is a deterministic batched expansion
of the same representation semantics, not a new representation or delta
format.

`NodeSetDelta::create(base, candidate, parent, out)` verifies candidate differs
from base only by the atomic parent group replacement plus exact surface child
records. It stores previous/new versions, source, parent record, group,
changed records in slot order, masks/types/pruned-fallback mask, base counts and
deterministic ordered operations (`ReplaceDirectChildGroup` then
`InsertChildRecord` in slot order). `validateAgainst` checks source, previous
version, base counts, parent record, no existing group and rebuilds/re-verifies
the full candidate content (not hash-only collision handling); stale base
versions/sources reject with no mutation. `apply` produces a candidate from the
matching base. Published representations are never mutated.

## Deterministic versioning

Node-set versions are two domain-separated 64-bit FNV-1a streams over explicit
little-endian canonical serialization: source identity, sorted roots, sorted
nodes (all record fields), sorted groups/slots. Floats are hashed via bit
representations with `-0.0` normalized to `+0.0`; NaN/invalid metadata rejected;
`+INF` SDF sentinel uses its distinct canonical bits. No timestamps, random
IDs, pointers, allocator indices, insertion order, hash iteration order or
global counters participate. `verifyVersion()` recomputes content; controller
eligibility/commit checks full expected candidate content and current base
identity/version/counts/parent record in addition to the hash.

## Controller lifecycle and last-valid guarantee

`ProgressiveRepresentationState`: `CoarseValid`, `DetailWanted`,
`DataUnavailable`, `Staged`, `Eligible`, `Published`, `Retired`, `Rejected`.
Controller owns current valid immutable node set, optional staged candidate/
delta and retained superseded snapshots.

- Constructor validates initial set; invalid initial yields no valid
  representation/Rejected.
- `markDetailWanted(parent)` (requires current valid, unexpanded non-leaf),
  `markDataUnavailable(parent)` retain current.
- `stageRefinement(parent, group, childRecords, capturedSource)`: source token
  must match current; missing/incomplete group Loading/Unknown moves to
  `DataUnavailable`; stale/invalid/spatial errors move to `Rejected`; every
  failure leaves current untouched. Complete valid candidate/delta -> `Staged`.
- `evaluateEligibility(currentSource)` revalidates source + delta against current
  and candidate; success -> `Eligible`; failure rejects staged and preserves
  current.
- `commit(currentSource)` requires Eligible, revalidates source/delta/candidate;
  atomically retires previous current into `retiredSnapshots()` (state OfVersion
  returns `Retired`, immutable and still valid), installs candidate as current,
  state `Published`. `NotEligible`, stale source, failed validation leaves
  current unchanged.
- `applyRefinementBatch(expansions, capturedSource)` is the Task H atomic batch
  counterpart for callers holding exact direct-child expansions: it checks the
  source, calls `expandParentChildrenBatch`, retires the previous current into
  `retiredSnapshots()`, installs the new current as `Published`, clears staged
  state, and records the canonical-largest expanded parent as `detailTarget`.
  Incomplete readiness sets `DataUnavailable`; stale/invalid batches set
  `Rejected`; every failure preserves the previous valid current.
- `rejectStaged()`, `cancelStaged()` preserve current and clear staged.
- `setSourceIdentity(next)` updates expected token; incompatible staged
  candidate is invalidated (`StaleSource`, state `Rejected`) while current
  remains valid. `installFreshBase(freshBase, freshSource)` supports recovery
  after content epoch/tree generation change by installing a freshly
  validated/recaptured base carrying the new source identity, retiring the old
  valid snapshot rather than destroying it. Fresh child refinements must then be
  staged against that new base/source; records from different epochs are never
  mixed.
- `stateOfVersion` reports current base/transitional state or `Retired` for
  retained previous snapshots. `clearRetiredSnapshots()` is explicit caller
  release only.

## Exact source capture and Task C integration

`ProgressiveOctreeCapture` copies root/direct-child values under a short
`std::shared_lock<std::shared_mutex>` on `Octree::treeMutex` and releases it
before returning; no `OctreeNode*`, `ChildBlock*`, allocator reference or lock
is retained. Stored child nodes copy exact record payload; stored Empty/Solid
keep stored type; exact surface children validate caller-supplied stable
`WorkIdentity` against expected canonical Morton child path/layer/cube. Absent
child slots are classified from exact parent-lattice interpolation
(`SDF::getChildSDF`): crossing -> `KnownUnavailableSurface` (parent fallback,
never a hole); non-crossing -> exact Empty/Solid. Capture validates tree
generation token and returns `ParentNotExpandable` at leaf/max Morton depth;
no procedural synthesis/page-in/disk subtree attach.

Task C integration consumes public `HierarchicalWorkScheduler` APIs only:
register root/work candidates from exact source cubes/`WorkCandidateInput`;
call `beginFrame` with explicit budgets; consume immutable `WorkItem` selected
and expansion requests; use expansion requests to capture exact direct-child
data; insert exact children through `insertCandidate`; report `completeWork`,
`cancelWork`, `resumeWork` and generation tokens. Scheduler selection/expansion/
completion never publishes or hides representation; parent remains valid in
scheduler and controller until an explicit representation commit. Stale
scheduler/snapshot/generation results and source tokens are rejected; deferred
work is preserved across budget exhaustion.

## CPU table bridge and parity

`ProgressiveTableBuilder::build(nodeSet, maxNodes[, maxRoots], out)` validates
the node set, returns explicit `RootCapExceeded`/`NodeCapExceeded` with output
untouched (never silently prunes/changes classification), then deterministically
builds the existing CPU `OctreeRaymarchTable`:
- canonical root order by layer ID/identity, BFS node order, compact child
  base/mask contiguous child layout;
- exact record fields in existing 96-byte layout: SDF corners, cube, lod/
  resolved material meta.x, brush meta.z, leaf/payload flags, HSV/texture, UV,
  inverse Lipschitz;
- child mask bits for exact stored surface children; exact Empty/Solid child
  type bits; pruned fallback bit for `KnownUnavailableSurface`; coarse
  unexpanded non-leaf node uses existing `FLAG_LEAF` to sample its parent
  trilinear field over the node cell (documented shader leaf semantics; no new
  shader interpretation);
- conservative layer root AABB union of stored surface cubes and fallback
  pruned child cubes, root cube when no child cubes; root layerId/kind;
  host brush provenance lists matching existing rules; deterministic table
  version; default max roots 32 mirroring existing CPU scene/renderer root
  budget.
`ProgressiveTableParity::normalize` sorts roots canonically and reindexes nodes
in BFS order, normalizing childBase/root nodeIndex while retaining exact
records/roots/masks/brush metadata; `compare` reports semantic equality and
mismatch counts. Converged progressive fixture tables match the audited
full-table baseline under normalized comparison; intermediate coarse tables
legitimately differ while preserving safe fallback semantics.

## Tests, benchmark and exclusions

- `scripts/test_progressive_lod_refinement.sh` →
  `tests/progressive_lod_refinement_test.cpp`: 990 checks, 0 failures normal
  and `PROGRESSIVE_LOD_SANITIZE=1` ASan/UBSan. Covers lifecycle/last-valid,
  spatial/Morton/dyadic bounds/duplicate/max depth/order independence,
  readiness/fallback/node-cap distinction, atomicity/multiple groups,
  payload exactness/negative zero/NaN/-Inf/+Inf sentinel, stale source/
  generation/base version/fresh recovery, Task C integration/determinism,
  table bridge/cap/parity (solid+water multi-layer actual fixture) and
  fixed-seed property stress.
- `scripts/bench_progressive_lod_refinement.sh` →
  `tests/progressive_lod_refinement_bench.cpp`: median + p95 timings for model
  depths 1/2/3 (9/73/585 base nodes): direct-child validation, delta
  construction/validation, commit transition, progressive table build,
  normalized parity; actual fixture capture/root/children, full baseline table
  build, progressive table build, parity compare, repeated refinement,
  readiness policy; structural memory/node/delta; raw logs/JSON under
  `logs/camera-prioritized-morton/task-d/`.

Excluded: GPU/Vulkan/shader/raymarch algorithm/ray-marching/command/descriptor/
sync changes, renderer/MyApp/LocalScene production lifecycle/frame-slot
publication, automatic paging/ChunkResidencyManager/disk IO/decompression,
worker threads/async callbacks, Phase 5B/epoch integration, Task A/B/C
semantic changes, OctreeNode/ChunkKey/serialization format changes, procedural
geometry/QEF/Marching Cubes/Surface Nets/generated triangles, and default
runtime enablement.

## Task E handoff

Task E should connect the existing authoritative `ChunkResidencyManager` and
Phase 5B protection/epoch contracts to Task D's stable interfaces: immutable
source identity tokens (`ProgressiveSourceIdentity`), `RefinementReadiness`
Loading/Unknown/KnownUnavailable states, immutable captured node sets/deltas,
candidate eligibility/last-valid transitions and controller source recovery.
Task E owns residency demand/page-in coordination and epoch integration; Task
D core remains free of residency ownership and never invokes disk/paging APIs.


## Task E integration boundary

Task E (`src/app/controllers/progressive/`) consumes Task D's public value
interfaces without adding residency dependencies to this core: it supplies
deterministic source identities, maps Phase 5B chunk residency to
`RefinementReadiness`, acquires/releases reader guards only around immutable
capture, invalidates incompatible staged work through `setSourceIdentity`,
recovers fresh bases only through validated `installFreshBase`, and preserves
last-valid/retired snapshots. Task D's representation lifecycle, versioning,
fallback and table bridge semantics are unchanged; see
`docs/specs/progressive_residency_integration.md`.


## Task F GPU boundary

Task F consumes this module's immutable `ProgressiveNodeSet`,
`ProgressiveVersion`, `ProgressiveRepresentationController`,
`ProgressiveTableBuilder` and `ProgressiveTableParity` contracts without
changing representation/delta/version/readiness/fallback semantics. Its
Vulkan-free planner/mirror/coordinator lives under
`src/geometry/octree/raymarch/progressive/gpu/`; the opt-in production renderer
path executes the validated immutable table transfer and frame-slot
publication. See `docs/specs/progressive_gpu_streaming.md`; Task G shader/
raymarch traversal integration remains separate.


## Task G consumer boundary
Task G adds the host-side `ProgressiveRaymarchTableValidator`/`ProgressiveRaymarchShaderContract` in the same module to validate the complete shader-visible table graph before progressive GPU publication. It consumes the Task D node set/table/fallback encoding without changing representation, delta, version, readiness or parent-fallback semantics; see `docs/specs/progressive_raymarch_integration.md`.

Task G corrected `ProgressiveTableParity::normalize` to accept the full
8-bit child mask including 255 (all eight surface children stored); see
`docs/specs/progressive_raymarch_integration.md`.
