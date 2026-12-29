# Terrain-aware hydrology: watersheds, drainage, rivers, lakes and wetlands (Phase 5)

This specification defines the Phase 5 optional, scene-local, deterministic
terrain-derived hydrology contract for Open World scenes. It builds on the
shared Phase 1 `EnvironmentalField`, Phase 2 geological formation, Phase 3
vegetation density fields and Phase 4 linear features, and reuses the existing
terrain height/SDF, octree material paint, transparent water layer and water
shader paths. Dated evidence and measurements are in
[`../reports/terrain_aware_hydrology.tex`](../reports/terrain_aware_hydrology.tex);
source, tests, scripts, this specification and the handbook are authoritative
for live behaviour.

## Scope and explicit exclusions

Implemented:

- a reusable, one-public-type-per-header CPU module under
  `src/world/hydrology/` with deterministic terrain-derived hydrology over the
  existing Classic fBM, Fibonacci Curves and optional geological surfaces;
- world-space regular-grid sampling of the shared `EnvironmentalField`
  (elevation, slope, geology/soil/rock, formation metadata, static moisture) with
  configurable resolution and priority-flood depression routing (configurable
  `PreserveBasins` / `FillOnly` / `RawSinks` modes) that fills only a separate
  routing surface and never flattens stored terrain;
- deterministic D8 and multiple-flow-direction (MFD, slope^p partition)
  flow routing; a dominant D8 graph retained for connectivity, watershed ids and
  river extraction; per-cell contributing area in square metres;
- deterministic watershed/drainage-basin ids derived from seed and world-space
  root identity, independent of traversal/processing order, with upstream and
  downstream tracing;
- continuous channel initiation, Strahler stream order, descriptive channel
  classes, variable-width centerlines with downstream-monotonic elevation,
  confluences, stable segment/river ids, explicit upstream/downstream links and
  accumulation/runoff discharge proxies;
- explicit depression lakes with coherent closed shorelines, spill/water-surface
  elevations, bed depth, area, volume, outlet/closed classification and stable
  high-bit ids; no terrain carving;
- continuous water distance/proximity via deterministic multi-source Dijkstra,
  hydrological moisture, wetland suitability, flood susceptibility, wetness
  classes, drainage density, runoff potential and deterministic erosion/sediment
  *influence* fields (no terrain modification);
- geological/environmental interaction using only existing field classes and
  formation metadata (runoff, retention, channel initiation, wetland/flood,
  erosion/sediment strength and debug map);
- integration with existing water rendering: generated rivers are painted into
  the opaque terrain octree through `PaintSignedDistanceOperation` and
  `RiverPaintBrush` (the existing `RiverSurface.glsl` marker path, stored SDF
  values unchanged), driven by a precomputed corridor distance raster; generated
  lakes are stamped as static prisms into the existing transparent water octree
  layer through `SimpleBrush(1)` and `AddSignedDistanceOperation`, driven by a
  grid footprint/surface/bed raster; no new renderer, water shader, material
  mixer or terrain/octree replacement;
- road integration: hydrology soft-penalty weights on `LinearRouteRequest`
  (wetland/flood/water proximity/channel crossing) and
  `HydrologyField::analyzeLinearFeatures()` diagnostic channel/lake crossings
  and flood/wetland/channel lengths; no bridge/culvert engineering;
- vegetation integration: hydrology moisture/water-proximity weighting,
  non-negative wetland/riparian affinity boost and exposed-channel/open-water
  suppression in `VegetationDensityField` through the existing density
  architecture and profile catalog;
- scene-local Open World configuration/settings codec, load order, builder
  accessor, widget controls, 13-channel CPU debug preview with sample readout
  and drainage tracing, offline maps for both generators, CPU tests and a CPU
  benchmark;
- disabled-by-default parity: disabling hydrology builds no field, attaches no
  hydrology channels, paints no generated rivers/lakes and leaves existing
  terrain/SDF/materials/water/vegetation/route behavior unchanged.

Phase 8 optionally supplies `HydrologyRunoffInput` (normalized rainfall runoff,
snowmelt runoff and soil moisture) from `ClimateField`; `HydrologyField` may
consume that grid to modulate existing runoff/channel/erosion influence fields
without changing the hydrology algorithm or adding feedback. With no input
grid the Phase 5 behavior is exact.

Explicitly excluded: any full fluid/Navier-Stokes or live hydraulic simulation,
groundwater/well/aquifer modelling, full climate/precipitation/seasonal or
weather-coupled water simulation (Phase 8 provides a static deterministic runoff
input only), full hydraulic erosion/sediment transport or
terrain modification, dynamic flooding/storm surge, ocean/tide/ planetary
models, traffic, complete bridge/culvert/engineering design, and any replacement
water/terrain/octree/vegetation renderer. Hydrology is static terrain-derived
analysis and explicit water-body representation, not a physical water
simulation.

## Module and ownership

All new public types follow the one-public-type-per-header rule:

