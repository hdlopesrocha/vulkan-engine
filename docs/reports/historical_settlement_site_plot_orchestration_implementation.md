# Historical Settlement Site, Plot and Street-Front Orchestration Implementation (TASK A4)

**Date:** 2 January 2027  
**Author:** Henrique Lopes Rocha  
**Repository:** `hdlopesrocha/vulkan-engine`  
**Baseline commit:** `2f57f561` (TASK A3 complete)  
**Worktree used:** `/tmp/opencode/historical-cities-task05`  
**Scope:** TASK A4 bounded settlement site/plot/street-front orchestration only.
No complete city generator, road generator, new building family, second
registry/geometry evaluator/octree, streaming/LOD redesign or renderer change.
A3.1 building LOD/impostor remains a separate dependency.

## 1. Repository audit and scope decision

The current source at `2f57f561` was inspected before design: A1
`BuildingRequest`/`Program`/`TypologyRegistry`/`Resolver`/`GenerationResult`/
`SeedSubstream`/adapters/capabilities, A2 `BuildingPlacement`/`Transform`/
`WorldBounds`/`RootBudget`/`RootGroup`/`RootTarget`/`BatchStamper`/
`MultiRootStamper`/`BuildingPlacementScene`, A3 `ArchitecturalPlan`/
components/generators/validators, `EnvironmentalField`/sample properties/
hydrology samples, `LinearFeature`/`Style`/`Curve`/`Network`/samples/hits and
route planner, `OpenWorldTerrain`/`OpenWorldTerrainSettings`/terrain roads,
`SceneDocument`/`SceneDocumentScene`/dynamic layers and the existing CPU/GPU
capture harnesses. Findings:

| Area | Baseline state | A4 action |
|---|---|---|
| Settlement/plot orchestration | None. A1 resolves buildings, A2 places/stamps explicitly supplied requests, A3 builds components; no settlement area, block, frontage, plot, site selection or terrain suitability contract existed. | Added bounded Vulkan-free A4 module and planner under `src/world/civilizations/`; no city simulation/second scene graph/global registry. |
| Terrain/road inputs | Real `EnvironmentalField` and `LinearFeatureNetwork` exist (terrain height/slope/normal/rock/soil/moisture/hydrology; variable-width arc-length curves, frames, road width/shoulder, influence corridor, `sampleFeature`/`closestPoint`). | Consumed read-only; no duplicate terrain sampler, road spline/evaluator or road generation. |
| Building generation | A1 resolver/registry (+ A2 `fromGenerationResult`) complete and deterministic; `quinta` is a landscape-only programme. | Explicit typology distributions build complete requests, resolve through A1, record full results, preserve Supported/Partial/Unsupported, reject unsupported/landscape-only/style-period failures; successes convert through A2. |
| Root placement | A2 spatial root group contract, default 512 m cap, preflight/budget/cost estimate and multi-root stamping exist. | Added deterministic spatial partitioner (world-bounds-centre grid cells), stable root/layer ordering, exactly-once assignment and A2 preflight without any Octree. |
| Runtime scene | `SceneDocumentScene` has a `building-placement` A2 validation scene kind; Open World already exposes `environmentField()`/`linearFeatureNetwork()` and dynamic layers. | Added opt-in `sceneConfiguration.settlementLayout` hook borrowing the active component's real terrain/road fields and stamping declared root layers only after planning/preflight succeed. |

## 2. Reused terrain, road, building and placement APIs

- **Terrain**: `EnvironmentalField::sample(x,z,mask,sample)` with requested
  Elevation/Slope/Orientation/Curvature/RidgeValley/RockExposure/SoilClass/
  SoilDepth/Moisture/WaterProximity/FloodWetland channels, field bounds,
  water level and optional attached hydrology (`hydrologyAvailable`,
  `HydrologySample` water distance/flood/wetland/water body). No duplicate
  height/slope/normal computation.
- **Roads**: `LinearFeatureNetwork::featureAt`, `curveAt`, `featureCount`,
  `sampleFeature` (arc-length frame, width, shoulder, lateral/forward,
  elevation/profile), `closestPoint` and `closestPointOnFeature`
  (`insideRoad`/`insideShoulder`/`insideInfluence`/`absLateral`/width/shoulder),
  `mapBounds`; `linearFeatureTypeIsRoad`. No second road spline/evaluator or
  road regeneration; `LinearRoutePlanner` remains the only route generator.
