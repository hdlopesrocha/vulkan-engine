# Dynamic hydrological landscapes and river evolution (Phase 13)

Status: live implementation (29 December 2026). Source, tests, this
specification and the handbook are authoritative; dated evidence, benchmark
JSON, runtime logs and diagnostic maps live under
`logs/dynamic-hydrological-landscapes/` and are summarised in
[`../reports/dynamic_hydrological_landscapes.tex`](../reports/dynamic_hydrological_landscapes.tex).

## Audit, scope and explicit exclusions

The implementation was added over the existing repository state rather than as
a parallel solver/renderer replacement. The audit verified:

- existing water rendering (`WaterRenderer` transparent octree layer,
  `RiverSurface.glsl` marker path, `WaterSurface.glsl`, existing terrain
  water slab);
- Phase 5 terrain-aware hydrology (`HydrologyField`: priority-flood routing,
  D8/MFD flow, watersheds, lakes/wetlands, river network extraction and
  `HydrologyWaterStamp` paint/prism helpers);
- Phase 6 landscape evolution/erosion (`ErosionField`: hydraulic incision,
  thermal talus/multi-scale relaxation, geological weathering, sediment
  transport/accounting and `ErodedTerrainSurface` conservative SDF wrapper);
- Phase 11 World Genesis (`WorldGenerationConfig`/coordinator/data A--I stages,
  cache/cancel/progress, Classic fBM and Fibonacci terrain surfaces);
- Phase 12 geological time (`GeologicalState` layers/exposure/provenance,
  `GeologicalTimeMachine`, `GeologicalEvolvedTerrainSurface`, Stage E
  integration);
- SDF/octree conservative heightfield contract (`TerrainColumnGrid`,
  `HeightFunction`/`SignedDistanceFunction`, regional `rebuildRegion`) and
  chunk/world-space sampling conventions.

Phase 7 geological material formation remains absent (there is no
specification, report or runtime for it) and is not fabricated. Phase 13
continues to use the existing semantic `GeologicalClass`/material-key/
`SurfaceSubstrate` abstraction and the thickness-grid strata approximation from
Phase 12.

Explicit exclusions: no full 3D fluid/Navier-Stokes simulation, no ocean
circulation/tidal fluid solver, no full groundwater porous-media PDE/well/
aquifer simulation, no replacement of the existing water renderer, erosion
solver, terrain/SDF/octree system or material renderer, no per-frame geology
or water simulation, and no new GPU renderer, pass, shader, texture, binding
or buffer. Dynamics are deterministic CPU preprocessing on the existing
background scene-generation path.

## Module and data model

The new module lives flat under `src/world/hydrology/` (one public type per
header, matching `.cpp` for non-trivial behaviour):