| File | Public type / role |
|---|---|
| `HydrologyFlowAlgorithm.hpp/.cpp` | `HydrologyFlowAlgorithm` (`D8`, `Mfd`), names and parser. |
| `HydrologyDepressionMode.hpp/.cpp` | `HydrologyDepressionMode` (`PreserveBasins`, `FillOnly`, `RawSinks`), names and parser. |
| `HydrologyFlowDirection.hpp/.cpp` | `HydrologyFlowDirection` (`East`..`NorthEast`, `Outlet`), names and grid offsets (`x` east, `z` south). |
| `HydrologyChannelClass.hpp/.cpp` | `HydrologyChannelClass` (`HeadwaterStream`, `Stream`, `Tributary`, `River`, `MainRiver`). |
| `HydrologyLakeClass.hpp/.cpp` | `HydrologyLakeClass` (`Pond`, `Lake`, `ClosedBasin`). |
| `HydrologyWetnessClass.hpp/.cpp` | `HydrologyWetnessClass` (`Dry`, `MoistRiparian`, `FloodProne`, `Wetland`, `OpenWater`). |
| `HydrologyConfig.hpp/.cpp` | Scene-local configuration, ranges/sanitize and deterministic JSON codec. |
| `HydrologySample.hpp` | World-space hydrology sample POD (fields, ids, classes, flags, units documented inline). |
| `HydrologyRiverPoint.hpp` | One river centerline arc-length sample (position XZ, elevation, width, accumulation/discharge proxies, slope, confluence factor). |
| `HydrologyRiverSegment.hpp` | Connected river segment with stable id, watershed/river/basin ids, endpoints, Strahler order/class, upstream/downstream id lists, sampled points, length/widths/slope/upstream area/flow strength. |
| `HydrologyLake.hpp` | Explicit lake/depression record with stable id, watershed/basin ids, outlet cell/segment, class, center, spill/water-surface/min-bed elevations, max depth, area, volume, closed flag and closed shoreline ring. |
| `HydrologyRoadImpact.hpp` | Diagnostic road/path interaction summary (channel/lake crossings, flood/wetland/channel lengths, sampled length/points). |
| `HydrologyField.hpp/.cpp` | CPU-baked deterministic hydrology field: constructor/build, O(1) `sample()`/`sampleCell()`, `traceDownstream()`/`traceUpstream()`, river/lake accessors by id, counts, `memoryBytes()`. |
| `HydrologyRoadInteraction.cpp` | `HydrologyField::analyzeLinearFeatures()` over existing `LinearFeatureNetwork`. |
| `HydrologyWaterStamp.hpp/.cpp` | River marker paint and lake transparent prism stamping helpers reusing existing octree/brush operations. |

Integration files: `EnvironmentProperty` bits 17..24 (`FlowDirection`,
`FlowAccumulation`, `Watershed`, `ChannelPotential`, `WaterProximity`,
`HydrologyMoisture`, `FloodWetland`, `ErosionPotential`), `EnvironmentFieldSample`
nested `HydrologySample hydrology` + `bool hydrologyAvailable`,
`EnvironmentalField::attachHydrologyField()`/`hydrologyField()` and cache
invalidation, `LinearRouteRequest` hydrology weights/codec and
`LinearRoutePlanner` costs/diagnostics, `VegetationDensityField`/
`VegetationDensitySample` riparian/channel handling, `OpenWorldTerrainSettings`
`hydrology` block under `terrainConfiguration.hydrology`,
`SceneContentBuilder::hydrologyField()`, `OpenWorldTerrain` load order/paint/
stamp/logs, `MyApp` widget pointer sync, active-material displacement gating fix and
`OpenWorldTerrainWidget` controls and 13-channel debug preview. Existing `RoadSpline`/`RoadDistanceFunction`/
`PaintSignedDistanceOperation`/`RiverPaintBrush`/`RiverSurface.glsl` and the
transparent water renderer/layer are reused; no new GPU resource, binding,
shader, material or renderer is added.

## Configuration defaults and sanitized ranges

`HydrologyConfig::sanitize()` is idempotent:

| Field | Default | Sanitized range / rule |
|---|---|---|
| `enabled` | `false` | gate for Open World field build, attachment, paint/stamp and route/vegetation effects |
| `seed` | `0x48594452` | any `uint32_t`; hashes stable watershed/lake/river ids only |
| `resolutionMeters` | `32` m | finite, clamped `[8, 128]` m |
| `flowAlgorithm` | `D8` | invalid -> `D8`; `Mfd` splits accumulation while keeping dominant D8 connectivity |
| `depressionMode` | `PreserveBasins` | invalid -> `PreserveBasins`; alternatives `FillOnly`, `RawSinks` |
| `flowExponent` | `4.0` | clamped `[1, 16]` (MFD `slope^p` weight exponent) |
| `minChannelContributingAreaMeters2` | `300000` m² | clamped `[1000, 1e10]` m² |
| `headwaterThreshold` | `0.35` | clamped `[0.01, 1]` fraction of minimum channel area |
| `riverWidthScale` | `1.0` | clamped `[0.05, 10]` |
| `riverWidthGrowth` | `0.5` | clamped `[0.05, 2]` |
| `headwaterWidthMeters` | `4.0` m | clamped `[0.25, 64]` m |
| `minRiverWidthMeters` | `3.0` m | clamped `[0.1, 64]` m |
| `maxRiverWidthMeters` | `80.0` m | clamped `[minRiverWidthMeters, 512]` m |
| `confluenceWidening` | `0.25` | clamped `[0, 2]` multiplier addition at confluences |
| `lakeSensitivity` | `0.5` | clamped `[0, 1]`; higher lowers min depth/area thresholds |
| `wetlandSensitivity` | `0.5` | clamped `[0, 1]`; scales continuous wetland suitability |
| `moistureInfluenceDistance` | `200` m | clamped `[10, 5000]` m; exponential water-proximity falloff |
| `geologicalInfluenceStrength` | `0.6` | clamped `[0, 1]`; modulates runoff/retention/channel/wetland/erosion |
| `erosionInfluenceStrength` | `0.5` | clamped `[0, 1]`; scales erosion/sediment influence fields |
| `coastalMarginMeters` | `0.5` m | clamped `[0, 100]` m; cells at/below water level+margin mark ocean |
| `paintRivers` | `true` | river marker paint gate |
| `stampLakes` | `true` | lake transparent prism stamp gate |
| `maxRenderedLakes` | `24` | clamped `<= 512`; largest-area lakes stamped |
| `maxPaintedRiverSegments` | `256` | clamped `<= 2048`; largest-upstream-area segments painted |

The `.vkscene` codec reads optional `terrainConfiguration.hydrology` members
over defaults, sanitizes, and writes the deterministic block; absent blocks
keep `enabled=false`. Enum names are parsed case-insensitively through the
shared name helpers (`d8`/`mfd`, `preserve-basins`/`fill-only`/`raw-sinks`).

## Terrain sampling and priority-flood routing

`HydrologyField` bakes a regular world-space grid from the constructor's
`HeightFunction` and bounds using `resolutionMeters`:
`cols = max(2, ceil(width/step)+1)`, `rows = max(2, ceil(depth/step)+1)`,
grid nodes at `bounds.min + (col,row)*step`. Terrain heights come from the
terrain argument (the world surface of record). When an `EnvironmentalField` is
supplied and valid, each node also requests `Elevation|Slope|Curvature|
RidgeValley|GeologicalClass|RockExposure|RockHardness|SoilClass|SoilDepth|
Moisture|FormationClass|FormationStructure`; the field contributes slope,
valley score, curvature, rock exposure/hardness, soil class/depth, formation
class/structure and base moisture but never overrides terrain heights. Without
an environment field, slope is computed from grid central differences and
geology/soil defaults are used. Ocean cells are `height <= waterLevel +
coastalMarginMeters`.

Depression handling:

- `PreserveBasins` (default) and `FillOnly` run a deterministic 8-neighbour
  priority flood seeded from all boundary cells (`filled = boundary height`,
  `spill = boundary height`), popping the lowest `(filled, cellIndex)` and
  filling unvisited neighbours with `filled = max(h, filled(cur)+epsilon)`,
  `spill = spill(cur)` if `h <= filled(cur)`, otherwise `h`; `epsilon = 1e-4`.
  `heights_` and the sampled terrain are never flattened. `PreserveBasins` keeps
  deep/flat depressions as explicit lake/flood/wetland candidates;
  `FillOnly` routes depressions with the filled surface but emits no lake
  bodies. Priority-flood epsilons route flat interiors deterministically toward
  the lowest boundary/outlet without arbitrary flat flattening.
- `RawSinks` skips priority flood (`filled = spill = heights`); interior cells
  with no downhill neighbour are terminal outlets; cells draining to such a
  sink are marked closed-basin cells (`closedBasinCellCount`) and no lake
  bodies are created.

Flow routing:

- Dominant D8 direction on the routing surface chooses the steepest
  `filledDrop/distance` downhill neighbour (8-neighbour distances `step` and
  `step*sqrt(2)`, tie-break lower cell index), encoding `HydrologyFlowDirection`;
  boundary cells or cells without a downhill neighbour above
  `flowDeltaEpsilon = 1e-6` are `Outlet` with invalid downstream.
- `D8` accumulation starts with one cell area (`step²`) per cell and sends full
  accumulation to the dominant neighbour in upstream-to-downstream order.
- `Mfd` sends accumulation fractionally to every strictly downhill neighbour
  weighted by `slope^flowExponent` (normalised), while retaining the dominant D8
  neighbour for watershed/river connectivity and tracing. Upstream/downstream
  order is the reverse/forward priority-flood pop order (raw sinks use sorted
  heights).

## Watersheds, drainage basins and tracing

