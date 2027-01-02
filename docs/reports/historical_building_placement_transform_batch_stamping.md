# World-Compatible Building Placement, Transform and Batch Multi-Root Stamping Implementation (TASK A2)

**Date:** 2 January 2027  
**Author:** Henrique Lopes Rocha  
**Repository:** `hdlopesrocha/vulkan-engine`  
**Baseline commit:** `6aa4905b` (`anatomy: add population reference profiles and deterministic variation`), preserving TASK 01 audit `d12720ba` and TASK A1 commits `1ea0feba`, `b6e7315a`, `ddf2622b`, `34c1e4a3` (plus docs regeneration `d3e2b5d6`).  
**Worktree used:** `/tmp/opencode/historical-cities-task03`  
**Scope:** TASK A2 implementation only: Vulkan-free placement/transform/world-bounds contract, non-resetting `ModelDocument::stampInto()`, deterministic single-root batch stamping, multi-root contract/budget diagnostics, minimal `building-placement` scene/layer integration and A1 integration. No city layout, roads, districts, plots, new building family, streaming/residency manager, renderer/shader redesign or A3 work.

## 1. Repository state and baseline

- HEAD/worktree verified at `6aa4905b` with TASK 01/A1 commits present; unrelated anatomy commit preserved. Pre-existing ignored `third_party/imgui` and `third_party/VulkanMemoryAllocator` populated for builds.
- Existing code inspected before design: `ModelDocument.{hpp,cpp}`, `ArchitecturalPlan.{hpp,cpp}`, `BuildingRequest.hpp`, `BuildingGenerationResult.hpp`, `BuildingTypologyResolver.*`, `BuildingSeedSubstream.*`, `BuildingTypologyRegistry.*`, `Octree.{hpp,cpp}`, `OctreeAllocator.*`, `OctreeNode*`, `OctreeMemoryStats.hpp`, `MemoryBudgetController.{hpp,cpp}`, `Layer.{hpp,cpp}`, `LocalScene.{hpp,cpp}`, `Scene.{hpp,cpp}`, `SceneContentBuilder.hpp`, `SceneDocument.{hpp,cpp}`, `SceneDocumentScene.cpp`, `SceneProgramScene.cpp`, `ArchitectureLabScene.cpp`, `ReligiousLabScene.cpp`, `LisbonTerrain.hpp`, `docs/specs/model-document.md`, `scripts/test_model_documents.sh`, `scripts/test_building_program.sh`, octree/landmark/scene/lab tests and runtime capture scripts.
- Existing `ModelDocument::stamp()` exact baseline behaviour `[S]`: builds a local `Placement` (base + yaw; shape `rotationDeg.x + yawDeg`; world point `base + R_y(yaw) * local`), calls `octree.setMin(base + rootOffset)`, `octree.setLength(rootLength)`, `octree.reset()`, then applies each `operations` entry in order through `buildShape()` and `Octree::apply()` with `Simplifier`, `TriplanarMappingPainter`, procedural brush MSB (`makeProceduralBrush`) and `SimpleBrush`. Every call resets the target octree and destroys geometry from earlier calls.
- Existing `.vkmodel` root definition `[S]`: `ArchitecturalPlan::toModelDocumentJson()` emits `rootOffset = boundsMin - (1,1,1)`, `rootLength = max(width,height,depth)+4`, `simplifier=0.05`, `defaultTile=0.25`, ordered primitive operations and procedural materials. Placement consumes the actual document root definition, not visual center or dimensions.
- Existing scene/layer ownership `[S]`: `Layer` owns a shared `Octree`; `LocalScene::loadScene()` passes all layer octrees/handlers to `SceneContentBuilder`; `SceneDocumentScene` dispatches by `sceneKind`/program; renderer raymarch table consumes one root per surface layer (32-root/7.34M-node limits). No new renderer/layer redesign was needed: two spatial root groups map naturally to two declared solid scene layers in the validation scene.

## 2. New API architecture

All new production code is Vulkan-free and lives under `src/world/civilizations/`, one public type per header with matching `.cpp` for non-trivial behaviour:

| File | Responsibility |
|---|---|
| `BuildingWorldBounds.hpp/.cpp` | Double-precision world AABB (`min`/`max`, `valid`), validation, `contains`, `expand`, `size`, `center`. |
| `BuildingPlacementTransform.hpp/.cpp` | Translation + world-Y yaw transform; explicit unsupported pitch/roll/scale/affine fields; validation diagnostics; same float-yaw convention as stamping. |
| `BuildingPlacement.hpp/.cpp` | Site identity, typology, shared `const ModelDocument`, transform, placement/source seed, provenance, target root/layer; local root bounds, 8-corner world bounds, A1 `ArchitecturalPlan -> .vkmodel` and `BuildingGenerationResult -> BuildingPlacement` conversion. |
| `BuildingRootBudget.hpp/.cpp`, `BuildingRootCostEstimate.hpp` | Root length cap, optional conservative node/byte caps, optional non-owning `MemoryBudgetController*`, conservative cost/headroom diagnostics. |
| `BuildingStampItemResult.hpp`, `BuildingStampBatchRequest.hpp`, `BuildingStampBatchResult.hpp` | Per-item/aggregate request/result records (stable header-only value types). |
| `BuildingBatchStamper.hpp/.cpp` | Single-root preflight and batch execution (single configure/reset + ordered `stampInto`). |
| `BuildingRootGroup.hpp`, `BuildingRootTarget.hpp`, `BuildingRootStampResult.hpp`, `BuildingMultiRootStampResult.hpp`, `BuildingMultiRootStamper.hpp/.cpp` | Multi-root group/target contract, all-group preflight, target validation/isolation, independent per-root execution and diagnostics. |
| `BuildingPlacementScene.hpp/.cpp` | Minimal `building-placement` `.vkscene` builder wired into `SceneDocumentScene` for runtime validation; not a city scene. |
| `ModelDocument.hpp/.cpp` | New non-resetting `stampInto()`; legacy `stamp()` delegates to shared operation execution after configure/reset; `validate()` additionally rejects non-finite `rootOffset`. |
| `Octree.hpp/.cpp` | Exposes `Octree::estimatedBytesPerNode()` and reuses it in apply refinement admission and A2 preflight estimates (one accounting formula). |

No public global mutable state, no Vulkan ownership, no raw owning pointers, no second geometry evaluator, no new octree/residency manager.

## 3. Transform implementation

Only translation (`glm::dvec3`, metres) and yaw (`double`, radians, right-handed world `+Y`) are supported. Local point to world:

```
x' = tx + cos(yaw)*x + sin(yaw)*z
y' = ty + y
z' = tz - sin(yaw)*x + cos(yaw)*z
```

The bounds calculation uses the same float-yaw cosine/sine convention as `ModelDocument` so bounds enclose stamped geometry. `validate()` explicitly rejects non-finite translation/yaw/pitch/roll/scale, translation outside finite float range, any non-zero pitch/roll (terrain-normal alignment is not implemented), any scale != exactly `(1,1,1)`, and any supplied affine matrix (`affineSpecified`), with descriptive diagnostics. Unsupported components are never silently ignored. The placement translation vector is never rotated. Existing shape-level `rotationDeg` remains preserved: shape yaw plus placement yaw is applied once; CPU tests verify placement yaw 90 + local shape yaw 90 rotates the long axis from Z to X and that an offset local center rotates exactly once.

## 4. Root bounds algorithm

1. Read actual local root cube `[rootOffset, rootOffset + rootLength]` per axis in double precision (reject non-finite rootOffset/length or length <= 0; `ModelDocument::validate()` also checks these).
2. Transform all 8 corners by the placement transform; expand enclosing world AABB; reject non-finite or float-unrepresentable results.
3. Aggregate item world bounds in input order.
4. Size the cube: `side = max(extent.x, extent.y, extent.z)`, center = AABB center, `rootMin = center - side/2`, `rootLength = side`. This is the minimal axis-aligned cube of the existing `Octree`/`BoundingCube` representation containing every transformed local model root; for a single unrotated model it reproduces legacy `base + rootOffset` / `rootLength`. No power-of-two rounding is invented.
5. Compensate float conversion with `nextafter` so the configured float root provably contains all double-precision transformed corners.
6. CPU tests cover translation-only, yaw 0/90/180/270, 37° and -123°, negative local root offsets, positive/negative world coordinates, opposite sides of the origin, multiple aggregated placements, invalid root length/position and root containment of every item.

## 5. Non-resetting stamping API

`ModelDocument::stampInto(octree, updateHandler, deleteHandler, base, yawRadians, error)`:

- validates the document before mutating (rejects non-finite rootOffset/length and all existing schema/material/shape failures);
- rejects embedded-program documents and empty operation lists (no second SceneProgram evaluator);
- requires a configured root with finite positive length;
- never calls `setMin`, `setLength` or `reset()` and never overwrites root bounds;
- executes the same ordered operations through the shared `applyOperations()` helper using existing `buildShape`/`Sdf` operations/brush/painter/simplifier/placement transform;
- reports descriptive errors.

Legacy `ModelDocument::stamp()` retains exact configure/reset semantics and delegates to the same helper after reset; all existing landmarks, `.vkmodel` models, labs and tests remain compatible. CPU tests verify first geometry survives a second `stampInto`, root bounds remain unchanged, invalid/program docs do not mutate, legacy `stamp()` resets as before, and legacy `stamp(base,0)` equals configure-root + `stampInto`.

## 6. Single-root batch execution and failure semantics

`BuildingBatchStamper::preflight(request)` validates root/layer ids (empty batch is a no-op success), unique site ids, every placement (document schema/materials/shapes, transform, target root/layer match), 8-corner world bounds, aggregate root cube, and root budget. All items are checked; per-item diagnostics identify item index/site/root and valid items report bounds. Preflight never touches an octree.

`BuildingBatchStamper::stamp(octree, updateHandler, deleteHandler, request)`:

1. preflight; failure returns `targetMutated == false` with the target untouched;
2. checks non-empty handlers before mutation;
3. `setMin(rootMin)`, `setLength(rootLength)`, `reset()` once;
4. stamps each item in order via `ModelDocument::stampInto()` (never legacy `stamp()`), recording per-item measured `stampMilliseconds`;
5. returns per-item `preflightOk`/`attempted`/`stamped`/error/bounds/diagnostics, aggregate bounds, configured root min/length, cost estimate and `stampedItemCount`.

Post-preflight execution failure is not transactional: earlier items remain, the failing item is identified, later items are marked not stamped with an abort message, `stampedItemCount` is honest and `success == false`; `targetMutated == true` records the partial mutation. Repeated identical inputs produce identical root bounds, operation order, node count and recursive tree/content hash (tested). Reordering is an explicit input change.

## 7. Multi-root ownership and execution

`BuildingRootGroup` holds stable `rootId`, `layerId`, ordered placements and per-root budget. `BuildingRootTarget` binds a group to a caller-owned `Octree*` and handlers. `BuildingMultiRootStamper::preflight(groups)` validates unique non-empty root/layer ids, unique site ids across all groups and each group's batch preflight/budget; results stay in input group order.

`BuildingMultiRootStamper::stamp(groups, targets)` validates all target bindings before any mutation: matching root/layer, non-null octree, distinct `Octree*` per group (shared rejected), no duplicate/missing targets, non-empty handlers for non-empty groups. Then each root group executes independently through the batch stamper in input order: root configured/reset once, every building stamped non-resetting, no other group's octree touched. Empty groups are no-ops; empty groups vector succeeds without mutation. Rebuilding one group with a single group/target leaves other roots' content/structure/bounds untouched (tested). Runtime failure stops the multi-root batch, marks remaining roots `root-not-stamped`, reports overall `success == false` and honest `anyTargetMutated`; diagnostics name root and affected building. No chunk residency manager, paging, streaming, city root or one-octree-per-building default is added.

## 8. Root budgeting and memory constraints

- `BuildingRootBudget` default `maxRootLengthMeters = 512` (`0` disables) rejects oversized aggregate roots before allocation and directs callers to split spatial roots.
- Optional `maxEstimatedNodes`/`maxEstimatedBytes` or existing `MemoryBudgetController::admissionHeadroom()` (AuthoritativeWorld/Octree request) caps the conservative preflight estimate. `Octree::estimatedBytesPerNode()` is the same node+child-block+payload estimate used by existing apply refinement admission; no second accounting system.
- `BuildingRootCostEstimate` reports model count, total operations, smallest tile, full-grid depth/side/cells, conservative `worstCaseNodesUpperBound` and `estimatedBytesUpperBound` (full 8-ary tree down to smallest document tile), bytes per node and controller headroom/node allowance. These are explicitly conservative upper bounds, not adaptive actual node counts; actual node/memory costs are measured after stamping with `Octree::memoryStats()`.
- TASK 01 measured 276k nodes for one residential building, up to 1.1M/1.27M for a cathedral/agriculture landscape against the 7.34M-node/32-root renderer table; CPU tests use only small representative batches (never city-scale allocation).

