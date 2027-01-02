# Historical settlement site, plot and street-front orchestration (TASK A4)

This specification defines the Vulkan-free settlement planning layer added under
`src/world/civilizations/` in TASK A4. It connects the existing terrain
`EnvironmentalField`, resolved `LinearFeatureNetwork` roads, A1 building program
(`BuildingRequest -> BuildingTypologyResolver -> BuildingGenerationResult ->
ArchitecturalPlan -> .vkmodel`), A2 placement (`BuildingPlacement` /
`BuildingRootGroup` / `BuildingMultiRootStamper`) and A3 architectural
components into deterministic bounded settlement planning. The planner is a
site/plot/street-front orchestrator, not a city simulator, road generator,
second geometry pipeline, second registry or second scene graph. It is CPU-only
and owns no `Octree`.

## 1. Public contracts and files

One public type per header (matching `.cpp` for non-trivial behaviour):

| File | Responsibility |
|---|---|
| `SettlementLayoutStrategy.hpp` | Configured geometric strategy label: `LinearVillage`, `CompactBlock`, `IrregularRural` (geometric assumptions only; not a historical-accuracy claim). |
| `SettlementBuildabilityStatus.hpp` | `Buildable`, `BuildableWithWarnings`, `Rejected` and stable names. |
| `SettlementLayoutDiagnostic.hpp/.cpp` | Structured `{severity, code, subject, message}` diagnostic and JSON codec. |
| `SettlementArea.hpp/.cpp` | Stable id, optional name, explicit simple world-XZ polygon, root seed, historical context, character, optional target density; finite/simple/non-degenerate validation without silent repair; polygon area/bounds/containment helpers; JSON codec. |
| `SettlementTypologyChoice.hpp/.cpp` | Explicit typos/style/region/period/culture/year/detail-level/weight entry for deterministic distributions; JSON codec. |
| `SettlementLayoutConfig.hpp/.cpp` | Finite-validated policy: strategy, frontage/plot sampling steps, road shoulder clearance, front/side/rear setbacks, building separation, plot frontage/depth/area/buildable area ranges, bounded irregularity fractions, terrain/rock/soil/water buildability thresholds, default detail level, spatial root grouping cell size/layer ids, explicit typology distribution. JSON codec. |
| `SettlementStreetFront.hpp/.cpp` | One usable road-side frontage interval with stable feature id/type/side, start/end arc metres, endpoints, representative tangent/outward, road width/shoulder/clearance and deterministic arc sample arrays; JSON codec. |
| `SettlementBlock.hpp/.cpp` | Stable deterministic id, area id, polygon boundary, `openEnded` flag, seed, ordered plot ids, street-front id refs, bounds, area, unallocated frontage/area and diagnostics; JSON codec. |
| `SettlementPlot.hpp/.cpp` | Stable id, block/area ids, seed, polygon boundary, frontage id/road feature id/side/arc interval/frontage length, depth, area, deterministic front tangent/outward, setbacks, conservative buildable inset polygon/area, plot terrain suitability, optional assigned site id and diagnostics; JSON codec. |
| `SettlementTerrainSuitability.hpp/.cpp` | Sample count, min/max/range elevation, max/mean slope, within-footprint normal variation, max curvature/ridge/valley scores, mean moisture, max rock exposure, min soil depth, bedrock count, hydrology availability/fallback flags, water distance/flood/wetland maxima, elevation-above-water minimum, exact `failingConstraint` and diagnostics; JSON codec. |
| `BuildingSite.hpp/.cpp` | Stable id, plot/block/area ids, complete `BuildingRequest`, world transform, footprint centre/polygon/bounds, frontage fields, site terrain suitability, setbacks/clearances, requested footprint dimensions, full recorded `BuildingGenerationResult`, optional `BuildingPlacement`, diagnostics; JSON codec (full generation plan stays in the C++ result, serialized plan summary includes status/context/program/seed/content hash/primitive count). |
| `SettlementLayoutRequest.hpp` | Borrowed `const EnvironmentalField*`, borrowed `const LinearFeatureNetwork*`, area, config, optional explicit supplied blocks and `BuildingRootBudget` (default A2 512 m cap). |
| `SettlementLayoutResult.hpp/.cpp` | Overall planner output: success/root-preflight flags, area/config snapshot, street fronts, blocks, plots, sites, A2 root groups, A2 preflight result, diagnostics, counts/unallocated totals; deterministic `toJson()` and `contentHash()` (`documentJsonHash(toJson())`). |
| `SettlementRootPartitioner.hpp/.cpp` | Deterministic spatial grouping of accepted placements into A2 `BuildingRootGroup`s based on placement world-bounds centres on a configurable world-aligned grid, stable sorted root/layer ids and A2 preflight. |
| `SettlementLayoutPlanner.hpp/.cpp` | End-to-end planner orchestrating frontage extraction, block formation, plot subdivision, terrain suitability, A1 request/generation, placement conversion/fit checks and root partition/preflight. |