Root cells are all cells with invalid downstream (map-boundary outlets and raw
interior sinks), sorted by cell index. Each root gets a stable 32-bit id by
hashing its world-space XZ position (16 sub-metre fixed-point bits) and seed
with a SplitMix64 cascade (`0x5741544552534845` salt), with deterministic
collision probing in sorted root order; no processing-order dependence exists.
The id is propagated downstream-to-upstream through the dominant graph for both
D8 and MFD, so opposing sides of a ridge feeding different outlets receive
different watershed ids. Lakes override `drainageBasinId` of their cells with
the lake's high-bit id while retaining watershed membership. `sample()` returns
nearest-cell discrete ids and bilinear continuous fields; `traceDownstream()`
follows the dominant graph to an outlet/sink/boundary (reporting boundary
reach only for map boundary), and `traceUpstream()` collects deterministic BFS
cells that drain into the sample cell. Both are capped by caller steps/cells
and never mutate the field.

## Lake identification, shorelines and static surfaces

With `PreserveBasins`, candidate cells are non-ocean cells with
`lakeDepth = spill - height >= minLakeDepth`, where
`minLakeDepth = mix(2.0, 0.25, lakeSensitivity)` m. 4-connected components with
`area >= minLakeArea = mix(150000, 5000, lakeSensitivity)` m² and at least two
cells become `HydrologyLake` records in deterministic row-major component order:

- `spillLevel = max(spill)` over cells, `minBed = min(height)`,
  `maxDepth = spillLevel - minBed`,
  `waterSurfaceElevation = max(minBed+0.01, spillLevel - min(0.10,
  0.20*maxDepth))`, `volume = sum(max(0, surface - height) * cellArea)`,
  `area = cellCount * cellArea`, `center` = world XZ centroid;
- stable high-bit id (`0x80000000 | hash`) from center position + seed, salt
  `0x4C414B4521`; deterministic collision handling; `watershedId` from a lake
  cell; `drainageBasinId = lake id` on all lake cells;
- `shoreline` is the largest closed loop of cell-edge lattice segments in world
  metres (first point not repeated), built deterministically from grid cell
  boundaries; it is a closed non-self-overlapping outer ring;
- `outletCell` is the lowest-filled non-lake neighbour (tie lower index);
  `closedBasin` is true when there is no strictly descending original-terrain
  path from the outlet to the map boundary; `lakeClass` is `ClosedBasin` for
  closed depressions, else `Lake` for large lakes (`area >= 2.5*minLakeArea`)
  and `Pond` otherwise;
- `outletSegmentId` follows the downstream graph from the outlet to the first
  channel segment (not crossing into another lake).

`FillOnly` and `RawSinks` emit no lakes. The original terrain elevations are
always preserved; lakes/wetlands are data plus thin water-layer prisms, not
carved terrain. `HydrologyWetnessClass::OpenWater` is assigned to lake, channel
and ocean cells.

## Channels, river network, widths and confluences

Channel initiation uses contributing area, slope, valley/curvature, runoff and
headwater signal. With `minArea` and effective ratio
`areaRatio = accumulation/minArea * (0.55 + 0.45*runoff)`:

- `areaTerm = smoothstep(0.65,1.25,areaRatio)`;
- `slopeTerm = smoothstep(0.01,0.25,slope)`;
- `valleyTerm = clamp(0.5 + 0.5*clamp(valleyScore + 0.35*curvature))`;
- `headAreaTerm = smoothstep(0.8*headwaterThreshold, 1.4*headwaterThreshold,
  areaRatio)`;
- `headwaterSignal = headAreaTerm * clamp(0.35 + 0.5*slopeTerm +
  0.15*valleyTerm)`;
- `channelPotential = clamp(0.65*areaTerm*(0.65 + 0.2*slopeTerm +
  0.15*runoff) + 0.35*headwaterSignal*(0.75 + 0.25*slopeTerm))`.

A cell initiates when potential >= 0.50, effective ratio >= 1, or headwater
signal >= 0.5 with slope >= 0.25 and valley >= 0.55; lake/ocean cells never
initiate. Downstream continuity propagates channel membership through non-lake/
non-ocean cells until a lake, sea or outlet, so initiated channels never stop
arbitrarily in the interior. Strahler order is accumulated on the channel
graph; channel class maps order/area (`HeadwaterStream`, `Stream`, `Tributary`,
`River`, `MainRiver`). River width:

`w = clamp(minWidth + riverWidthScale * headwaterWidthMeters *
pow(max(accumulation/minArea,1), riverWidthGrowth), minWidth, maxWidth)`,
then `w *= 1 + confluenceWidening` (clamped to `maxWidth`) where the cell has
>= 2 channel upstream neighbours. Widths are deterministic, continuous,
bounded, size-consistent and independent of processing order; widths are
stored per cell and sampled in river centerline points.

Segments are extracted from cells with source/junction starts (not exactly one
upstream channel) along single-upstream downstream paths until a junction,
lake/sea or outlet; degenerate one-cell dangling channels are kept as channel
members but emit no zero-length segment. Each segment is smoothed by the
existing `LinearFeatureCurve` (Catmull-Rom/Hermite) with per-control widths from
the channel widths and sampled at up to 128 points (arc-length spacing,
elevation from terrain and clamped monotonic non-increasing downstream, slope,
accumulation, runoff discharge proxy `accumulation*runoff`, confluence widening
factor). Stable segment id combines seed and endpoint world hashes + watershed
id + salt `0x5249564552534547`; `riverId = watershedId` for channel cells;
`receivingRiverId` is propagated through the dominant graph; `upstreamSegmentIds`
and `downstreamSegmentIds` are linked once with reciprocal validation.
`relativeFlowStrength` is a log-normalised accumulation proxy, not calibrated
flow.