## 9. A1 integration

`BuildingPlacement::modelDocumentFromPlan()` converts `ArchitecturalPlan` through existing `.vkmodel` serialization/validation. `BuildingPlacement::fromGenerationResult()` consumes succeeded A1 results, preserves requested/resolved typology/style/region/period, seed, source programme/generator and plan provenance, derives placement-specific streams externally with `BuildingSeedSubstream` (used by the scene builder), rejects failed/unsupported results and explicitly rejects the `agricultural-landscape` programme (`quinta`) and non-standalone Partial farm typologies so landscapes are not falsely treated as standalone buildings. CPU tests run residential (`house`, Minho vernacular) and religious (`rural-chapel`, Portuguese Romanesque) through `BuildingRequest -> BuildingTypologyResolver -> BuildingGenerationResult -> ArchitecturalPlan -> .vkmodel/ModelDocument -> BuildingPlacement -> batch stamp`, reject `insula`/`barn`, reject `quinta` placement with an explicit landscape diagnostic, and stamp real generated geometry.

## 10. CPU test results

Dedicated suite `scripts/test_building_placement.sh` compiles/runs `tests/building_placement_test.cpp` (Vulkan-free, logs under `logs/historical-city-task03/tests/`; final rerun log `logs/historical-city-task03/tests/final-a2-rerun.log` and `building_placement_test.log`). Final result `[M]`: **578 checks, 0 failures** (compilation emits only the pre-existing `RasterHeightFunction.cpp:28 isGeoTiff defined but not used` warning; no new task warning):

| Section | Checks (cumulative) | Failures | Coverage |
|---|---:|---:|---|
| Placement / transforms / world bounds | 330 | 0 | translation-only, yaw 0/90/180/270/37/-123°, negative local root offsets, positive/negative world coords, 8-corner transformed bounds, finite rejection, unsupported pitch/roll/non-unit+uniform scale/affine rejection, local shape rotation + placement yaw, no double yaw/rotated translation. |
| Non-resetting stamping | 357 | 0 | first+second `stampInto` into one configured root, first geometry remains, root bounds unchanged, invalid/program documents rejected before mutation, legacy `stamp()` reset semantics and legacy-vs-`stampInto` equivalence. |
| Batch stamping | 441 | 0 | empty no-op, single-item exact root fit, distinct/duplicate-model/rotated multi-instance batches, deterministic repeat (node count + tree/content hash), ordering/ids, invalid transform/doc/duplicate site/target mismatch before mutation, per-item diagnostics and aggregate bounds, root-length/node/byte budgets + `MemoryBudgetController` headroom reuse, empty-handler pre-mutation rejection, legacy multiple reset diagnostic. |
| Multi-root | 509 | 0 | two independent roots/two buildings each, distinct root bounds, same documents across roots, isolation, rebuilding one root leaves another byte-identical, deterministic ids/assignments/bounds, empty groups/no-op group, duplicate group/layer/site, missing/null/shared targets, layer mismatch, per-root budget rejection before any mutation. |
| A1 integration | 555 | 0 | residential (`house`, Minho) and religious (`rural-chapel`, Portuguese Romanesque) resolver→plan→`.vkmodel`/ModelDocument→placement→batch stamp, unsupported `insula`/`barn` rejection, agricultural `quinta` landscape rejection, provenance/seed/operation-count checks. |
| Legacy regression | 578 | 0 | `roundedBox` `.vkmodel` validation/serialization/round-trip/legacy+non-resetting stamp, `ModelDocumentLibrary` 173-document/landmark load+validation, built-in Architecture/Religious lab scene/recipe compatibility. |

### Existing regression suites (exact results)