| File | Public type / role |
|---|---|
| `HydrologyEvolutionConfig.hpp/.cpp` | Scene-local config, sanitize, bounded effective steps and JSON codec. |
| `HydrologyLandscapePreset.hpp/.cpp` | Six synthetic process presets (`MeanderingPlain`, `MountainValley`, `SedimentaryBasin`, `RiverDelta`, `CoastalShelf`, `AridCanyon`), names/keys/apply. |
| `HydrologySedimentGrain.hpp` | Grain categories Gravel/Sand/Silt/Clay and names. |
| `HydrologySedimentSample.hpp` | Concentration, transport capacity, suspended load, deposition/erosion, grain fractions and provenance sample. |
| `HydrologySedimentBudget.hpp` | Bulk-volume accounting (eroded, imported, deposited, exported, remaining suspended, balance error and process totals). |
| `HydrologyEvolutionSample.hpp` | Complete world-space dynamic sample (elevation, channel hydraulics, sediment, flood/soil/levee, groundwater/wetland, lake/delta/waterfall, provenance). |
| `HydrologyEvolutionHistoryEntry.hpp` | Compact per-step history snapshot (areas, mean depths, migration, counts, volumes). |
| `HydrologyLakeStatus.hpp` | Lake/Oxbow/Filling/Wetland/Drained/Filled status enum and names. |
| `HydrologyLakeState.hpp` | Dynamic lake/oxbow record (center/outlet/status/water level/spill/bed/depth/area/volume/sediment/inflow/outflow/shoreline migration/cells/shoreline ring). |
| `HydrologyWaterfall.hpp` | Knickpoint/waterfall record (channel/point index/position/crest/base/drop/initial drop/retreat/resistance/layer/active/formation step). |
| `HydrologyDeltaLobe.hpp` | Delta lobe record (channel/mouth/direction/radius/thickness/volume/progradation/active/formation step/initial water level/provenance/distributary ids). |
| `HydrologyEvolutionInput.hpp` | Borrowed existing climate/environment/hydrology/geological-state pointers plus existing configs and water level. |
| `HydrologyEvolutionProgress.hpp` | Progress/pause/cancel/failure snapshot. |
| `HydrologyEvolutionResult.hpp` | Immutable result (`valid`, shared field, completed steps, simulation ms, error). |
| `HydrologyEvolutionField.hpp/.cpp` | Immutable final state/sample queries/providers, channel/lake/waterfall/delta/history/budget accessors and memory accounting. |
| `HydrologyEvolutionSimulator.hpp/.cpp` | Deterministic stateful simulator with initialize/step/simulate/simulateToStep/pause/resume/reset/replay/checkpoints and result. |
| `HydrologyEvolvedTerrainSurface.hpp/.cpp` | Conservative `HeightFunction`/`SignedDistanceFunction` wrapper using one `TerrainColumnGrid`, regional rebuild and memory accounting. |
| `HydrologyEvolutionDebugChannel.hpp` | 12 diagnostic channels. |
| `HydrologyEvolutionDebugMap.hpp/.cpp` | CPU RGBA diagnostic map renderer over actual state samples. |

Existing river types were extended with default-preserving fields:
`HydrologyChannelClass::Distributary`; `HydrologyRiverPoint` depth, discharge,
sediment load and curvature; `HydrologyRiverSegment` depth, discharge, sediment
load, curvature, migration distance/per-step, cutoff count, distributary,
source region/watershed, provenance resistance.

New provider interfaces under `src/world/environment/`:
`HydrologicalLandscapeProvider` and `HydrologicalLandscapeSample`.
`HydrologyEvolutionField` implements both
`HydrologicalLandscapeProvider` and existing `ErosionSampleProvider`.

## Configuration, presets and time model

`terrainConfiguration.hydrologicalEvolution` serializes
`HydrologyEvolutionConfig`; default `enabled=false` preserves exact legacy /
Phase 5 behavior. `sanitize()` is finite-safe and idempotent:

| Field | Default | Sanitized range / rule |
|---|---|---|
| `enabled` | `false` | integration gate; simulator API can run independently |
| `seed` | `0x48594432` | `uint32_t`; seeds continuous Perlin process-rate variation |
| `resolutionMeters` | `64` m | `[8, 128]` m |
| `channelSampleSpacingMeters` | `16` m | `[2, resolutionMeters]` |
| `simulationYears` | `200` yr | `[0.25, 1e6]` |
| `timeStepYears` | `25` yr | `[0.05, simulationYears]` |
| `maxSteps` | `16` | `[1, 64]` |
| `seasonalFloodPhase` | `0` | wrapped to `[-0.5, 0.5]` |
| `regionalUpdateEnabled` | `false` | bounds gated to active cells |
| `regionMinX/MinZ/MaxX/MaxZ` | `±4096` m | `[-65536, 65536]`, min ordered before max |
| `riverMigration` | `true` | boolean |
| `migrationRate` | `1` | `[0, 8]` |
| `migrationErosionIntensity` | `1` | `[0, 8]` |
| `cutoffThresholdMeters` | `16` m | `[1, 512]` m |
| `meanderCurvatureGain` | `1` | `[0.1, 8]` |
| `erosionIntensity` | `1` | `[0, 8]` |
| `rockResistanceScale` | `1` | `[0.05, 8]` |
| `upliftRateMetersPerYear` | `0` | `[-0.01, 0.01]` m/yr |
| `waterfallSlopeThreshold` | `0.30` | `[0.02, 4]` |
| `waterfallRetreatRate` | `1` | `[0, 8]` |
| `useExistingErosionSolver` | `true` | delegates hillslope/thermal/weathering pass to `ErosionField` |
| `erosionIterationsPerStep` | `1` | `[1, 8]` |
| `sedimentTransport` | `1` | `[0, 8]` |
| `sedimentDeposition` | `1` | `[0, 8]` |
| `grainSizeSorting` | `true` | boolean |
| `grainSortingStrength` | `1` | `[0, 4]` |
| `floodFrequency` | `0.5` | `[0, 1]` |
| `floodplainDeposition` | `1` | `[0, 8]` |
| `leveeFormation` | `0.6` | `[0, 4]` |
| `floodplainSoilFormation` | `0.5` | `[0, 4]` |
| `seasonalFlooding` | `0.35` | `[0, 1]` |
| `channelCapacityScale` | `1` | `[0.05, 8]` |
| `floodDepthScale` | `1` | `[0.05, 8]` |
| `lakeEvolution` | `1` | `[0, 4]` |
| `lakeSedimentFilling` | `1` | `[0, 8]` |
| `wetlandFormation` | `0.7` | `[0, 4]` |
| `groundwaterStrength` | `1` | `[0, 4]` |
| `groundwaterDepthScale` | `1` | `[0.05, 8]` |
| `seasonalWaterTableAmplitude` | `0.35` | `[0, 4]` |
| `deltaDevelopment` | `1` | `[0, 8]` |
| `coastalRedistribution` | `0.5` | `[0, 4]` |
| `preset` | `MeanderingPlain` | invalid -> default; JSON key round-trip |