- **Building program**: `BuildingRequest`, `BuildingTypologyRegistry::
  fromDatabase/findTypology/validate`, `BuildingTypologyResolver::resolve`,
  `BuildingGenerationResult` (status/context/program/generator/capability/
  plan/validation/warnings/diagnostics), `BuildingSeedSubstream::derive/
  variation`, `ArchitecturalPlan::boundsMin/boundsMax/contentHash`.
- **Placement/stamping**: `BuildingPlacement::fromGenerationResult/validate/
  computeWorldBounds`, `BuildingPlacementTransform::fromTranslationYaw/apply`,
  `BuildingWorldBounds`, `BuildingRootBudget` (default
  `maxRootLengthMeters = 512`), `BuildingRootGroup`,
  `BuildingMultiRootStamper::preflight/stamp`,
  `BuildingRootTarget`, `Octree::memoryStats()` for runtime measurements.
- **Architectural components**: used only indirectly through the existing
  residential/religious generators via A1; A4 emits no primitives and adds no
  geometry implementation.

## 3. New contracts and files

| File | Content |
|---|---|
| `SettlementLayoutStrategy.hpp` | Strategy enum/name/fromName (`linear-village`, `compact-block`, `irregular-rural`). |
| `SettlementBuildabilityStatus.hpp` | Buildable/BuildableWithWarnings/Rejected and names. |
| `SettlementLayoutDiagnostic.hpp/.cpp` | Severity(code/subject/message) structured diagnostics + JSON. |
| `SettlementArea.hpp/.cpp` | Explicit simple world-XZ polygon area contract, finite/simple/non-degenerate validation without repair, area/bounds/containment/polygon helper statics, JSON. |
| `SettlementTypologyChoice.hpp/.cpp` | Explicit typology/style/region/period/culture/year/detail-level/weight entry + JSON. |
| `SettlementLayoutConfig.hpp/.cpp` | Sampling, road clearance/setbacks/separation, plot dimensions/irregularity/area, buildability thresholds, water policy, detail level, root grouping/layers, explicit typology distribution; finite validation and JSON. |
| `SettlementStreetFront.hpp/.cpp` | Stable front id/feature index/id/type/side, arc range, endpoints, tangent/outward, road/shoulder/clearance summary and deterministic arc sample arrays. |
| `SettlementBlock.hpp/.cpp` | Stable id, area id, boundary, open-ended flag, seed, plot ids, front id refs, bounds/area/unallocated totals/diagnostics. |
| `SettlementTerrainSuitability.hpp/.cpp` | Elevation range, max/mean slope, normal variation, curvature/ridge/valley, moisture, rock/soil/bedrock, hydrology availability/fallback, water/flood/wetland, elevation-above-water, exact failing constraint, diagnostics. |
| `SettlementPlot.hpp/.cpp` | Stable id/block/area/seed/boundary, frontage id/feature/side/arcs/length/tangent/outward, depth/area, setbacks, buildable inset region/area, plot terrain suitability, assigned site id, diagnostics. |
| `BuildingSite.hpp/.cpp` | Stable id, plot/block/area ids, full `BuildingRequest`, transform, footprint centre/polygon/bounds, frontage fields, site terrain suitability, setbacks/clearances/separation, requested footprint dimensions, full recorded `BuildingGenerationResult`, optional `BuildingPlacement`, diagnostics. |
| `SettlementLayoutRequest.hpp` | Borrowed terrain/network pointers, area/config, optional supplied blocks, root budget. |
| `SettlementLayoutResult.hpp/.cpp` | Complete deterministic plan, root groups/preflight, diagnostics, counts/unallocated totals, `toJson()`/`contentHash()`. |
| `SettlementRootPartitioner.hpp/.cpp` | Deterministic placement grouping on world cell grid into A2 root groups + A2 preflight. |
| `SettlementLayoutPlanner.hpp/.cpp` | Frontage extraction, block formation, plot subdivision, terrain suitability, site generation/conversion, orientation/fit checks and root partition/preflight. |
| `SceneDocumentScene.cpp` | Opt-in `sceneConfiguration.settlementLayout` runtime hook borrowing active component fields and stamping declared root layers via A2. |
| `tests/settlement_layout_test.cpp` + `scripts/test_settlement_layout.sh` | 5,262-check focused CPU contract suite and runner. |
| `scripts/capture_settlement_layout.py` | Production Maximum runtime capture harness for the opt-in settlement scene. |
| `docs/specs/historical-settlement-site-plot-orchestration.md` | Full specification. |