No global registry, mutable global state, second scene graph, urban simulation,
road spline/evaluator, terrain sampler, material/geometry generator or octree is
introduced. Existing A1 `BuildingTypologyRegistry`/`BuildingTypologyResolver`,
A2 `BuildingPlacement`/`BuildingMultiRootStamper` and A3 components are reused.

## 2. Coordinate conventions and units

- All plan geometry uses world XZ in metres (Y-up world). `glm::dvec2` in
  planner geometry maps `x = world X`, `y = world Z`. Road feature samples and
  elevations come from `LinearFeatureNetwork`/`EnvironmentalField`; no second
  height or road evaluator exists.
- Polygon boundaries are ordered closed simple polygons with the final vertex
  implicitly connected to the first (no duplicated closing vertex). Area/block
  validation checks finite coordinates, non-zero-length edges, simple
  non-self-intersecting edges, non-zero area and rejects malformed input
  explicitly.
- A street front's `side` is `+1` for the road curve's right lateral/outward
  direction and `-1` for its left side (using the network's `lateral` vector).
  `outward` always points from the road into the usable plot land;
  `tangent` is the local road direction in XZ.
- A building's main facade faces the street, i.e. local facade direction maps
  to `-plot.frontOutward`. The local facade direction is inferred from the
  generated plan's exterior openings: `main-portal` (or first ground-floor door
  or exterior opening) wall side, with residential `South` = local `+Z`,
  `North` = `-Z`, `East` = `+X`, `West` = `-X`; if a plan has no exterior
  opening, local `+Z` is assumed and a `front-direction-assumed` warning is
  recorded. No pitch, roll, scale or affine is produced; placement transforms
  are A2 translation metres + world-Y yaw radians only and never rotate to
  terrain normals.
- Plot/building placement translation `y` is the EnvironmentalField elevation
  at the footprint centre. Sloping sites are handled by sampling and
  rejection/warning until a separate terrain-conforming building contract
  exists.
- Config units are documented in `SettlementLayoutConfig.hpp`: metres for
  lengths/clearances/setbacks/sampling steps, dimensionless rise/run for slope
  ratios, degrees for normal variation, integer repeat counts for typology
  weights, `-1` for "keep existing generator default" detail level.

## 3. Settlement area and block contracts

`SettlementArea::validate()` rejects an empty id, invalid target density,
non-finite vertices, fewer than three vertices, zero-length edges, collinear
backtracking/self-intersecting polygons and zero/degenerate area; it never
repairs the input. The planner additionally rejects an area outside the
`EnvironmentalField::bounds()` or (when a valid network exists) outside the
`LinearFeatureNetwork::mapBounds()`.

Blocks are either:

1. **Explicit supplied blocks** (`SettlementLayoutRequest::suppliedBlocks`):
   polygon boundary is validated simple/non-degenerate and contained in the
   settlement area (vertices and edge samples); ids are generated
   deterministically when omitted and duplicate ids are rejected. `openEnded`
   is preserved from input. Explicit blocks are intended for irregular or
   compact boundaries where automatic extraction is unreliable; supplied block
   interiors are subdivided only where usable road frontage exists inside the
   block.
2. **Automatic roadside-strip blocks**: one per extracted frontage interval
   when no explicit blocks are supplied. Its boundary follows the actual
   offset frontage polyline and a rear polyline at available depth inside the
   settlement area (computed by ray/polygon exit distance, capped by
   `blockDepthMeters`, with a conservative constant-depth fallback if the
   variable strip is non-simple). The block's front edge is shifted toward the
   road by a small margin bounded by `roadShoulderClearanceMeters * 0.5`
   (0.05–0.25 m) so the chordal front polygon contains the resampled curved
   plot front line; this does not put any plot/building on the road surface or
   shoulder. Automatic blocks are marked `openEnded = true`: they are roadside
   strips and never claim road enclosure or create fake closing roads/grids.

Blocks carry stable ids (`block/<area-id>/auto-<frontIndex>` or
`block/<area-id>/explicit-<index>`), deterministic seed derived with
`BuildingSeedSubstream::derive(area.seed, "block/" + blockId)`, ordered plot
ids, street-front refs, bounds, area, unallocated frontage/area and
diagnostics.

## 4. Street-front extraction from the actual road network

Only `linearFeatureTypeIsRoad()` features are considered. For each road feature
in network index order:

- Sample the curve deterministically by road arc length at
  `frontageSampleStepMeters` (clamped 0.25–100 m, 2–4097 samples) via
  `LinearFeatureNetwork::sampleFeature(index, s, sample)`.
- At each sample, for each side `+1`/`-1`, the plot front boundary point is
  `sample.position.xz + outward * (sample.width * 0.5 + sample.shoulderWidth +
  roadShoulderClearanceMeters)` using the actual per-sample road width and
  shoulder width (variable width supported). The point is never on the road
  surface or shoulder.
- A sample-side is usable when the front point and land probes at 0.5 m,
  `minPlotDepth * 0.5` and `minPlotDepth` along `outward` are inside the
  settlement area (boundary tolerance inclusive) and the front point is not
  inside any road surface/shoulder (`LinearFeatureNetwork::closestPoint`).
- Contiguous usable runs form `SettlementStreetFront` intervals with stable id
  `front/<area-id>/<feature-id>/<right|left>/<runIndex>`, road feature index/id,
  type, side, start/end arc metres, endpoints, representative tangent/outward,
  road width/shoulder/clearance and arc sample arrays. Runs shorter than
  `minPlotFrontageMeters` are rejected with a `frontage-too-short` warning.
- Frontage is not inferred from an arbitrary nearest point: the usable side is
  explicitly checked by inward land probes and the resolution never generates
  or modifies roads (`LinearRoutePlanner` remains the only route generator).

No usable frontage produces a `no-usable-street-fronts` warning and no plots;
no road network produces the same warning and creates no fabricated roads.

## 5. Clearance, setbacks and separation

- Plot front boundary clearance: `roadHalfWidth + shoulderWidth +
  roadShoulderClearanceMeters` from the road centreline, per road sample.
- Plot buildable inset: front `frontageSetbackMeters`, side
  `sideSetbackMeters` (trimmed along the front-line distance), rear
  `rearSetbackMeters`; the conservative buildable polygon is
  `[front line offset outward by front setback over trimmed front interval] +
  [same interval at depth - rear setback reversed]` and is validated simple,
  inside the plot and above `minBuildableAreaSquareMeters`.
- Building footprint must fit entirely inside the buildable polygon (vertices,
  edge midpoints and no proper boundary crossing) and inside the plot.