Time is canonical in years. At initialization the grid is
`cols = max(2, ceil(width/resolution)+1)`, `rows = max(2,
ceil(depth/resolution)+1)`; grids above 250,000 cells are rejected. Requested
time steps are bounded: `effectiveTimeStepYears = max(timeStepYears,
simulationYears / maxSteps)` and `effectiveStepCount = clamp(ceil(simulationYears
/ effectiveTimeStep), 1, maxSteps)`, so a 1,000-year period with a 0.01-year
request and `maxSteps=8` runs eight 125-year slices instead of millions of
tiny steps. Per-step process rates scale with
`dtScale = clamp(stepYears / 25, 0.1, 8)`; the seasonal phase advances by
`0.173` per step. Uplift raises land above the water line by
`upliftRateMetersPerYear * stepYears`; base level is the input water level
(World Genesis passes the final geological sea level, otherwise the configured
water level). Waterfalls, retreat and incision remove material only above the
base-level floor.

Six presets configure distinct regimes: Meandering Plain (400 yr, migration
2.0, flood 0.78), Mountain Valley (500 yr, erosion 2.2, uplift
0.002 m/yr, waterfall threshold 0.20), Sedimentary Basin (800 yr, lake 1.6,
sediment deposition 1.5, flood 0.72), River Delta (600 yr, transport 2.0,
delta 2.2), Coastal Shelf (500 yr, delta 1.8, redistribution 1.3, flood 0.9)
and Arid Canyon (450 yr, flood 0.18, erosion 1.7).

## Dynamic river representation

At initialization the simulator samples the input terrain (clamped to map
bounds, finite) and builds a temporary existing `EnvironmentalField` and
`HydrologyField` over that grid. Existing `HydrologyField` extraction supplies
channel centerlines, watershed/river ids, segment links, widths, flow
accumulation, flow direction, slope and depression lakes. Segments receive
stable dynamic ids and are resampled to `channelSampleSpacingMeters` (finer
than the analysis grid).

Every step rebuilds the existing `HydrologyField` over the evolved grid to
refresh flow accumulation, flow direction, slope and hydraulic attributes;
persistent channel segments keep their connectivity while elevations,
widths, depths, discharge and sediment loads are recomputed from terrain and
runoff/climate precipitation. Main-river classification uses the maximum
upstream area per river; `sourceRegion` marks no-upstream segments; tributaries
and junctions retain upstream/downstream id lists; distributaries are created
at delta mouths using the same `HydrologyRiverSegment` type. Hydraulic
geometry is a deterministic proxy, not calibrated discharge:

- `Q = max(0.05, A/10000 * (0.65 + 0.35 * precipFactor))`;
- `depth = clamp(0.35 + 0.05 * width + 0.25 * sqrt(A/1e6), 0.25, 12)`;
- width blends existing hydrology river width with persistent width; slope
  blends existing slope and downstream drop;
- `sedimentLoad = Q * max(0.01, slope) * sedimentTransport * (0.5 + 0.8 *
  resistance)`.

World-space sampling (`HydrologyEvolutionField::heightAt`/`sample`) is
bilinear for continuous scalar fields and nearest-cell for categorical ids/
masks, with clamping outside the map: chunks and neighboring regions observe
the same field. `clamp`/`sample` reject non-finite coordinates. `memoryBytes`
accounts compact grid fields and vectors (no per-cell vectors/duplicated
fields).

## Meander migration model

Curvature is computed at interior samples from the turn angle between adjacent
centerline vectors divided by mean arc length. Migration moves each interior
point toward the outer bank by a bounded lateral step:

`dm = migrationRate * dtScale * resolution * 0.22 * curvatureFactor *
(0.35 + 0.65*qNorm) * (0.55/resistance) * rateVariation`

where `curvatureFactor = clamp(|turn| * 1.8 * curvatureGain, 0, 1)`,
`qNorm` is discharge relative to the network maximum, resistance comes from
geological exposure (or default sedimentary) times
`rockResistanceScale`, and `rateVariation = 0.75..1.25` is seeded Perlin
spatial variation. Step size is capped at `0.35 * resolution`; migrated
points are smoothed (0.25/0.5/0.25), cleaned by minimum spacing and resampled.
Endpoints remain anchored, so migration is coherent centerline deformation
driven by curvature/flow, not arbitrary spline replacement.

Outer-bank erosion removes bounded bank cells around the channel arc, adds the
volume to the tracked suspended sediment supply and records
`bankErosionMeters3`; inner-bank point bars receive deposition from that same
supply (grain mix biased coarser for higher energy), recording
`pointBarDepositionMeters3` and per-cell point-bar thickness. Cutoff is
detected when non-adjacent centerline points come within
`cutoffThresholdMeters` and the intervening loop arc is at least
`max(1.8 * threshold, 2.2 * separation)`. A polygon oxbow lake is created from
the abandoned loop (center, bed, water level, spill, depth, area, volume,
shoreline samples), the segment is short-circuited, connectivity is retained,
and `cutoffCount` is incremented. A boundary step is never allowed to create
non-finite coordinates; amount is capped to the grid/map bounds.

## Floodplain evolution

Flooding is a deterministic terrain-aware BFS approximation, not a full 3D
fluid. Each channel cell estimates conveyance capacity
`0.5 * width * depth * sqrt(slope + 0.01) * channelCapacityScale` and
effective discharge `Q * (0.55 + 0.85 * floodFrequency) * seasonalFloodFactor`.
Excess when `Q_eff > capacity` (or a small low-slope baseline above flood
frequency 0.18) raises a flood level `h + 0.65*depth + min(0.6*resolution,
excess * floodDepthScale * (0.4 + 0.6 * floodFrequency))`; the BFS propagates
downslope to neighbors below the level for at most
`round(1 + 6 * floodFrequency * (0.75 + 0.25 * seasonalFloodFactor))` cells.
Flood extent/depth/frequency/floodplain extent are written to the field and
recorded in per-step history snapshots.

Flooded cells deposit thin overbank sediment from the tracked suspended
supply; deeper/distal cells receive finer deposits, while cells adjacent to
channels receive a levee-weighted bonus (`1 + 2.2 * leveeFormation`) and
accumulate `leveeHeight`. Floodplain soil accumulates progressively
(`0.035 * floodplainSoilFormation * dtScale * (0.25 + 0.55 * floodFrequency)`,
multiplied by 1.8 when flooded) on cells already marked floodplain. Seasonal
phase modulates both discharge and water table; historical entries store flood
area/depth and soil/wetland/lake/delta area. Flood deposition is credited to
`floodDepositionMeters3` and per-cell flood-deposit thickness. Flooding and
deposition respect `regionalUpdateEnabled` active cells.

## Sediment transport, sorting and accounting

All managed sediment is tracked in bulk volume proxy m3 (grid cell area times
thickness, not dry mass). The managed identity is:

`eroded + imported = deposited + exported + remainingSuspended`

with `balanceError = |LHS - RHS|`. Erosion (`erodeOwn`) adds to
`erodedVolumeMeters3` and the suspended pool; every own deposition
(`depositOwn`: point bar, flood, delta, lake, channel/coastal) consumes only
the suspended pool, so no sediment is created from nothing. Existing
`ErosionField` output is accounted separately
(`existingSolverEroded/Deposited/Exported`); half of its exported load is
imported into the dynamic pool (`importedSedimentVolumeMeters3`), and 5% of
the remaining pool is exported each step. Channel incision/bank erosion and
existing solver metrics remain distinct budget fields.

Grain categories are Gravel/Sand/Silt/Clay (`kHydrologySedimentGrainCount=4`,
fractions sum to one for deposited alluvium). A source geological class maps
to a base grain mix (ExposedRock, Sedimentary, Soil, Sand, Gravel, Alluvial,
default); `grainSizeSortingStrength` biases coarse fractions up and fine
fractions down with transport energy. Every deposition mixes the source mix
with existing alluvium weighted by old/new thickness and stores provenance
class/layer/resistance from `GeologicalState::sampleGeologicalExposure` when
provided (otherwise default sedimentary provenance). This makes point bars,
flood deposits, delta lobes and lake fills inherit source-strata provenance
and coarse/fine sorting deterministically. `HydrologySedimentSample` exposes
concentration, transport capacity (stream power * transport), load,
deposition/erosion and grain/provenance fields.

## River incision and waterfalls

Each channel segment rasterizes an effective corridor half-width
`max(width/2, 0.58 * resolution)` and triangular depth profile. Channel-bed
carving targets the lower of current height and rasterized bed elevation; a
stream-power incision term combines discharge, slope, `erosionIntensity`,
rock resistance (exposure hardness * `rockResistanceScale`) and uplift
amplification, with a per-step cap. All incision stops at the base-level floor
(`max(map min, waterLevel + 0.02)` for land cells); uplift/base-level change
feeds the rates, and no channel point is allowed below base level. Damaging
removal goes through `erodeOwn`, so incision contributes to
`channelIncisionMeters3` and suspended sediment.

Abrupt elevation/geological steps produce `HydrologyWaterfall` records when a
segment slope exceeds `waterfallSlopeThreshold` and drop is at least
`max(1.5 m, 0.22 * resolution)`; each stores crest/base/drop, initial drop,
geological layer/resistance and formation step. Existing active waterfalls
retreat upstream by moving the point index backward when cumulative retreat
exceeds `0.6 * channelSampleSpacingMeters`; retreat distance is summed from
actual centerline geometry, `retreatMeters`, then a bounded 3x3 notch erosion
lowers crest/bed continuously. Waterfalls deactivate when drop falls below
0.25 m. The notch and bed carving are continuous grid height changes, not
vertical discontinuities; tests verify detection and upstream retreat on
cliff terrain plus base-level-consistent incision.

## Lake evolution

Basin detection reuses existing `HydrologyField` depression lakes (center,
outlet, spill elevation, bed/water level, area/volume, closed-basin flag and
shoreline); river cutoffs add oxbow records. Each step computes inflow from
adjacent channels (`0.5 * Q` per neighboring channel cell, `0.45` factor for
oxbows) plus local runoff proportional to lake area and precipitation;
outflow fraction is 0.08 for closed basins or `clamp(0.30 + (level -
spill)/max(1, spill-bed), 0.18, 1)` for open basins. Lake level changes by
`lakeEvolution * dtScale * (0.055*inflow - 0.04*outflow*(0.5+inflow) -
0.022*(1+0.35*seasonal))`, clamped to bed + 0.02 / spill + 0.35 (closed
basins bounded near initial level + fill allowance). Inflow/outflow are
stored in the lake state.