## 4. Frontage extraction and clearance/setback rules

- Each road feature (index order) is sampled deterministically by arc length at
  `frontageSampleStepMeters` through `LinearFeatureNetwork::sampleFeature`.
  For each side (+1 right lateral, -1 left) the frontage point is offset from
  the centreline by actual `width/2 + shoulderWidth +
  roadShoulderClearanceMeters` (variable width supported). A side sample is
  usable only when the front point and land probes at 0.5 m, half and full
  `minPlotDepthMeters` along the lateral outward direction lie inside the
  settlement area and the front point is not inside any road surface/shoulder
  (`closestPoint`). Contiguous usable runs form stable street-front intervals
  preserving road feature id/type/side/arc endpoints and sample arrays.
- Plots are inset from the front line by front/side/rear setbacks to a
  conservative buildable polygon. Building footprints must fit inside that
  polygon and stay outside every road's surface/shoulder and at least
  `width/2 + shoulderWidth + roadShoulderClearanceMeters` from its centreline,
  outside the resolved road influence corridor when enabled
  (`closestPointOnFeature`), avoid unintended plot overlap and maintain
  `minBuildingSeparationMeters` between accepted footprints.

## 5. Terrain suitability and buildability policy

- Plot suitability samples 9 front/back/centre/side points; site suitability
  samples frontage, centre, footprint corners and edge midpoints (10 points)
  from the authoritative `EnvironmentalField`. Plot thresholds
  (`maxPlotSlopeRatio`, `maxPlotElevationRangeMeters`) are distinct from
  building footprint thresholds (`maxBuildingSlopeRatio`,
  `maxFootprintElevationRangeMeters`), which are stricter by default.
- Both record min/max/range elevation, max/mean slope, normal variation,
  curvature/ridge/valley scores, mean moisture, max rock exposure, min soil
  depth, bedrock count and hydrology/water fields. Hard failure codes identify
  the exact constraint (`terrain-slope-exceeds`,
  `terrain-elevation-range-exceeds`, `terrain-normal-variation-exceeds`,
  `terrain-rock-exposure-exceeds`, `terrain-soil-depth-below-minimum`,
  `terrain-bedrock-soil`, `terrain-below-water-clearance`,
  `terrain-water-body`, `terrain-water-distance-below-minimum`,
  `terrain-flood-susceptibility-exceeds`,
  `terrain-wetland-suitability-exceeds`, `terrain-sample-failed`).
- With active water policy and no attached hydrology, samples record
  `hydrologyAvailable=false` and `waterCheckFallback=true`; default policy
  emits `BuildableWithWarnings` + `hydrology-unavailable` (water-level
  clearance only, explicitly not zero risk), while
  `requireHydrologyForWaterChecks=true` rejects with
  `hydrology-required-unavailable`. Attached valid hydrology reports
  `hydrologyAvailable=true` and applies actual water/proximity/flood/wetland
  checks.

## 6. Deterministic plot subdivision and orientation

- Blocks are explicit supplied boundaries (validated simple and contained in
  the settlement area) or automatic open-ended roadside strips following the
  offset frontage and available depth inside the area; no fake roads or grid
  assumptions.
- Each block/front run is subdivided into plots along the actual offset front
  polyline. Nominal frontage/depth variation comes from independent named
  substreams `plot/<plot-id>/frontage` and `plot/<plot-id>/depth` (plot seed
  `plot/<plot-id>`); no shared mutable RNG exists. Widths clamp to
  min/target/max frontage; leftover shorter than the minimum is reported as
  unallocated frontage/area rather than stretched. Adaptive depth is the
  minimum ray-exit distance inside block and area across front samples.
- Curved plots follow per-sample front point + local outward depth; each
  polygon is validated simple/contained/non-overlapping/above minimum area;
  invalid or unsafe curved/irregular parcels are rejected with diagnostics.
  Straight-front shared arc endpoints are exact (`frontArcEnd == next
  frontArcStart`). The planner is not cadastral-grade.