## Water distance, moisture, wetlands, flood and geology

Multi-source Dijkstra over the 8-neighbour grid starts at zero distance from
ocean, lake and channel cells; deterministic tie-breaking by cell index; distance
is in metres (unreachable/no-water fallback diagonal map span).
`waterProximity = exp(-distance/moistureInfluenceDistance)`; water cells are 1.
A 5x5 integral-window channel coverage gives `drainageDensity` in `[0,1]`.

Continuous influence fields (all `[0,1]`, deterministic approximations, not
simulated water):

- `flat = 1 - smoothstep(0.02, 0.20, slope)`;
- `depressionRetention = preserveLakes ? clamp(lakeDepth/2.5) * flat : 0`;
- `wetRaw = clamp(0.35*flat*prox + 0.25*flat*retention + 0.20*prox*
  clamp(accum/(2*minArea)) + 0.20*depressionRetention)`;
- `wetlandSuitability = clamp(wetRaw * (0.55 + 0.90*wetlandSensitivity))`;
- `floodSusceptibility = clamp((0.55*prox + 0.25*flat)*(0.40+0.60*prox) +
  0.20*flat*accumNorm + 0.10*depressionRetention)`;
- `hydrologyMoisture = waterBody ? 1 : clamp(0.45*baseMoisture +
  0.35*prox + 0.20*wetlandSuitability)`;
- `runoffPotential` uses `1 - rawInfiltration` where rawInfiltration combines
  soil class/depth, geological class and formation retention, mixed with a 0.75
  default by `geologicalInfluenceStrength`;
- `erosionPotential = clamp(pow(accumNorm,0.55) * clamp(slope) *
  clamp(runoff) * clamp(1 - 0.60*geologicalStrength*rockHardness) *
  (0.25 + 0.75*erosionInfluenceStrength))`;
- `sedimentPotential = clamp(accumNorm * flat * (0.45 + 0.55*wetland) *
  (0.25 + 0.75*erosionInfluenceStrength))`.

Wetness class is `OpenWater` for water bodies; else `Wetland` if wetland >= 0.60,
`FloodProne` if flood >= 0.55, `MoistRiparian` if proximity >= 0.25 or moisture
>= 0.55, otherwise `Dry`. Erosion/sediment are influence channels only; the
terrain and stored SDF are never modified.

## EnvironmentalField, road and vegetation integration

`EnvironmentProperty::All` now includes bits 17..24:
`FlowDirection=1<<17`, `FlowAccumulation=1<<18`, `Watershed=1<<19`,
`ChannelPotential=1<<20`, `WaterProximity=1<<21`, `HydrologyMoisture=1<<22`,
`FloodWetland=1<<23`, `ErosionPotential=1<<24` (bits 25..31 remain reserved).
`EnvironmentFieldSample` carries POD `HydrologySample hydrology` and
`bool hydrologyAvailable` and remains trivially copyable/standard layout.
`EnvironmentalField::attachHydrologyField(shared_ptr<const HydrologyField>)`
installs an already-baked field and clears the exact-point cache (counters
reset); null detaches. Sampling hydrology adds **zero** terrain height queries
(shared 9-call maximum stencil for `All` is unchanged; selective hydrology
requests serve from the O(1) grid); non-hydrology selective masks skip
hydrology. Without an attached field samples return neutral defaults with
`hydrologyAvailable=false` and parity of existing values.

`LinearRouteRequest` gains `wetlandWeight=1.5`, `floodWeight=1.2`,
`waterProximityWeight=0.8`, `channelCrossingWeight=0.9` (sanitized `[0,20]`,
JSON round-trip). `LinearRoutePlanner::evaluateCell()` requests hydrology
channels and, only when `sample.hydrologyAvailable`, adds
`wetlandWeight*wetlandSuitability + floodWeight*floodSusceptibility +
waterProximityWeight*waterProximity + channelCrossingWeight` on channel/lake
cells, and fills `LinearRouteCellSample` hydrology diagnostics. No hydrology
field means exactly zero extra cost. `HydrologyField::analyzeLinearFeatures()`
samples each `LinearFeatureNetwork` curve at `max(4, min(step*0.5, 16))` m and
reports channel/lake crossings (state transitions), flood/wetland/channel and
total sampled lengths and point count; it is diagnostic only (no bridges/
culverts).

