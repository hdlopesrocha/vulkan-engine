# Historical building placement, transform and batch multi-root stamping (TASK A2)

This specification defines the Vulkan-free world placement contract added under
`src/world/civilizations/` in TASK A2 (baseline `6aa4905b`, after TASK 01 audit
`d12720ba` and TASK A1 contract commits `1ea0feba`..`34c1e4a3`). It bridges the
A1 `BuildingRequest -> BuildingTypologyResolver -> BuildingGenerationResult ->
ArchitecturalPlan -> .vkmodel/ModelDocument` flow to the existing octree world
without adding a second geometry pipeline, city layout, streaming/residency
manager, renderer or shader change. `ModelDocument` remains the only SDF
executor and every `Octree` is owned by the caller/world system.

## Placement schema

`BuildingPlacement` (`BuildingPlacement.hpp`):

| Field | Meaning |
|---|---|
| `siteId` | Stable unique site/building identifier inside a batch and across a multi-root call. |
| `typologyId` | Requested typology id (from the A1 request/result). |
| `modelDocument` | `std::shared_ptr<const ModelDocument>` owning the generated/validated `.vkmodel` operations and root definition. No raw owning pointer; no Vulkan ownership. |
| `transform` | `BuildingPlacementTransform` (translation + yaw only; see below). |
| `seed` | Deterministic placement-specific seed (e.g. derived with `BuildingSeedSubstream::derive(sourceSeed, "placement/" + siteId)`). |
| `sourceSeed`, `sourceProgramId`, `sourceGeneratorId`, `styleId`, `regionId`, `periodId`, `provenance` | Provenance tracing back to the A1 building programme request/result and plan provenance strings. |
| `targetRootId`, `targetLayerId` | Target root group and scene layer supplied by the owning world system; optional in a placement (inherited from the batch/group) but if non-empty must match the owning root group/batch exactly. |

`BuildingPlacement::validate()` checks non-empty `siteId`/`typologyId`, a
non-null document that passes `ModelDocument::validate()`, rejects embedded
program documents (no second SceneProgram evaluator) and empty operations,
validates the transform, and checks finite model root fields.
`BuildingPlacement::modelDocumentFromPlan()` converts an `ArchitecturalPlan`
through `serializeModelDocument()`/`ModelDocument::deserialize()`.
`BuildingPlacement::fromGenerationResult()` consumes a succeeded A1 result
through that same plan conversion, preserves requested/resolved context and
seed/provenance, rejects failed/unsupported results and explicitly rejects the
`agricultural-landscape` programme (an agricultural landscape/quinta plan is
not a standalone building placement). No new building family or generator is
introduced.

## Supported transforms and local-to-world convention

`BuildingPlacementTransform` (`BuildingPlacementTransform.hpp`) has:

- `translation` (`glm::dvec3`, metres, world position).
- `yawRadians` (`double`, radians, right-handed rotation around world `+Y`).
- Explicit unsupported fields `pitchRadians`, `rollRadians`, `scale`,
  `affineSpecified`/`affine`, kept only so structured importers receive an
  explicit diagnostic and never have components silently ignored.

Only translation + world-Y yaw are supported. `validate()` rejects:

- non-finite translation/yaw/pitch/roll/scale, or translation outside finite
  float range (stamping uses the existing float `ModelDocument` base);
- any non-zero pitch or roll (terrain-normal alignment is not implemented);
- any scale other than exactly `(1, 1, 1)` (existing SDF shape
  transformations do not represent placement scale uniformly);
- any supplied arbitrary affine matrix.

Local-to-world point convention matches existing `ModelDocument::stamp()`
exactly:

```
x' = translation.x + cos(yaw)*x + sin(yaw)*z
y' = translation.y + y
z' = translation.z - sin(yaw)*x + cos(yaw)*z
```

The same float yaw cosine/sine convention is used for bounds computation so
bounds enclose the stamped geometry. The translation vector is a world
position and is never rotated or multiplied by yaw. Existing `.vkmodel`
shape-level `rotationDeg` remains correct: shape yaw is added once to the
placement yaw (`rotationDeg.x + degrees(yaw)`), while the shape center is
rotated once about the placement translation. There is no double yaw and no
second transform evaluator.

## World-space bounds and root sizing

`BuildingWorldBounds` (`BuildingWorldBounds.hpp`) stores double-precision
`min`/`max` and a `valid` flag. An invalid bounds object represents an empty
set (for example an empty batch) and never sizes a root.

World bounds are computed from the **actual model root definition**, never from
an approximate visual center or generated dimensions:

1. Local root AABB = `[rootOffset, rootOffset + rootLength]` on all three axes
   (`rootOffset` finite, `rootLength` finite > 0; `ModelDocument::validate()`
   also enforces this).
2. Transform all 8 corners by the exact translation + world-Y yaw transform.
3. Compute the enclosing world-space AABB (`BuildingWorldBounds::expand`).
4. Reject non-finite corners/positions or values outside finite float range;
   reject invalid bounds.

`BuildingWorldBounds::fromMinMax()` similarly rejects non-finite or inverted
bounds.