| Suite | Exact result | Log |
|---|---|---|
| `scripts/test_building_program.sh` | **3,063 checks, 0 failures** (pre-existing `RasterHeightFunction` unused warning only) | `logs/historical-city-task03/tests/test_building_program.log` |
| `scripts/test_model_documents.sh` | **1 pre-existing asset assertion failure: 1/142 failed** (`main stadium model leaves football markings to the SDF pitch (no raised line primitives)`); no asset/assertion changed | `logs/historical-city-task03/tests/test_model_documents.log` |
| `scripts/test_scene_documents.sh` | 436 checks, 0 failures | `logs/historical-city-task03/tests/test_scene_documents.log` |
| `scripts/test_octree_paint.sh` | 18 checks, 0 failures | `logs/historical-city-task03/tests/test_octree_paint.log` |
| `scripts/test_octree_payload_pool.sh` | 12 checks, 0 failures (`ratio=1.22x`) | `logs/historical-city-task03/tests/test_octree_payload_pool.log` |
| `scripts/test_scene_lights.sh` | 426 checks, 0 failures | `logs/historical-city-task03/tests/test_scene_lights.log` |
| `scripts/test_civilization_lab_controller.sh` | 252 checks, 0 failures | `logs/historical-city-task03/tests/test_civilization_lab_controller.log` |
| `scripts/test_history_database.sh` | 150 checks, 0 failures | `logs/historical-city-task03/tests/test_history_database.log` |
| `scripts/test_residential_architecture.sh` | 96 checks, 0 failures | `logs/historical-city-task03/tests/test_residential_architecture.log` |
| `scripts/test_religious_architecture.sh` | 118 checks, 0 failures | `logs/historical-city-task03/tests/test_religious_architecture.log` |
| `scripts/test_historical_gardens.sh` | 162 checks, 0 failures | `logs/historical-city-task03/tests/test_historical_gardens.log` |
| `scripts/test_historical_agriculture.sh` | 276 checks, 0 failures | `logs/historical-city-task03/tests/test_historical_agriculture.log` |

The existing generator-only runners (`test_civilization_lab_controller`, `test_residential_architecture`, `test_religious_architecture`, `test_historical_gardens`, `test_historical_agriculture`) extend their `find src/world/civilizations -name '*.cpp'` source globs to exclude the new A2 placement/batch/scene translation units because those link `ModelDocument`/`Octree`/`SceneDocument` sources not present in the generator-only harnesses; assertions were not changed. `test_building_program.sh` and the A2 suite compile the new files (including `BuildingPlacementScene.cpp` compile/link coverage).

Build/docs `[M]`: `make -j8 debug` exited 0 (full build produced only pre-existing warnings in unrelated files—`AnimationCommand`, `GarmentDefinition`, `GarmentFabricProfile`, `SdfFourierCompressor`, `ArchitectureValidator`, `BotanicalSpeciesDefinition`, `GardenGenerator`, `TreeAssetBindingMigration`—and no warning in any A2/edited file; final incremental `make -j8 debug` exited 0 with zero warning lines in `logs/build.log`). `make docs` exited 0 and built `logs/handbook/main.pdf` (5,961,733 bytes; regenerated deterministic handbook charts include `architecture-map/folder-dependencies/frame-passes/source-inventory` updates for the new files).

## 11. Runtime captures (Maximum, 1280x720)

Runtime validation executed with the production debug `bin/app` through `scripts/capture_building_placement.py` under `flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock`, Maximum graphics quality (`VULKAN_GRAPHICS_QUALITY=maximum`), 1280x720, real RADV hardware, with the documented A1/Task 01 RADV Maximum compatibility environment (`VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0`; Maximum shadows/reflections/refractions/GI/clouds/baked procedural layers enabled). Command/log: `logs/historical-city-task03/runtime/capture.log`, server log `logs/historical-city-task03/runtime/logs/capture-server.log`, scene `logs/historical-city-task03/runtime/scenes/building-placement.vkscene`. Final result `[M]`: **passed=true, validationClean=true (0 validation errors, 0 validation warnings), loadOk=true, raymarchPublished=true, membershipOk=true**.

The scene uses `sceneKind: "building-placement"`, two declared solid layers (root groups) and four real A1-generated `.vkmodel` buildings (no placeholder boxes):

- `root-residential` / `RootResidential`: `minho-house` (`house`, Portuguese vernacular Minho, 185 operations, seed 14663069949247080448, position [-16,0,0], yaw 15°) and `alentejo-house` (`monte`, Portuguese vernacular Alentejo, 73 ops, seed 14195071279408300032, position [9,0,5], yaw 105°); both stamped.
- `root-religious` / `RootReligious`: `romanesque-chapel` (`rural-chapel`, Portuguese Romanesque, 66 ops, seed 10965337181790994432, position [-16,0,48], yaw -25°) and `gothic-chapel` (`rural-chapel`, Portuguese Gothic, 74 ops, seed 9174134492369349632, position [12,0,54], yaw 70°); both stamped.