- Building orientation uses the generated plan's actual local facade direction
  (main portal/door/exterior opening wall side; residential `+Z`, religious
  west portal `-Z`), mapped to `-plot.frontOutward` under the A2 convention
  `x' = cos(yaw)x + sin(yaw)z, z' = -sin(yaw)x + cos(yaw)z`, so the main facade
  faces the road and yaw varies on curved fronts. No pitch/roll/scale/affine
  or terrain-normal rotation is generated; translation y is terrain elevation
  at the footprint centre.

## 7. A1 site generation and A2 integration

- Typology distributions are explicit (empty config invalid; no silent house
  fallback). Positive integer weights form a deterministic cycle with
  settlement-seed offset; requests carry configured typology/style/region/
  period/culture/year/detail level and stable `site/<site-id>` seed.
- Registry capability is consulted: unsupported typologies reach the existing
  resolver and record its `UnsupportedTypology` result; landscape-only/
  non-standalone programmes (e.g. `quinta`) are rejected before dispatch with
  `landscape-only-typology`; incompatible styles/periods record
  `UnsupportedStylePeriod`; Partial capabilities stay Partial with resolver
  warnings/limitations. Full `BuildingGenerationResult` is retained on each
  site; successes pass through `BuildingPlacement::fromGenerationResult` with
  placement seed `placement/<site-id>` and settlement/plot/front provenance.
- Accepted placements are grouped deterministically on world-aligned XZ grid
  cells (`rootGroupCellSizeMeters`) by placement world-bounds centre, ordered
  by cell and stable `siteId`; root ids `root/<area-id>/<cx>_<cz>`, layer ids
  from configured `rootLayerIds`/prefix; every placement appears exactly once.
  `BuildingMultiRootStamper::preflight` is called by the planner without any
  Octree; budget/length failures report `root-preflight-*` diagnostics and
  `rootPreflightSucceeded=false`. A2's default 512 m cap is respected; no
  per-building or city-wide root is created. Scene/world owns target Octrees
  and calls `BuildingMultiRootStamper::stamp` after planning/preflight succeed.

## 8. Runtime scene integration and Maximum captures

A small opt-in hook in `SceneDocumentScene.cpp` (not part of the normal Open
World pipeline) activates only when `sceneConfiguration.settlementLayout` is
present. After the active scene component finishes loading it borrows the
component's **real** `environmentField()` and `linearFeatureNetwork()`, builds
the A1 registry/resolver, runs `SettlementLayoutPlanner::plan`, logs the plan
summary/diagnostics/manifests, and only when `success && rootPreflightSucceeded`
binds declared scene layers to distinct `BuildingRootTarget`s and calls
`BuildingMultiRootStamper::stamp`. It duplicates no terrain sampler, road
evaluator, geometry or renderer. Failure paths emit `[SettlementLayout] FAIL`
and surface the error through `SceneDocumentScene::error()`.

The validation scene (`scripts/capture_settlement_layout.py`, generated under
`logs/historical-city-task05/runtime/scenes/settlement-layout.vkscene`) uses
`sceneType: "open-world"` with a real Classic fBM Open World terrain
configuration (amplitude 4 m, frequency 0.0005, offset 40 m, 4 octaves, ridged
mountains disabled), the real `EnvironmentalField` (sample step 2 m, hydrology
enabled) and a real `LinearFeatureNetwork` curved rural road (7 control points
from x -85 to 85, 4.5 m width, 1.2 m shoulder, terrain modification/painting
on). A bounded polygon settlement area (-82..82 X, -4..50 Z) spans one usable
road side; six solid dynamic root layers (`SettlementRootA..F`) are declared.
Six real engines/world components were exercised: Open World terrain/field,
linear-feature network, planner, A1 generators/resolver, A2 placement/preflight
and multi-root octree stamping.