Wet lake cells receive tracked sediment filling (`min(0.35, depth*0.5) *
lakeSedimentFilling * dtScale * 0.035 * (0.35+0.65*inflow)`), raising the
terrain and updating `lakeDepositThicknessMeters` and
`lakeDepositionMeters3`. The connected wet cell region is recomputed by BFS
within `1.9 * initialRadius + 2.5 * resolution`; area, volume, max depth,
shoreline migration radius and per-cell lake depth/id grids follow actual
terrain and water level. `fillRatio` drives status transitions:
Lake/Oxbow -> Filling (>0.22) -> Wetland (max depth <= 0.65 m or fillRatio >
0.58) -> Filled/Drained (no connected wet cells or depth <= 0.08 m).
Oxbows retain their oxbow label until filling/wetland transitions. This is a
bounded lumped water-balance/shoreline model, not a full 2D lake hydrodynamics
solver.

## Groundwater and wetlands

A deterministic two-pass chamfer distance-to-water field (channels, lakes,
terrain <= water level + 0.02 m) drives simplified water-table proximity.
Groundwater depth is
`clamp(dist * 0.18 * groundwaterDepthScale / max(0.2, groundwaterStrength) +
max(0, height - waterLevel)*0.015 - 1.2 * groundwaterStrength * precipFactor
- seasonalWaterTableOffset, 0, 1.6*resolution*groundwaterDepthScale)`, forced
to zero on channels/lakes/open water. Saturation is
`1 - depth/(0.28*resolution)`; retention and drainage combine flatness,
saturation, precipitation, slope and water distance; seasonal water-table
offset is `seasonalWaterTableAmplitude * (2*season - 1)`. Wetland suitability
combines saturation, flood frequency/extent, poor drainage and flatness scaled
by `wetlandFormation` and season; mask threshold is 0.42 (excluding lakes).
Soil moisture blends the previous value with precipitation/saturation/flood/
wetland terms and is exposed to environmental/vegetation/ecosystem systems.
These are simplified proximity/water-table approximations, not a groundwater
PDE/aquifer model.

## Delta and coastal evolution

Main-river/river segments whose mouth cell (or neighbor) is standing water
(terrain <= water level + 0.25 m or lake) form an active `HydrologyDeltaLobe`
on a provenance class. A new lobe forms at step 0 of a channel, and an active
lobe switches after at least 4 steps, progradation > 0.45 * resolution and at
least two distributary ids; the new lobe rotates its direction by ±0.65 rad.
At each lobe creation two distributary segments branch at
`±0.42 * (0.9 + 0.2*(step mod 3))` rad from mouth direction, length at least
`max(2*resolution, 60 m)`, carrying 45% of parent area/discharge/sediment and
half width, added as `HydrologyChannelClass::Distributary` channels.

Lobe deposition consumes tracked suspended sediment on shallow standing-water
cells within a growing radius `max(2*resolution, previous radius + 2*resolution)`
with falloff and provenance; cells update delta mask/thickness/lobe grid and
lobe radius/thickness/volume/progradation. A coastal redistribution pass then
moves a bounded part of the tracked suspended load along the shoreline around
existing lobes (falloff, seed variation, `coastalRedistribution`), recording
`coastalRedistributionMeters3`, delta/coastal thickness and progradation.
Sea level enters as the input water level used to identify standing water and
as a floor for deposition; World Genesis passes the final geotime sea level
when geological time is enabled and applies the resulting hydrological surface
deltas back into `GeologicalState` via `applySurfaceDeltaField`. A separate
time-varying sea-level curve during dynamic steps is not implemented; the
timeline's final sea level is the standing-water base level and tests verify
different base levels visibly alter delta shoreline/emergent fraction.

## Geological and ecological integration

`HydrologyEvolutionField` implements `HydrologicalLandscapeProvider`;
`EnvironmentalField` accepts an optional provider (constructor/attach) and
overrides geological/soil class, soil depth, rock exposure/hardness, moisture,
hydrology hydrology/flood/wetland/water proximity fields and wetness class
from actual dynamic samples while preserving all existing `EnvironmentProperty`
bits. Null provider preserves prior analytic behavior exactly.
`SurfaceFormationField` accepts the same provider (plus existing
`ErosionSampleProvider`) and augments alluvium/sand/gravel/clay/loam/organic/
moisture/wetness/soil depth/fertility/material weights from flood/point-bar/
delta/alluvial/grain/provenance samples; null preserves legacy output.
Ecosystem and vegetation density fields consume the resulting environment/
surface/moisture/hydrology state through existing interfaces, so riparian/
wetland/floodplain suitability and erosion susceptibility derive from the
same dynamic data without a new ecosystem path or uncontrolled feedback.