`VegetationDensitySample` gains `hydrologyMoisture`, `wetlandSuitability`,
`floodSusceptibility`, `waterDistanceMeters`, `channelExposure`,
`hydrologyActive`. With an attached hydrology field, `VegetationDensityField`
uses max of terrain-based and hydrology water proximity, blends
`max(moisture, 0.45*moisture + 0.55*hydrologyMoisture)`, multiplies
environmental suitability for moisture/water-preferring profiles by a
non-negative affinity boost `1 + wetlandAffinity *
clamp(0.45*wetlandSuitability + 0.15*hydrologyMoisture)` (where
`wetlandAffinity = clamp((moisturePreference-0.5)/0.5) *
clamp((waterProximityPreference-0.5)/0.5)`, 0 for dry-upland profiles), and
applies `channelSuppression = 0` on lake/ocean cells and `0.05` on exposed
channel cells (`channelExposure=1` when channelMember and not lake/ocean) to
intrinsic density. Wetland/riparian species therefore increase near water and
drainage corridors stay clear of inappropriate upland vegetation; without
hydrology the former behavior is exact.

## Existing-water rendering reuse

`HydrologyWaterStamp.hpp/.cpp` adds no renderer or shader:

- `paintHydrologyRivers()` selects the largest-upstream-area river segments up
  to `maxPaintedRiverSegments`, rasterizes their centerline/width footprint
  into a conservative 2D signed-distance grid (`step = max(4 m, tile/2)`) with
  a coarse occupancy mask, and runs one existing `PaintSignedDistanceOperation`
  apply with `RiverPaintBrush` into the opaque terrain octree at
  `min(terrainTileSize, 16 m)` tile. Base terrain material and HSV marker
  (`(-720,4,4)`) behavior are preserved; stored terrain SDF values are
  bit-unchanged; the existing `RiverSurface.glsl` marker path provides visible
  flowing water. The grid-driven corridor raster replaced slower per-ribbon
  spline/capsule evaluation after profiling (see report).
- `stampHydrologyLakes()` selects up to `maxRenderedLakes` largest lakes,
  scanline-fills their shorelines into a 2D footprint grid storing water
  surface and bed elevations, builds a prism signed-distance raster
  (`max(2D signed distance, vertical distance to [bed,surface])`), and runs
  one existing `AddSignedDistanceOperation` apply with `SimpleBrush(1)` into
  the existing transparent water octree layer at
  `clamp(max(terrainTileSize, cellStep), 8, 32)` m tile. The existing water
  renderer shades the compiled prisms; terrain is not carved or flattened.
- Both helpers honour paint/stamp gates and caps; disabled or zero-budget
  configs return 0 and leave the layer untouched. The legacy OSM water stamp
  path remains unchanged. Existing `RoadDistanceFunction` bounding-sphere
  coverage metadata/check was corrected conservatively for composited shapes
  without changing its distance function or legacy painting results.

## Open World load order, controls and debug tools

`OpenWorldTerrainSettings` embeds `HydrologyConfig hydrology` (default
disabled) serialized under `terrainConfiguration.hydrology`;
`SceneContentBuilder::hydrologyField()` exposes the applied field.
`OpenWorldTerrain::loadScene()` load order:

1. selected Classic fBM / Fibonacci surface;
2. optional Phase 2 `GeologicalTerrainSurface`;
3. if linear features request routes, build pre-road `EnvironmentalField`;
   when hydrology enabled also bake a pre-road `HydrologyField` and attach it
   to that field before resolving route requests (so routes avoid predicted
   wet/flood-prone/channel cells);
4. build `LinearFeatureNetwork` and optional `RoadModifiedTerrainSurface`;
5. build final mutable `EnvironmentalField` over the final surface (forced when
   hydrology enabled; cache 8192 if zero); bake final `HydrologyField` from the
   final surface and attach it to the field (clears cache), log cells/step/
   channel/segment/lake/closed counts/memory/build time and road interaction;
6. build optional `VegetationDensityField` from the final field; stamp terrain;
   paint road features; paint generated hydrology rivers; stamp sea water slab;
   stamp generated hydrology lake prisms; build forest with the density field.

Disabled hydrology performs none of the hydro build/attach/paint/stamp steps and
logs no hydrology lines; existing fields, surfaces, water and vegetation paths
are unchanged. `MyApp::syncOpenWorldTerrainWidget()` passes the applied
hydrology field pointer to the widget (null outside Open World). The widget's
**Terrain-Aware Hydrology (Phase 5)** section exposes enabled, grid resolution,
flow algorithm + MFD exponent, depression mode, min channel area, headwater
threshold, river width scale/growth/headwater/min/max/confluence widening,
lake/wetland sensitivity, moisture distance, geological/erosion influence,
paint/stamp toggles, max painted segments/max rendered lakes, a 13-mode debug
map (elevation, flow direction, flow accumulation, drainage basins, watershed
boundaries, channel initiation potential, river/lake network, river width,
lake depressions and shorelines, wetland suitability, moisture influence,
flood susceptibility, geological drainage influence = geology-modulated
runoff), applied-field readout at world X/Z and downstream/upstream trace
status. The preview is cached CPU/ImGui and never regenerates per frame.

Offline fixture `tests/hydrology_debug_maps.cpp`
(`scripts/generate_hydrology_maps.sh`) builds Classic and Fibonacci surfaces
with geological formation/environmental field and writes all 13 384×384
PPM/PNG maps plus `summary.json` for each generator under
`logs/terrain-aware-hydrology/debug-maps/`.

## Determinism, chunks/LOD, locality and rebuilds