Diagnostic manifest (`logs/historical-city-task03/runtime/manifest.json` and `diagnostic-manifest.json`) records root membership, world bounds, configured root, actual octree root and node/memory stats:

| Root | Buildings | World bounds min..max | Configured root min / length | Actual octree min / length | Nodes | Reserved / used bytes |
|---|---:|---|---|---|---:|---|
| `root-residential` | 2 | [-23.27,-1.45,-10.17]..[24.20,17.78,13.38] | [-23.27,-15.57,-22.13] / 47.47 m | [-70.75,-63.05,-69.61] / 94.95 m | 581,273 | 34,881,536 / 34,858,944 |
| `root-religious` | 2 | [-23.99,-1.44,41.01]..[23.50,13.53,61.28] | [-23.99,-17.70,27.40] / 47.49 m | [-23.99,-17.70,27.40] / 47.49 m | 133,193 | 8,880,128 / 8,820,416 |

No model disappeared on another stamp; both buildings in each root are present in the manifest and all four are staged in one load with distinct positions/yaws. The residential octree root auto-expanded from 47.47 m to 94.95 m during existing `Octree::apply` conservative per-shape containment as documented in §13; the religious root stayed at the configured 47.49 m. Root/reset/bounds replacement was not triggered by another stamp (each root reset once, then non-resetting `stampInto` for both buildings). The raymarch table published revision 2 with 377,522 surface nodes (within the renderer table cap), build 914.783 ms, publish/upload 486.348 ms.

Captured views (all 1280x720 PNGs, non-uniform rendered frames, `renderSeconds`):

| View | Purpose | Time | Bytes | Path |
|---|---|---:|---:|---|
| `wide` | all four placed buildings across both roots | 1.714 s | 202,704 | `logs/historical-city-task03/runtime/captures/wide.png` |
| `close-root1-residential` | close view of first shared root | 1.336 s | 289,516 | `logs/historical-city-task03/runtime/captures/close-root1-residential.png` |
| `close-root2-religious` | close view of second root | 1.429 s | 379,680 | `logs/historical-city-task03/runtime/captures/close-root2-religious.png` |
| `rotated-placement` | rotated building placement confirmation (105° Alentejo house) | 1.444 s | 368,864 | `logs/historical-city-task03/runtime/captures/rotated-placement.png` |

The capture is a minimal controlled validation scene, not a city scene; no renderer/shader change was required.

## 12. Performance and memory measurements

Measured in the A2 CPU suite on the task host `[M]` (logs under `logs/historical-city-task03/tests/`; wall times are host-dependent; no city-scale allocation):

- **Generated A1 models** (real residential `house` + religious `rural-chapel`): 2 models, 251 total operations, preflight aggregate root length 29.40 m, conservative full-8-ary upper bound 153,391,689 nodes (min tile 0.25 m); final rerun `BuildingBatchStamper::stamp` total 2,750 ms (item 0 / residential 2,028 ms, item 1 / chapel 722 ms; wall times vary with host contention); post-stamp adaptive octree 252,257 live nodes, 15,745,024 reserved bytes, 15,703,712 used bytes; peak process RSS 61,952 KiB. The octree root auto-expanded during apply to 117.61 m (observed actual cube) because existing per-shape conservative containment expanded beyond the authored generated model root bounds; `Octree` contains the complete geometry and the batch result reports the configured preflight root.
- **Representative 2-model box batch** (one operation/model; preflight root length 35.10 m):
  - legacy single `stamp()` of one model: 2.07 ms, 649 nodes, 81,920 reserved bytes;
  - multiple legacy `stamp()` calls (diagnostic reset problem): doc0 1.83 ms + doc1 1.57 ms, only 1 building retained (first erased), 649 nodes, 98,304 reserved bytes;
  - new batch path: preflight 0.013 ms, total 5.93 ms (item0 2.10 ms + item1 3.76 ms), 2 buildings retained, 2,249 nodes, 229,376 reserved bytes, 175,424 used bytes; peak process RSS 60,360 KiB.