`GeologicalState::applySurfaceDeltaField(bounds, cols, rows, delta, sourceId,
depositType)` applies external hydrological height deltas into Phase 12
strata: negative cells remove youngest layer thickness first then substrate and
update erosion depth; positive cells add a chronological alluvial layer and
update deposition height/initial thickness; heights are clamped and an event
record (`hydrological-landscape-evolution`) stores impacted cells, height
delta bounds and eroded/deposited volumes. Existing World Genesis/legacy
`ErosionField` direct pass is skipped when dynamic evolution is enabled because
the module owns channel/flood/delta/lake/hillslope evolution (it still
delegates hillslope/thermal/weathering to existing `ErosionField` internally
when configured). Feedback is one-way/bounded: climate/hydrology/geology feed
evolution; resulting fields feed environment/surface/ecosystem/vegetation/
SDF; no per-frame feedback loop is created.

## SDF integration

`HydrologyEvolvedTerrainSurface` wraps the original base height/SDF and the
immutable field, bakes final heights into one conservative `TerrainColumnGrid`
at `columnStep = min(requested, field resolution)` (clamped >=1 m), and
implements the existing height/SDF contract. Negative distance is below the
surface, positive above; distance uses the grid slope-envelope conservative
formula `sign(gap) * min(|gap| / sqrt(1+s^2), probeRadius)` with a global-slope
fallback outside the baked grid. Heights are clamped inside conservative map
bounds; `check()` returns Intersects and `isContained()` false when valid,
preserving ray-march safety/continuity. `rebuildRegion(minX,minZ,maxX,maxZ)`
updates only covered grid cells via `TerrainColumnGrid::replaceHeightsInRegion`
without rebuilding octrees or meshes. The octree/ray-marcher continues to
render the existing heightfield SDF; no QEF/Marching Cubes/Surface Nets or
replacement mesh is introduced. Documentation of the heightfield->SDF
approximation is explicit: the evolved state is a 2D heightfield, not a
volumetric 3D terrain, and the wrapper's conservative distance is a lower bound
designed for safe stepping rather than exact Euclidean distance.

## Numerical stability, time controls and replay

All heights/elevations are finite-checked and clamped to map-box margins after
every mutation; all config fields sanitize against NaN/Inf and ranges; invalid
bounds/terrain/grid budgets fail initialization with a descriptive error and no
partial publication. Channel/point positions clamp to map interior, migration/
incision/deposition per-step amounts are bounded by resolution and supply
caps, flood BFS depth is capped by resolution, lake level/radius are bounded,
and sediment identity is recomputed each step as a numerical check. Two-pass
distance/groundwater and bilinear sampling are deterministic independent of
query order; spatial Perlin seed varies process rates without breaking
reproducibility for the same seed/config/build.

`HydrologyEvolutionSimulator` supports `initialize`, `step`, `simulate`,
`simulateToStep` (replays from reset to an arbitrary historical step),
pause/resume, cooperative cancellation via atomic flag and progress callback,
`reset`, `replay`, and up to 16 named snapshots
(`createCheckpoint`/`restoreCheckpoint`/`removeCheckpoint`/`checkpointNames`).
Checkpoints copy the compact field state and restore next-id counters and
suspended sediment; history keeps one compact entry per step for inspection.
World Genesis passes its cancellation token into the dynamic simulation and
publishes nothing on cancellation/failure; `simulateToStep`/replay/checkpoints
are available to tools/tests and satisfy historical inspection while the
existing Phase 12 timeline retains its own age/event navigation.

## World Genesis, legacy Open World, UI and diagnostics