- Building footprint samples (corners, edge midpoints, centre) are tested
  against every road feature with `LinearFeatureNetwork::closestPointOnFeature`:
  the footprint must be outside the road surface/shoulder and at least
  `halfWidth + shoulderWidth + roadShoulderClearanceMeters` from every road
  centreline, and (when `rejectFootprintInRoadInfluence` is true) outside
  `hit.insideInfluence` (the resolved terrain-influence corridor). Violations
  are rejected with `site-road-clearance` / `site-road-influence`.
- Footprints of accepted sites must be separated by at least
  `minBuildingSeparationMeters` (polygon overlap/distance test); violations are
  rejected with `site-building-separation`, and plots with unintended interior
  overlap are rejected with `plot-overlap`.

## 6. Terrain sampling and buildability policy

All terrain evaluation uses only `EnvironmentalField::sample(x,z,mask,sample)`
(requesting Elevation, Slope, Orientation, Curvature, RidgeValley,
RockExposure, SoilClass, SoilDepth, Moisture, WaterProximity and FloodWetland);
no duplicate height/slope implementation exists.

- Plot suitability samples the front start/mid/end, back start/mid/end, centre,
  left-mid and right-mid (9 points). Site suitability samples `frontage`,
  footprint `center`, all four footprint corners and all four edge midpoints
  (10 points). Plot policy uses `maxPlotSlopeRatio` and
  `maxPlotElevationRangeMeters`; site policy uses stricter
  `maxBuildingSlopeRatio` and `maxFootprintElevationRangeMeters`. Both apply
  the same normal variation, rock exposure, soil depth, bedrock, water-level
  and hydrology constraints.
- Recorded values: elevation min/max/range, max/mean slope, maximum normal
  deviation from the mean normal (degrees), max absolute curvature, max
  ridge/valley scores, mean moisture, max rock exposure, min soil depth,
  bedrock count, hydrology availability, minimum water distance, max flood
  susceptibility, max wetland suitability and minimum elevation above
  `EnvironmentalField::waterLevelMeters()`.
- Hard constraints (exact `failingConstraint` code + error diagnostic subject
  plot/site): `terrain-sample-failed`, `terrain-slope-exceeds`,
  `terrain-elevation-range-exceeds`, `terrain-normal-variation-exceeds`,
  `terrain-rock-exposure-exceeds`, `terrain-soil-depth-below-minimum`,
  `terrain-bedrock-soil`, `terrain-below-water-clearance`,
  `terrain-water-body`, `terrain-water-distance-below-minimum`,
  `terrain-flood-susceptibility-exceeds`,
  `terrain-wetland-suitability-exceeds`.
- Missing optional hydrology: if water policy is active and no valid
  hydrology channel is reported by the field, `hydrologyAvailable = false` and
  `waterCheckFallback = true` are recorded. With
  `requireHydrologyForWaterChecks == false` the status is
  `BuildableWithWarnings` with a `hydrology-unavailable` warning explaining that
  checks fell back to water-level clearance only (not zero risk); with
  `requireHydrologyForWaterChecks == true` the result is rejected with
  `hydrology-required-unavailable`. When hydrology is attached and available,
  samples report `hydrologyAvailable = true`, no fallback warning is emitted and
  actual water body/proximity/flood/wetland constraints are applied.
- Status is `Buildable` when no hard constraint failed and no warning exists,
  `BuildableWithWarnings` when only warnings exist, and `Rejected` on the first
  and any failing constraints; thresholds are never silently loosened.

## 7. Deterministic plot subdivision

Within each block, each associated global front is filtered to contiguous runs
where the front point is inside/on the block boundary and a land probe is
strictly inside the block. Available frontage length is measured along the
actual offset front polyline using repeated `LinearFeatureNetwork` samples.