Root sizing for one batch (`BuildingBatchStamper`):

- Aggregate all item world bounds (`valid == false` when no items).
- Compute `side = max(extent.x, extent.y, extent.z)` and the AABB center.
- Configure a cube centered on the AABB center with `rootLength = side`
  (`rootMin = center - side/2` on every axis). This is the smallest
  axis-aligned root cube of the existing `Octree`/`BoundingCube`
  representation containing the complete transformed model roots; for a
  single unrotated model it reproduces the legacy `base + rootOffset` /
  `rootLength` root exactly. No power-of-two rounding is invented; the octree
  keeps its existing coordinate/length conventions and subdivision/raymarch
  publication.
- Before applying, float conversion is compensated with `nextafter` so the
  configured float cube provably contains every double-precision transformed
  corner. Yaw 0/90/180/270, non-cardinal yaw, negative local root offsets and
  positive/negative world coordinates are covered by the CPU suite.

## Root configuration, ownership and non-resetting stamping

`Octree` roots are owned by the caller/world system (scene `Layer`s or test
octrees). Root configuration/reset is separated from model execution:

- `ModelDocument::stampInto(octree, updateHandler, deleteHandler, base,
  yawRadians, error)` validates the document first, requires a configured root
  with finite positive length, rejects program-bearing/empty documents, and
  never calls `reset()`, `setMin()` or `setLength()`. It applies all operations
  in existing document order using the existing `buildShape()` primitives,
  material brush resolution (`makeProceduralBrush` + `SimpleBrush`), triplanar
  painter, simplifier, and placement transform. Errors are descriptive.
- Legacy `ModelDocument::stamp()` retains its documented behaviour: it rebases
  the target to `base + rootOffset` / `rootLength`, calls `reset()` and then
  executes the same shared operation helper. Existing landmarks, labs,
  `.vkmodel` loaders and tests are unchanged. Repeated legacy calls destroy
  earlier geometry.

`BuildingBatchStamper::preflight(request)` performs all validation, world
bounds calculation, aggregate root sizing and budget diagnostics without an
octree. `BuildingBatchStamper::stamp(octree, updateHandler, deleteHandler,
request)`:

1. runs preflight; any failure returns with `targetMutated == false` and the
   target octree left byte-for-byte untouched;
2. validates non-empty update/delete handlers before mutation;
3. configures the root once (`setMin(rootMin)`, `setLength(rootLength)`) and
   calls `reset()` once;
4. stamps every placement in input order through `ModelDocument::stampInto()`
   (never legacy `stamp()`), preserving document internal operation order;
5. returns per-item results (`itemIndex`, `siteId`, `rootId`, `layerId`,
   `preflightOk`, `attempted`, `stamped`, measured `stampMilliseconds`,
   `error`, `worldBounds`, item diagnostics), aggregate bounds, configured root
   min/length, cost estimate, `stampedItemCount` and root diagnostics.

An empty batch is a defined success: `success == true`,
`preflightSucceeded == true`, `targetMutated == false`, no items, invalid
aggregate bounds and no root length. Preflight-only results set
`preflightOnly == true` and never mutate a target.

### Preflight and failure/partial-mutation semantics

Preflight validates:

- non-empty `rootId`/`layerId` for non-empty batches (empty batch is a no-op);
- unique `siteId` values within the batch;
- placement `validate()` (document schema/materials/shapes, transform,
  identity) and world bounds (finite, positive root length, all 8 corners);
- placement `targetRootId`/`targetLayerId` matching the batch when supplied;
- aggregate root bounds/root cube;
- root budget (length cap, explicit conservative node/byte caps or existing
  `MemoryBudgetController` admission headroom).

All items are checked even when one fails; per-item results and diagnostics
identify the failing item index/site/root. Valid items still report their
world bounds and the aggregate bounds of valid items; failed preflight never
mutates an octree.

After preflight succeeds, execution is **deterministic and not transactional**:
the target has already been configured/reset before the first `stampInto()`.
If a post-preflight execution error occurs (for example an unexpected SDF
build failure or handler failure), earlier items remain stamped, the failing
item is identified, later items are marked not stamped with an explicit abort
message, `stampedItemCount` reports what was actually applied and `success` is
`false`. `targetMutated == true` records the partial mutation honestly; there
is no rollback claim. The empty-handler case is checked before mutation so it
never resets the target.

## Determinism and ordering

Placements are processed in explicit vector order; document operations keep
their existing order. No hash-map iteration or pointer address affects output.
Identical documents/transforms/input order produce identical root bounds,
identical operation order, identical octree structure and content (verified by
a recursive tree/content hash in the CPU suite), and stable per-item order.
Reordering placements is an explicit input change, not hidden iteration order.

## Multi-root stamping contract

Types:

- `BuildingRootGroup`: stable `rootId`, target `layerId`, ordered placements,
  per-root `BuildingRootBudget`.
- `BuildingRootTarget`: non-owning `Octree*` plus update/delete handlers and
  matching `rootId`/`layerId`. Caller owns every octree/lifetime.