`OpenWorldTerrainSettings` adds `hydrologicalEvolution` with
`terrainConfiguration.hydrologicalEvolution` JSON read/write, sanitize and
conversion to `WorldGenerationConfig`. World Genesis `effectiveConfig` enables
it only when Stage E is enabled, derives a stage-3 seed stream from the world
seed, scales resolution by quality (`8..128 m`) and clamps channel spacing
`[2, resolution]`. Stage E runs geological time first when enabled, then
`HydrologyEvolutionSimulator` over the evolved height/SDF (passing weather/
environment/hydrology/geological state and existing configs), wraps the
result, updates Phase 12 strata, records `WorldGenerationData::
hydrologicalEvolution`/`hydrologicalEvolvedSurface`, updates effective water
level, rebuilds final environment/hydrology and passes the provider to Stages
F/G/I. When geotime is disabled it owns Stage E directly (no direct Phase 6
erosion). Unchanged configs reuse cached stages; config changes invalidate
Stage E and dependents only. Legacy Open World (World Genesis off) runs the
same dynamic pass after optional geotime and before final environment/
hydrology/water/forest, skips direct Phase 6 erosion and exposes
`hydrologicalEvolution()`/`hydrologyEvolutionField()`/
`hydrologicalEvolvedSurface()` through `SceneContentBuilder`/
`SceneDocumentScene`; `MyApp` forwards the applied result to the widget.

`OpenWorldTerrainWidget` adds the Phase 13 section with enable, six presets,
simulation years/time step/max steps/resolution/channel spacing, migration
rate, erosion intensity, sediment transport, flood frequency, floodplain
deposition, levee/soil/seasonal flooding, lake evolution, wetland formation,
groundwater strength/seasonal table, delta development, coastal redistribution
and grain-size sorting controls, applied summary/sample readout (channel
geometry, discharge/slope, flood/GW/wetland/lake/delta, alluvium/provenance/
grain fractions), compact history readout and 12-channel cached CPU debug map
(discharge, channel migration, flood extent, sediment concentration,
deposition, erosion, groundwater, lake depth, delta evolution, wetlands,
waterfalls, alluvial provenance). `HydrologyEvolutionDebugMap` renders the
same channels offline for maps/tests. No GPU debug pass/texture is added.

## Tests, scripts and evidence

- `tests/hydrological_landscapes_test.cpp` + `scripts/test_hydrological_landscapes.sh`:
  config/sanitize/bounded-time/codec/presets, river network connectivity/flow/
  discharge/geometry/seed variation, meander migration/curvature/point bar/
  bank erosion/cutoff/oxbow/migration intensity, flood frequency extent/depth/
  deposit/levee/soil/history, sediment budget identity/sorting/provenance from
  `GeologicalState`/incision/resistance/base level/waterfall detection and
  retreat/no vertical discontinuity, basin lake filling/status/shoreline/
  evolution strength, groundwater proximity/saturation/moisture/wetland/
  `EnvironmentalField` and `SurfaceFormationField` provider consumption,
  delta lobes/distributaries/terrain change/new land/sea-level interaction/
  coastal redistribution, determinism/selected-step/replay/checkpoints/pause/
  cancel/regional bounds, conservative SDF sign/distance/containment/regional
  rebuild/chunk-boundary continuity, 12 debug channels, all five synthetic
  landform fixtures (plain/valley/basin/river-mouth/coastal), and World
  Genesis Stage E combined/geotime-off/cache/invalidation/hash/Open World
  conversion integration. **178 checks, 0 failures.**
- `tests/hydrological_landscapes_benchmark.cpp` +
  `scripts/bench_hydrological_landscapes.sh`: six presets on 8,192 m synthetic
  terrain at 128 m, 128/64/32 m resolution sweep and World Genesis
  Classic/Fibonacci integration/determinism into
  `logs/dynamic-hydrological-landscapes/measurement/hydrological_landscapes_benchmark.json`.
- `tests/hydrological_landscapes_debug_maps.cpp` +
  `scripts/generate_hydrological_landscapes_maps.sh`: 12 channel PPM/PNG maps
  at 384x384 for four synthetic presets plus manifest/summary/history JSON.
- Maximum-quality (`VULKAN_GRAPHICS_QUALITY=maximum`) 1280x720 debug-build
  headless runs of Classic (geotime + hydro), Fibonacci (hydro-only Stage E),
  Classic Coastal (geotime sea level + coastal hydro) and legacy Open World
  (World Genesis off, geotime + hydro) under
  `logs/dynamic-hydrological-landscapes/runtime/`.