- Starting from the run start, each plot's nominal frontage is derived from
  `targetPlotFrontageMeters` and optional `plotFrontageIrregularity` using the
  independent named substream `plot/<plot-id>/frontage`; width is clamped to
  `[minPlotFrontageMeters, maxPlotFrontageMeters]`. A valid remaining width
  inside those bounds is used as the last plot; otherwise the width is shortened
  where possible and any remainder shorter than the minimum is left
  unallocated and reported on block/result (`unallocatedFrontageMeters`,
  `unallocatedAreaSquareMeters`) instead of stretching a plot beyond bounds.
- Plot id is `plot/<block-id>/plot-<zero-padded index>`; plot seed is
  `BuildingSeedSubstream::derive(area.seed, "plot/" + plotId)`; depth
  irregularity uses the independent substream `plot/<plot-id>/depth`. There is
  no shared mutable random stream: every plot's variation depends only on its
  root area seed and stable id.
- The front boundary is sampled at `plotBoundarySampleStepMeters` (<=1 m by
  default) along the actual road arc; each front point has its own tangent,
  outward direction and width/shoulder clearance. Back points are front point +
  outward × adaptive depth. Adaptive depth is the minimum available ray-exit
  distance inside block and area across front samples minus 0.05 m, clamped by
  the configured depth range; insufficient depth rejects the interval with
  `plot-insufficient-depth`.
- The resulting polygon is validated finite/simple, inside parent block and
  settlement area (all vertices and edge midpoints), at least
  `minPlotAreaSquareMeters`, and non-overlapping with previously accepted plots
  (`plot-overlap`). Curved/irregular plots that fail simplicity, containment or
  conservative approximation are rejected with `plot-curved-frontage-invalid`
  / `plot-outside-boundary` diagnostics rather than producing overlapping or
  invalid parcels. Straight-front plots use exact shared arc endpoints; the
  planner is not cadastral-grade surveying/GIS.
- Buildable region and terrain suitability are computed as described in §5–6.
  A plot whose plot-level terrain is rejected is still reported with its
  diagnostics and `terrainSuitability.status == Rejected` and receives no site;
  plots may therefore exceed buildings.

## 8. Building sites, typology assignment and A1 integration

- The typology distribution is explicit and required in config (empty
  distribution is a config error; there is no hidden house fallback). Entries
  are expanded by positive integer `weight` into a deterministic cycle; the
  cycle offset is derived from `settlement/<area-id>` and the global plot
  ordinal, so the same inputs produce the same assignment and a sufficiently
  long frontage covers the configured mix. Every typology/style/region/period
  id is passed unchanged to the existing A1 registry/resolver; incompatible
  contexts fail explicitly.
- Site id is `<plot-id>/site`. Request seed is
  `BuildingSeedSubstream::derive(area.seed, "site/" + siteId)`;
  `BuildingRequest` carries the configured typology, style, region, period,
  culture ids, year and explicit detail level (`choice.detailLevel >= 0` else
  `config.defaultDetailLevel`; `-1` keeps existing generator config/default).
- Capability is checked through `BuildingTypologyRegistry::findTypology`:
  landscape-only/non-standalone programmes (`programId ==
  "agricultural-landscape"`, e.g. `quinta`, or a non-empty programme marked
  non-standalone) are rejected before dispatch with
  `landscape-only-typology` and never become buildings; unsupported typologies
  are dispatched to the resolver to obtain its explicit
  `UnsupportedTypology` result. No unsupported request is silently mapped to a
  house. `Supported`/`Partial`/`Unsupported` state is preserved on the recorded
  `BuildingGenerationResult`, including resolver warnings/limitations for
  `Partial` typologies.
- Each site builds a complete `BuildingRequest`, calls
  `BuildingTypologyResolver::resolve`, records the full
  `BuildingGenerationResult` (status/context/program/generator/plan/validation/
  warnings/diagnostics), rejects failed/unsupported results with
  `generation-<status-name>` plus resolver diagnostics, and converts success
  through `BuildingPlacement::fromGenerationResult` (rejecting degenerate
  footprints / conversion failures with explicit diagnostics).