- `BuildingRootStampResult`: root id/layer, success/preflight flags,
  `targetMutated`, aggregate bounds, root min/length, cost estimate,
  `stampedItemCount`, ordered item results and diagnostics (root+building
  identities on failures).
- `BuildingMultiRootStampResult`: ordered root results, overall diagnostics,
  overall success/preflight flags and `anyTargetMutated`.

`BuildingMultiRootStamper::preflight(groups)` validates group structure before
any target exists: non-empty unique `rootId`, non-empty unique `layerId`,
non-empty unique `siteId` across all groups, each group's batch preflight and
budget. Roots remain in input order. Any invalid group makes the overall
preflight fail (`success == false`) with per-root diagnostics.

`BuildingMultiRootStamper::stamp(groups, targets)` validates every target
binding before any mutation: target root/layer match, non-null octree, distinct
`Octree*` per group (shared instances are rejected to protect isolation),
non-empty handlers for non-empty groups, no duplicate targets and no missing
targets. Only after all groups and targets pass does it execute each group in
input order with `BuildingBatchStamper::stamp()`:

- each root group is configured and reset once per rebuild;
- each building is stamped without resetting;
- a root group's octree is never touched by another group's preflight or stamp;
- rebuilding one group (calling stamp with only that group/target) leaves
  every other root's octree structure/content/bounds untouched;
- an empty group is a no-op (target not reset); an empty groups vector succeeds
  without roots/mutation;
- runtime failure stops the multi-root batch; earlier roots remain mutated
  honestly, remaining roots are marked `root-not-stamped` and no target in a
  later root is touched; overall `success` is always `false` on any failure.

No single octree per building is created by default and no city-wide unbounded
root is created: the caller assigns spatially grouped roots (for example
districts/chunks in future work) and controls budgets. No chunk residency
manager, paging, streaming or second accounting system is added.

## Root budgeting and memory constraints

TASK 01 measured 276k nodes for one residential building and up to 1.1M/1.27M
nodes for a cathedral/agriculture landscape against a 7.34M-node, 32-root
renderer table. `BuildingRootBudget` therefore exposes:

- `maxRootLengthMeters` (default 512 m, `0` disables): rejects an oversized
  aggregate root before allocation and tells the caller to split spatial root
  groups;
- `maxEstimatedNodes` / `maxEstimatedBytes` (default 0 = use controller
  headroom if provided, otherwise unlimited);
- optional non-owning `MemoryBudgetController*`, reusing the existing
  `MemoryBudgetController::admissionHeadroom()` with the same
  `AuthoritativeWorld`/`Octree` request category as `Octree::apply()`.

`BuildingRootCostEstimate` reports root length, smallest document tile
(`minTile`), full-grid depth, `leafGridSide`/`leafGridCells`, conservative
`worstCaseNodesUpperBound` and `estimatedBytesUpperBound` using
`Octree::estimatedBytesPerNode()` (the same node+child-block+payload byte
estimate used by existing octree refinement admission — no second accounting
system), optional controller headroom/node allowance, model count and total
operation count. The node/byte figure is explicitly a conservative upper bound
for a full octree down to the smallest tile, not a claim about adaptive actual
node counts; actual node/memory costs are measured after stamping via
`Octree::memoryStats()` in tests and runtime evidence. CPU tests use only small
representative batches and never allocate city-scale roots.

## Scene/layer integration

The Vulkan-free placement contract is independent of scenes. For runtime
validation and minimal world integration, `BuildingPlacementScene` (scene kind
`building-placement`, wired into `SceneDocumentScene`) reads
`sceneConfiguration.buildingPlacement.rootGroups`, resolves each building
request through A1, converts to `.vkmodel`/placement, binds each group to its
named scene layer octree (declared via `.vkscene` `dynamicLayers`), calls
`BuildingMultiRootStamper::stamp()` and logs a diagnostic manifest (root
membership, world bounds, root configuration, node/memory stats). It is a
small controlled validation builder, not a city scene or general
orchestrator; no renderer/shader or layer redesign was required and existing
landmark/lab loading paths are untouched. The component is compile-checked in
the CPU suite and exercised in the Maximum runtime capture.

## Future city integration example

Future city orchestration should:

1. Build requests through `BuildingTypologyResolver` (never direct generators
   for new building requests) and consume `BuildingGenerationResult::plan`.
2. Assign spatial root groups (e.g. deterministic district/chunk cells) and
   derive placement seeds with `BuildingSeedSubstream::derive(request.seed,
   "placement/" + siteId)`.
3. Create one placement per site with `BuildingPlacement::fromGenerationResult`
   and an explicit translation + yaw transform; keep agricultural landscapes
   outside the building placement path.
4. Preflight all groups to obtain bounds/budget diagnostics and reject
   oversized roots before allocating/paging anything; target root octrees stay
   caller/scene-owned and within the renderer root table.
5. Stamp each affected group independently with `BuildingMultiRootStamper`;
   rebuild only changed groups to avoid resetting unrelated roots. Streaming,
   terrain-aware plots, road frontage and city layout remain later tasks.