Executed with the production debug `bin/app` through
`scripts/capture_settlement_layout.py` under
`flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock`, Maximum graphics quality
(`VULKAN_GRAPHICS_QUALITY=maximum`), 1280x720, real RADV hardware (Mesa 25.2.8,
Vulkan 1.4.318, AMD Radeon Graphics RADV REMBRANDT) with the documented RADV
Maximum compatibility environment (`VULKAN_DISABLE_PROCEDURAL_SHADING=1
VULKAN_DISPLACEMENT=0`; Maximum shadows/reflections/refractions/GI/clouds and
baked procedural layers enabled). Result `[M]`: **passed=true,
membershipOk=true, validationClean=true (0 validation errors, 0 validation
warnings), loadOk=true, raymarchPublished=true**. Scene load completed in
207.694 s (Open World terrain + environment/hydrology + 7 building stamps +
raymarch publication); per-view render 4.303–10.146 s. Logs:
`logs/historical-city-task05/runtime/logs/capture-server.log`,
`logs/historical-city-task05/runtime/capture.log`; structured manifests:
`manifest.json`, `layout-manifest.json`, `stamp-manifest.json`,
`terrain-road-manifest.json`, `plots-sites.json`, `root-assignments.json`,
`octree-measurements.json`.

Planner result on this real terrain/road input (deterministic):
`success=true`, `rootPreflightSucceeded=true`, 1 curved street front (feature
101, right side), 1 open-ended automatic block, **9 plots**, 8 attempted sites,
**7 accepted buildings**, 1 rejected site, 1 terrain-rejected plot
(`plot-008`: `terrain-soil-depth-below-minimum`, 0.0044 m < 0.01 m) and 1
footprint-fit rejection (`plot-000` monte:
`site-footprint-does-not-fit`); planning took 0.735 s. Accepted buildings:

| Site (plot) | Typology / style / region | Status | World position (m) | Yaw (rad) |
|---|---|---|---|---:|
| plot-001 | `rural-chapel` / `portuguese-romanesque` / `portugal-minho` | success, Supported | (-55.27, 179.01, 8.36) | 0.161 |
| plot-002 | `house` / `portuguese-vernacular` / `portugal-minho` | success, Supported | (-39.15, 181.52, 7.39) | 3.223 |
| plot-003 | `house` / `portuguese-vernacular` / `portugal-minho` | success, Supported | (-24.72, 183.04, 7.55) | 3.027 |
| plot-004 | `house` / `portuguese-vernacular` / `portugal-minho` | success, Supported | (-9.58, 183.84, 10.10) | 2.921 |
| plot-005 | `house` / `portuguese-vernacular` / `portugal-minho` | success, Supported | (5.75, 183.85, 13.57) | 2.810 |
| plot-006 | `casa-de-sobrado` / `portuguese-vernacular` / `portugal-beira` | success, Supported | (23.76, 182.66, 18.95) | 2.913 |
| plot-007 | `casa-de-sobrado` / `portuguese-vernacular` / `portugal-beira` | success, Supported | (42.31, 180.43, 21.67) | 3.085 |

The residential set contains two supported residential typologies
(`house`, `casa-de-sobrado`) with regional/period variation and one supported
religious model (`rural-chapel`); all accepted sites have `Buildable` terrain
suitability and street-facing yaw derived from the actual front (chapel uses
its west-facing portal local -Z, so its yaw differs by π from residential +Z
houses while still facing the road; house/sobrado yaws vary 2.810–3.223 rad
along the curved front, proving curved orientation). The rejected monte and
soil-rejected plot are reported rather than shrunk/silently repaired.

Two independent spatial octree roots were stamped through A2
`BuildingMultiRootStamper::stamp` (caller-owned dynamic scene layers):

| Root / layer | Buildings | Preflight root length (m) | Actual octree root length (m) | Live nodes | Reserved / used bytes |
|---|---:|---:|---:|---:|---:|
| `root/rural-village-a4/m1_0` / `SettlementRootA` | 4 | 59.42 | 237.68 | 641,689 | 41,467,904 / 41,425,344 |
| `root/rural-village-a4/0_0` / `SettlementRootB` | 3 | 54.43 | 108.85 | 673,881 | 42,876,928 / 42,821,696 |

All 7 items are stamped exactly once across roots (`anyTargetMutated=true`
only after preflight; stamp time 125.725 s including 7 real A1-generated
buildings); no root exceeds the default 512 m preflight cap; actual adaptive
octree roots expanded during existing `Octree::apply` conservative shape
containment as documented in A2/A3. The renderer raymarch table published
revision 2 with 1,497,097 nodes across 8 terrain/root layers (budget 20.4% of
7,340,032 nodes, 8/32 roots), build 2,599 ms, publish 553 ms. Peak planner/test
process RSS is 69.7 MiB; scene-load RSS is owned by the app process.