- Placement seed is `BuildingSeedSubstream::derive(request.seed, "placement/" +
  siteId)`; `styleId/regionId/periodId/sourceSeed/sourceProgramId/
  sourceGeneratorId` come from the A1 result and provenance is extended with
  `settlement/<area-id>`, `plot/<plot-id>` and `front/<frontage-id>`.
- Footprint placement uses the generated plan's actual local `boundsMin/Max`
  XZ footprint, infers local facade direction (§2), computes yaw so the facade
  faces `-plot.frontOutward`, searches deterministic candidate centres in the
  plot front tangent/outward projection (front-aligned preferred, then bounded
  tangent/outward alternatives), and requires the actual footprint polygon to
  fit the buildable region, road clearance/influence checks, building
  separation checks and site terrain suitability. Failure diagnostics identify
  the exact constraint (`site-footprint-does-not-fit`, `site-road-clearance`,
  `site-road-influence`, `site-building-separation`, terrain constraint codes).

## 9. A2 spatial root grouping, preflight and ownership

`SettlementRootPartitioner::partition(placements, areaId, config, rootBudget,
groups, diagnostics, preflight)`:

- Computes each placement's actual A2 world bounds via
  `BuildingPlacement::computeWorldBounds` and maps its centre to
  `floor(center / rootGroupCellSizeMeters)` world-aligned XZ cells (no
  per-building root and no whole-town root).
- Cell groups are ordered by `(cellX, cellZ)`; placements within a group are
  ordered by stable `siteId` (tie seed/typology); each group receives root id
  `root/<area-id>/<cx>_<cz>`, a layer id from `rootLayerIds` (or
  `<rootLayerPrefix>-<index+1>` when empty), the caller's `rootBudget` copied
  verbatim, and target root/layer ids written into its placements.
- Every accepted placement appears exactly once; `rootLayerIds` exhaustion,
  invalid bounds or grouping errors fail explicitly with diagnostics.
- Groups are preflighted with `BuildingMultiRootStamper::preflight(groups)`
  (which reuses A2 `BuildingBatchStamper` bounds/root-cube/budget checks and
  `BuildingRootBudget` default 512 m `maxRootLengthMeters`). Planner diagnostics
  copy A2 errors as `root-preflight-<code>`. A budget/length rejection makes
  `result.rootPreflightSucceeded == false`; `result.success` records layout
  completion, and only `success && rootPreflightSucceeded` is publishable.
- The planner produces no `Octree`, mutates no target and sets
  `rootPreflight.anyTargetMutated == false`. The caller/world owns scene layers
  and octrees, binds `BuildingRootTarget`s (distinct octree per group) and calls
  `BuildingMultiRootStamper::stamp` only after planning/preflight succeeds.
  Stamping semantics remain A2's: deterministic non-transactional execution
  with honest partial-mutation reporting if a post-preflight runtime failure
  occurs. There is no renderer LOD/streaming/paging/residency manager in A4.

## 10. Layout strategies and historical character

Strategies are configured labels describing geometric assumptions, not
historical-accuracy claims or road generators:

- `LinearVillage`: one or more street-front strips along existing road(s),
  plots subdivided from actual frontage curvature.
- `CompactBlock`: explicit supplied block boundaries (or compact bounded
  strips) with clear street-facing plots and rear/unallocated interior; no
  invented internal roads.
- `IrregularRural`: explicit supplied irregular block boundaries (preferred
  when automatic extraction is unreliable) or automatic open-ended roadside
  strips with conservative polygon checks.

The supplied `LinearFeatureNetwork` is consumed read-only; no roads are created
where input has none.

## 11. Determinism and serialization

- Deterministic inputs (area/seed/config, terrain field/network, generation
  database) produce identical ids, ordering, geometry, seeds, diagnostics,
  `SettlementLayoutResult::toJson()` and `contentHash()`. No unordered
  iteration, pointer address or shared RNG affects output.