The hydrology grid is world-space and independent of chunk/LOD/render traversal;
all queries are O(1) bilinear/nearest lookups or bounded graph traces. Root
ids, lake/segment ids, component scan order, Dijkstra tie-break, priority-queue
tie-break, Strahler/segment extraction order are deterministic; tests verify
rebuild determinism, query-order independence, D8/MFD shared dominant ids,
negative coordinates (origin `-10,000,-8,000` m) and large coordinates
(`120,000,160,000` m) with translation-invariant routing (env-free). Terrain
changes require rebaking the field (the Open World rebuild path builds a new
field and attaches it; attachment clears the shared environmental cache); there
is no partial/incremental hydrology grid update yet. The benchmark records the
deterministic full rebake cost after a local terrain change (`1.45 ms` synthetic
32 m grid). No per-frame regeneration or GPU resources exist.

## Diagnostics, tests, benchmarks and measurements

- `scripts/test_hydrology_field.sh` builds/runs two CPU suites:
  `tests/hydrology_field_test.cpp` (135 checks) covering config/codec/
  sanitize/scene-local settings, disabled parity, EnvironmentalField attach/
  selective masks/cache invalidation/zero extra height queries, D8/MFD/priority-
  flood/flat/raw behavior, inclined plane, radial mountain, ridge-bounded
  valley, closed depression preserve/fill/raw + lake sensitivity, joining
  tributaries confluence/links/monotonic elevations/width clamps, flat basin
  with outlet, multiple watersheds/ridge divide, geological/runoff/wetland/
  flood/erosion/moisture distance response, negative/large coords/seed
  determinism/order independence/terrain-change cache invalidation, road route
  weights/diagnostics/crossing/wet-road impact and vegetation wetland boost/
  channel/open-water suppression; and `tests/hydrology_water_stamp_test.cpp`
  (15 checks) covering actual opaque river marker paint (SDF unchanged, base
  material preserved, deterministic repeat, disabled/cap), actual transparent
  lake prism stamping (surface/bounds, disabled/cap) and reuse contracts.
- Regressions re-run green: Phase 1 environmental field 121, Phase 2 formation
  66, Phase 3 vegetation 76, Phase 4 linear features 136, Fibonacci terrain 322,
  scene documents 426, river surface 152, Open World water 14, tree botanical
  895, tree documents 2071, octree paint refinement 18; zero-warning
  `make -j8 debug`.
- `scripts/bench_hydrology.sh` (`tests/hydrology_benchmark.cpp`) measures
  resolution sweep (16/32/64 m), environment integration overhead, bowl D8/MFD/
  preserve/fill/raw modes, local-change rebuild, sample/env/route/trace query
  latencies, memory, road impact/vegetation overhead and both 8.192 km
  generators at 32 m (plus 64 m comparison), writing
  `logs/terrain-aware-hydrology/measurement/hydrology_benchmark.json`.
- `scripts/generate_hydrology_maps.sh` writes both-generator 13-map debug
  fixtures under `logs/terrain-aware-hydrology/debug-maps/`.
- Maximum-mode (`VULKAN_GRAPHICS_QUALITY=maximum`, `VULKAN_HIDE_UI=1`,
  `VULKAN_BENCH_EXIT_AFTER=1`) Open World scene copies for Classic/Fibonacci
  enabled/disabled under `logs/terrain-aware-hydrology/runtime/` exit 0 with
  zero validation errors/VUIDs and enabled logs show hydrology field/road
  interaction/river paint/lake stamp lines.

### Fresh measured summary (AMD Ryzen 9 6900HX, g++ `-O2`, 28 December 2026; host-dependent)

- Synthetic 2048×2048 m rolling terrain resolution sweep: 16 m = 16,641 cells /
  5.50 ms / 1,614,148 B / 512 watersheds / 100 channel cells / 8 river segments
  / 3 lakes; 32 m = 4,225 / 1.43 ms / 415,132 B / 256 / 46 / 7 / 3; 64 m =
  1,089 / 0.37 ms / 110,144 B / 128 / 25 / 4 / 3. Env-field build 2.90 ms vs
  1.43 ms without env field; sample 49 ns, env+hydrology sample 493 ns, route
  cell 1,010 ns, downstream trace 66 ns; bowl preserve/MFD/fill/raw
  1.32/1.49/1.27/1.27 ms with lakes 1/—/0/0 and closed cells 2,765/—/0/3,969;
  local-change rebake 1.45 ms; process peak RSS 29,420 KiB.
- Open World 8.192 km at 32 m (benchmark env without formation wrapper, min
  channel area 120,000 m²): Classic 66,049 cells / 160.8 ms (64 m 60.0 ms) /
  1,780 channels / 250 segments / 2 lakes / 59.6 km river length / 6.52 MB;
  Fibonacci 66,049 / 100.0 ms (64 m 22.9 ms) / 1,495 channels / 227 segments /
  17 lakes / 9.43 km² lake area / 50.3 km river / 6.53 MB; both deterministic.
  Sample query 216/135 ns, route cell 983/793 ns, vegetation query 1,320/1,292
  ns, road interaction 0.116/0.131 ms.