Captured Maximum 1280x720 PNGs from the production `/render` path
(`logs/historical-city-task05/runtime/captures/`):

| View | Purpose | Render s | Bytes |
|---|---|---:|---:|
| `wide.png` | Wide view of all 7 buildings, two roots and curved front | 4.303 | 2,114,605 |
| `street-level.png` | Close street-level view along curved front showing setbacks/yaw | 5.879 | 1,605,611 |
| `close-houses.png` | Close view of street-facing houses/plots | 6.196 | 2,733,306 |
| `close-root-2.png` | Close view of independent root group 2 geometry | 10.146 | 2,377,354 |

All captures are 1280x720 non-empty production frames and validation was clean
in the full server log.

## 9. Test results, build and documentation

Dedicated A4 CPU suite `scripts/test_settlement_layout.sh`
(`tests/settlement_layout_test.cpp`, logs
`logs/historical-city-task05/tests/test_settlement_layout.log` and O2
precheck/runner log): **5,262 checks, 0 failures**. Coverage includes
area/block valid/invalid/degenerate/non-finite/self-intersecting/outside/
duplicate/JSON contracts; actual-network straight/curved/one-usable-side/
multiple-road/variable-width/shoulder/partial-crossing/no-frontage frontage and
clearance checks; `EnvironmentalField` flat/uniform-slope/strong-slope/ridge
curvature-normal-variation/rock/soil/water-level/hydrology available dry and wet
/ missing optional fallback / required-missing terrain suitability with exact
failing constraints and Buildable-with-warnings vs Rejected statuses; plot
min/max frontage/depth/area/setbacks/buildable inset/shared arc boundaries/
unallocated remainder/curved irregular conservative approximation/no overlaps/
containment/stable ids and deterministic serialized hash; supported/
partial-warning/unsupported/landscape-only-quinta/style-period-incompatible
site assignment, curved street-facing yaw, provenance and seeds, no silent
house fallback; complete A1 request-resolve-record-convert; A2 root grouping/
exact-once assignment/stable ids/order/default 512 m cap/preflight/budget
rejection/layer exhaustion; and CPU milestone/count/serialized-size/peak-RSS
measurement JSON. No compiler warnings were emitted in any task source.

Regression suites (`logs/historical-city-task05/tests/`; many suites were
compiled in parallel CPU-only while GPU captures were queued):

| Command | Result |
|---|---|
| `scripts/test_settlement_layout.sh` | 5,262 checks, 0 failures (O2) |
| `scripts/test_building_program.sh` | 3,063 checks, 0 failures |
| `scripts/test_building_placement.sh` | 578 checks, 0 failures |
| `scripts/test_architectural_components.sh` | 711 checks, 0 failures |
| `scripts/test_residential_architecture.sh` | 96 checks, 0 failures |
| `scripts/test_religious_architecture.sh` | 118 checks, 0 failures |
| `scripts/test_historical_gardens.sh` | 162 checks, 0 failures |
| `scripts/test_historical_agriculture.sh` | 276 checks, 0 failures |
| `scripts/test_civilization_lab_controller.sh` | 252 checks, 0 failures |
| `scripts/test_scene_documents.sh` | 436 checks, 0 failures |
| `scripts/test_environment_field.sh` | 121 checks, 0 failures |
| `scripts/test_linear_features.sh` | 136 checks, 0 failures after adding missing `src/core/memory/*.cpp` to its runner (pre-existing link omission surfaced by the A4 verification run; test logic unchanged) |
| `scripts/test_open_world_sdf.sh` | 73 checks, 0 failures |
| `scripts/test_fibonacci_terrain.sh` | 322 checks, 0 failures |
| `scripts/test_octree_paint.sh` | 18 checks, 0 failures |
| `scripts/test_octree_payload_pool.sh` | 12 checks, 0 failures |
| `scripts/test_model_documents.sh` | 141/142 pass; **1 pre-existing** football-stadium "painted SDF turf" asset assertion failure preserved honestly, unchanged by A4 |
| `make -j8 debug` | exit 0; zero warnings in any A4/edited file (only pre-existing unrelated warnings; build log archived at `logs/historical-city-task05/tests/build-debug.log`) |
| `make docs` | exit 0; `logs/handbook/main.pdf` rebuilt (archived copy `logs/historical-city-task05/tests/handbook-main.pdf`) |