- The batch path is measured honestly: it retains both buildings and performs one configure/reset, but its measured wall time includes preflight/per-item timing and is not claimed to be faster than fewer-reset legacy calls; the legacy multiple-call timing is diagnostic only and not a production strategy because it destroys earlier geometry.
- **Maximum runtime measurements** (`logs/historical-city-task03/runtime/manifest.json`): 2 root groups, 4 real generated models (185/73/66/74 operations), 4 placements; load/validation path 46.243 s (component `LocalScene::loadScene Ok!` 42.015 s), raymarch table full build 914.783 ms / publish 486.348 ms (`377,522` surface nodes across both layers); per-view render 1.336–1.714 s; per-root actual nodes/memory as in §11. Conservative preflight upper bound for each ~47.5 m root with min tile 0.25 m is 153,391,689 nodes / 19,634,136,192 bytes (~18.3 GiB) each (`costEstimate`), showing why this is only a conservative cap/guard and why actual adaptive node counts are measured after stamping (581,273 and 133,193 nodes, 34.9 MB and 8.9 MB reserved). Runtime process peak RSS was not separately sampled; CPU measurement peak RSS was 60,360–61,952 KiB.

## 13. Known limitations

- Only translation + world-Y yaw are supported. Pitch/roll, non-unit/non-uniform scale, arbitrary affine transforms and terrain-normal alignment are explicitly rejected/not implemented; rotation about X/Z of a whole building is not representable.
- Placement bounds use the full local model root cube (`rootOffset`/`rootLength`), not tight per-primitive bounds; rotated cubes and multi-building aggregates can therefore size roots larger than the visible geometry. Per-primitive tight bounds are not authored in `.vkmodel` v1.
- Preflight node/byte estimates are conservative full-octree upper bounds; they can reject very large roots early but are not adaptive actual node count predictions. Actual adaptive counts/memory are only known after stamping.
- A2 root sizing uses the document's declared local root bounds (as required). Some real A1 generated building documents have root bounds tighter than existing primitives' conservative shape-containment volumes (observed in the CPU integration: preflight root 29.40 m, actual octree root auto-expanded by `Octree::apply` to 117.61 m). The final octree still contains the complete geometry, but the preflight root/configured length and the post-stamp `Octree` root can differ; future tuning should tighten A1 root bounds or shape containment rather than change placement semantics.
- No rollback after preflight: execution is deterministic but not transactional; an unexpected post-preflight SDF/handler failure leaves earlier items stamped and reports partial mutation honestly.
- No city layout/plots/roads/districts/terrain-aware placement/streaming/chunk paging/residency manager was added; root grouping and budget calls are caller responsibilities.
- `BuildingPlacementScene` is a minimal controlled validation/integration builder (`sceneKind: "building-placement"`) wired into `SceneDocumentScene`, not a general city orchestrator or new UI scene; agricultural landscapes remain outside building placement.
- Existing historical limitations from A1 remain (typology coverage, generic/shared style geometry, procedural-only opaque material approximations, node cost of large buildings).
- Pre-existing `scripts/test_model_documents.sh` baseline asset failure (football-stadium "painted SDF turf" literal assertion) is preserved honestly and was not weakened/fixed by asset edits.
- Runtime captures use the documented RADV Maximum compatibility environment (`VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0`) matching A1/Task 01 archived validation; Maximum shadows/reflections/refractions/GI/clouds and baked procedural layers remain enabled.

## 14. Instructions for future city orchestration

1. Resolve every new building request through `BuildingTypologyResolver` using the A1 registry; never call generators directly for new city buildings or create a second generation path.
2. Define deterministic spatial root groups (districts/chunks) owned by the world/scene; assign each group a stable `rootId`, existing `layerId`/octree, and a `BuildingRootBudget`. Do not create one root per building or one unbounded city root.
3. For each site derive a placement seed with `BuildingSeedSubstream::derive(request.seed, "placement/" + siteId)` (leaving the generator request seed unchanged) and construct `BuildingPlacement` via `BuildingPlacement::fromGenerationResult(...)` with explicit world position and yaw. Keep agricultural landscapes outside this path.
4. Run `BuildingMultiRootStamper::preflight(groups)` first to obtain aggregate bounds, root configurations and conservative budget diagnostics; reject/split oversized groups before allocating or mutating roots.
5. Bind each group to its caller/scene-owned `Octree`/handlers via `BuildingRootTarget` and execute `BuildingMultiRootStamper::stamp(groups, targets)`. Rebuild only affected groups so unrelated roots are not reset. Future streaming/chunk paging must reuse existing residency infrastructure rather than this contract.