- Maximum runtime scene integrated build (formation refinement 2, linear
  features + road grid, default 300,000 m² min channel area; fresh final run):
  Classic 66,049 cells / 766 channels / 99 segments / 2 lakes / 236 closed cells
  / 6.42 MB in 6.44 s; river paint 99 ribbons 1.71 s; 2 lake prisms 0.16 s.
  Fibonacci 66,049 / 707 / 91 / 17 lakes / 7,526 closed / 6.45 MB in 0.59 s;
  river paint 1.91 s; 17 lake prisms 1.83 s. Duration includes full
  environment/geological/road-wrapper height integration, not hydrology alone.
- Maximum-mode screenshot land-hole correction: SDF octree compression is
  disabled by default (`SdfCompressionConfig.enabled=false`, uncompressed/flat
  trace+shade variant, no compressed table revision), so the observed missing
  rectangular land patches were not a compression/decompression bug. The global
  material-displacement scan in `MyApp::preRenderPass()` counted every material
  table slot, including unused app-global secondary-SDF pattern catalogue slots,
  enabling `ubo.displacementEnabled` in Open World; that activated legacy
  8--32 m tessellation texture displacement on active terrain mapping materials
  and produced raymarch coverage holes. The scan now restricts displacement
  activation and its conservative bound to materials referenced by the
  published raymarch table (`activeBrushIndices` mapped to base material
  indices), so active pattern/SDF-material scenes still displace while Open
  World terrain renders complete; fresh Maximum captures are clean.

## Limitations

- Hydrology is static terrain-derived CPU analysis with deterministic
  approximations and explicit water-body records; it is not a calibrated
  hydrological model or physical water simulation (no fluid solver, groundwater,
  precipitation/climate/seasonal water balance, dynamic flood, tide, sediment
  transport or hydraulic erosion).
- Priority-flood routes depressions via a spill surface; `PreserveBasins` lake
  depth/area and closed-basin classification depend on grid resolution and the
  strictly-descending original-terrain outlet test. No nested lake hierarchy or
  breach algorithm exists.
- Watershed roots are per map-boundary outlet cell; many independent rows on a
  tilted plane can therefore produce distinct watershed ids at map boundaries.
- Riparian/vegetation responses are heuristic suitability weights and channel/
  open-water suppression in the existing density architecture, not a species
  growth/mortality model; legacy forest placement remains on its 32 m lattice.
- Generated river/lake rendering is a marker/material paint and transparent
  prism approximation at the terrain/source tile resolution (river paint min
  radius 0.75 tile; lake grid step `cellStep/2`, stamp tile up to 32 m), not a
  new water mesh or per-pixel shoreline simulation; `RiverSurface.glsl` still
  derives local flow from terrain geometric slope rather than the hydrology
  flow-direction grid.
- Road impact is diagnostic sampling (crossings/lengths), not bridge/culvert
  design; route penalties only affect planning costs when hydrology is attached
  and no water-crossing structure is generated.
- No partial/incremental hydrology update: a terrain edit triggers a full field
  rebuild through the existing deferred scene reload; attachment clears the
  environmental field cache. All later phases must preserve the static-analysis
  boundary, disabled parity, Maximum validation and docs/evidence workflow.

## Recommended next-phase prompt

Add optional storm/seasonal **dynamic surface-water and flood simulation**
over the existing Phase 5 hydrology topology (without replacing the static
terrain-derived hydrology contract): reuse the event-driven surface-water
accumulation/redistribution path and existing transparent water renderer,
inject deterministic precipitation/runoff from `HydrologyField` flow
accumulation/erosion proxies into puddles/channel storage, expose a
scene-local dynamic-water block with deterministic timestep/seed/validation,
and keep default-off parity plus Maximum-mode validation. That phase should
also consider chunk-local hydrology rebuilds and a compact quantized CPU/GPU
hydrology field for shader/water/vegetation sampling if a real GPU consumer is
required.

## Phase 11 integration

Phase 11 orchestrates this system as a named dependency-graph stage in the unified world-generation coordinator; see [`integrated-world-generation.md`](integrated-world-generation.md).


## Phase 13 dynamic extension

Phase 5 static hydrology remains the base analysis and water-renderer
integration. Phase 13 adds the optional deterministic CPU dynamic landscape
module in the same `src/world/hydrology/` folder (`HydrologyEvolutionSimulator`,
`HydrologyEvolutionField`, `HydrologyEvolvedTerrainSurface`, presets and
samples) over the existing `HydrologyField`/`ErosionField`/`GeologicalState`
stack; it extends `HydrologyChannelClass` with `Distributary` and
`HydrologyRiverPoint`/`HydrologyRiverSegment` with depth, discharge, sediment,
curvature, migration, cutoff, source and provenance fields whose defaults
preserve Phase 5 extraction. See
[`dynamic-hydrological-landscapes.md`](dynamic-hydrological-landscapes.md) for
the complete Phase 13 contract, controls, tests and limitations (no replacement
water renderer/mesh/SDF or per-frame live fluid simulation).