The legacy generator-only A1/A2/A3 regression runners (`test_building_program`,
`test_building_placement`, `test_architectural_components`, residential,
religious, gardens, agriculture and civilization lab controller) exclude the
new A4 sources (`Settlement*.cpp`, `BuildingSite.cpp`) from their source globs,
mirroring their existing A2 exclusions, so their focused harnesses link without
duplicating terrain/road/placement dependencies; A4 is compiled and linked by
the dedicated suite and the full debug app build.

Documentation: new `docs/specs/historical-settlement-site-plot-orchestration.md`
and this report; `src/world/civilizations/README.md`/`API.md`;
`src/world/scenes/document/README.md`/`API.md`, `src/world/scenes/README.md`
and `docs/specs/scene-document.md` opt-in hook documentation;
`tests/README.md`; `docs/README.md`, `docs/reports/README.md`; handbook
chapter 18 (A4 paragraph), chapter 24 (settlement layout test row), decision
register ADR-72, and regenerated deterministic handbook charts.


## 10. Performance and memory measurements

**CPU measurements** (`logs/historical-city-task05/measurements/settlement_layout_cpu_measurements.json`,
O2 suite run): 20 plots / 20 sites / 20 accepted buildings from 2 straight fronts
(2 open-ended blocks), 8 spatially grouped root groups at 55 m cells; planning +
A1 generation + A2 placement conversion + preflight **74.31 ms**; serialized
plan JSON **363,339 bytes**; process peak RSS **69,716 KiB** (whole test binary).
Per-root A2 preflight conservative upper bounds are **153,391,689
nodes / 19,634,136,192 bytes** for 30–34 m roots and **1,227,133,513 nodes /
157,073,089,664 bytes** for one ~51 m root containing a wider model (min tile
0.25 m). These are A2 conservative full-octree upper bounds, not adaptive actual
node counts; no octree was allocated in the planner or CPU suite. Runtime
actual adaptive node/memory measurements are recorded below (from
`logs/historical-city-task05/runtime/octree-measurements.json`).

**Largest A4 runtime scene measurements:** 2 root groups
(4 and 3 buildings, preflight root lengths 59.42 m / 54.43 m, actual octree
root lengths 237.68 m / 108.85 m due existing `Octree::apply` expansion, live
adaptive nodes 641,689 / 673,881, reserved bytes 41,467,904 / 42,876,928, used
bytes 41,425,344 / 42,821,696); full settlement scene load 207.694 s
(including 125.725 s A2 stamping of 7 buildings and Open World terrain/field),
planning 0.735 s, renderer table 1,497,097 nodes across 8 terrain/root layers
(build 2,599 ms, publish 553 ms, 20.4% node budget, 8/32 root budget); per-view
Maximum render 4.303–10.146 s. Peak test-process RSS 69.7 MiB. These are
measured `[M]` values from `logs/historical-city-task05/runtime/` and
`logs/historical-city-task05/measurements/settlement_layout_cpu_measurements.json`.


## 11. Limitations and next task

- A4 is bounded settlement orchestration, not a complete city/capital
  generator; no automatic road generation, traffic, sidewalk renderer, bridges/
  culverts, cadastral GIS, zoning or new civic/commercial/industrial/
  education/health generators.
- Plot/block polygons are conservative planar approximations; curved frontage
  is sampled and unsafe/complex parcels are rejected rather than repaired.
- Buildings use translation + world-Y yaw at centre terrain elevation; no
  terrain-normal pitch/roll or automatic terrain-conforming foundations.
  `BuildingRequest::detailLevel` remains generator/SDF detail, not runtime
  LOD/streaming; A3.1 high-cost religious LOD/impostor work remains separate.
- Runtime evidence uses the documented RADV Maximum compatibility environment
  (`VULKAN_DISABLE_PROCEDURAL_SHADING=1 VULKAN_DISPLACEMENT=0`); Maximum
  shadows/reflections/refractions/GI/clouds and baked procedural layers remain
  enabled.
- Historical material/capability limitations from A1/A3 remain unchanged.
- Recommended next task: A3.1 building LOD/impostor/detail-tier support for
  high-operation religious models and the next A-series building/infrastructure
  expansion for complete towns (beyond bounded A4 orchestration).