- Named seed derivations:
  `BuildingSeedSubstream::derive(area.seed, "settlement/" + area.id)`,
  `"block/" + block.id`, `"plot/" + plot.id`,
  `"plot/" + plot.id + "/frontage"`, `"plot/" + plot.id + "/depth"`,
  `"site/" + site.id`, and A2 placement
  `"placement/" + site.id` from the site request seed.
- `SettlementLayoutConfig`/`SettlementArea` JSON round-trip; result/site/plot/
  block/front/suitability/diagnostic JSON codecs are canonical and include the
  complete plan geometry, A1 generation summary/content hashes, placement
  transform/model hashes, A2 root groups/preflight and diagnostics. Timings and
  octree node counters are measurement data outside the deterministic plan hash.

## 12. Runtime integration and opt-in ownership

- `SceneDocumentScene.cpp` contains a small opt-in settlement hook: when a
  scene document has `sceneConfiguration.settlementLayout` (default disabled
  if absent or `enabled: false`), after the active scene builder finishes it
  borrows the builder's existing `environmentField()` and
  `linearFeatureNetwork()` (e.g. real Open World terrain/road data), runs
  `SettlementLayoutPlanner` and, only when planning and root preflight succeed,
  binds declared scene layers to `BuildingRootTarget`s and calls
  `BuildingMultiRootStamper::stamp`. It logs a summary, diagnostics, the full
  layout JSON manifest and the stamp/octree manifest.
- This hook is opt-in and not part of the normal Open World pipeline; it adds
  no terrain/road duplicate, renderer or layer redesign. Scene dynamic layers
  declare the root layers (solid), and the caller/scene owns every `Octree`.
- `scripts/capture_settlement_layout.py` creates the bounded Maximum validation
  scene under `logs/historical-city-task05/runtime/` and captures 1280x720
  frames through the production agent server `/render` path.

## 13. Performance and memory expectations

- Planning reuses `LinearFeatureNetwork` sampling, `EnvironmentalField`
  sampling, the A1 generator/resolver and A2 preflight/cost estimators; no
  duplicate spatial index or octree accounting exists.
- `BuildingRootCostEstimate` values are conservative full-octree upper bounds
  from A2, not adaptive actual node counts; actual adaptive nodes/memory are
  measured after stamping via `Octree::memoryStats()`. Large religious
  buildings are higher-cost models and remain governed by the same A2 root
  budget/preflight; a separate A3.1 LOD/impostor dependency is recorded for
  city-scale religious budgets.
- Generated settlement scale is bounded by the supplied area/road frontage and
  config; there is no city-sized default allocation.

## 14. Limitations and non-goals

- No complete procedural city/capital simulation, road generation, traffic,
  sidewalks, bridges/culverts, cadastral GIS import/export, zoning/legal rules,
  new commercial/civic/industrial/education/health generators, new building
  geometry pipeline, SDF evaluator, octree, budget system, streaming/paging/
  residency, renderer LOD/impostor, terrain-normal pitch/roll placement or
  automatic terrain-conforming foundations.
- Plot/block polygons are conservative planar approximations; curved frontage
  is approximated by sampled offset polylines and unsafe/complex parcels are
  rejected rather than repaired. Boundaries are not cadastral-grade.
- Buildings are placed with a single world translation + yaw and terrain
  elevation at their centre; sloping footprints are rejected/warned based on
  sampled slope/range/normal constraints, not conformed to terrain.
- `BuildingRequest::detailLevel` is the existing generator/SDF detail clamp; it
  is not a renderer/Octree LOD or streaming tier. A3.1 building LOD/impostor/
  detail-tier work remains separate for high-operation religious buildings at
  city scale.
- Historical style/typology capability limitations remain those of the
  historical database and A1 registry; A4 only selects configured supported/
  partial typologies and rejects unsupported/landscape-only ones.
