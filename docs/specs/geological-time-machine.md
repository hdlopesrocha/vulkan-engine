# Geological time machine — deep-time landscape evolution (Phase 12)

Status: live implementation (29 December 2026). Source, tests, this
specification and the handbook are authoritative; dated evidence and
measurements are in
[`../reports/geological_time_machine.tex`](../reports/geological_time_machine.tex).

## Prerequisite verification and scope

The latest repository state was audited before implementing this phase:
World Genesis and Stage A--I orchestration, Classic fBM/Fibonacci terrain
surfaces, `GeologicalFormation`/`GeologicalFormationConfig`/
`GeologicalTerrainSurface`, Phase 1 `EnvironmentalField`/`GeologicalClass`/
`SoilClass`, Phase 5 `HydrologyField`/climate runoff input, Phase 6
`ErosionField`/`ErodedTerrainSurface`, Phase 8 `ClimateField`, Phase 10
`EcosystemField`, Phase 11 `SurfaceFormationField`, scene codec, SDF wrappers
and existing cache/cancellation patterns were verified present. Phase 7
geological material formation remains absent (no specification, report or
runtime); Phase 12 does not fabricate it. Strata/layer classes use semantic
procedural deposit types mapped onto the existing `GeologicalClass`/
material-key and `SurfaceSubstrate` systems; they are not verified mineral
identification or a replacement material renderer.

Implemented in a new Vulkan-free module `src/world/geotime/` plus targeted
extensions to existing systems:

- `GeologicalTime`, `GeologicalTimeUnit`, `GeologicalEventType`,
  `GeologicalSpatialInfluence`, `GeologicalEvent`, `GeologicalTimelineConfig`,
  `GeologicalPreset` (8 presets), `GeologicalFold`, `GeologicalFault`,
  `GeologicalLayer`, column/sample/event-record/sea-level record types.
- `GeologicalState`, `GeologicalStateComparison`, `GeologicalTimeMachine`,
  `GeologicalCheckpoint`, `GeologicalEvolutionResult`,
  `GeologicalSimulationInputs`, `GeologicalSimulationProgress`.
- `GeologicalEvolvedTerrainSurface` conservative height/SDF wrapper.
- `GeologicalCrossSection`/`GeologicalCrossSectionSettings`,
  `GeologicalDebugChannel` (25 channels, including bedrock rock type,
  porosity, permeability, weathering susceptibility, river incision, soil
  depth and drainage), `GeologicalDebugMap`.
- `ErosionResistanceProvider` optional third constructor parameter on
  `ErosionField` (null preserves exact legacy behavior).
- `ErosionSampleProvider` optional provider argument on
  `SurfaceFormationField`; new `GeologicalExposureProvider`/
  `GeologicalExposureSample` optional input on `EnvironmentalField`.
- `OpenWorldTerrainSettings`/`WorldGenerationConfig` add
  `terrainConfiguration.geologicalTime`; World Genesis Stage E runs the
  timeline when enabled; legacy Open World loader also supports it; widget adds
  Phase 12 controls, timeline/checkpoint navigation, cross-section, location
  history inspection and 18-channel CPU debug preview; `MyApp` forwards the
  result to the widget.

## Geological time and timeline architecture

Canonical simulation storage is double-precision **years** (sub-year precision
across billion-year spans); `GeologicalTime` provides Years/ka/Ma conversions
and formatting. `GeologicalTimelineConfig` stores enabled/seed, `startAgeMa`
(older), `endAgeMa` (younger), resolution, initial water/sea level, substrate
thickness/resistance, checkpoint interval/max count, simulation speed,
fallback temperature, preset and event list. Events use `startTimeYears`
(elapsed from timeline start) and `durationYears`; the timeline maps elapsed
time to age labels with `ageMaAtElapsed()`/`elapsedYearsAtAgeMa()`.

Execution is deterministic: events must have unique ids, valid times inside
the timeline, known non-self dependencies and an acyclic dependency graph
(`validate()`). Events are sorted by deterministic Kahn topological order with
priority `(startTimeYears, declaration index)`; overlapping events are
well-defined by that order. A selected geological age evaluates the same event
schedule from the initial state with per-event progress
`clamp((target - start)/duration, 0, 1)` so it matches full replay at the end
age. Stateful `GeologicalTimeMachine` supports forward simulation,
`stepEvent`, pause/resume, selected age, reset, replay, cooperative
cancellation/progress between events, bounded automatic checkpoints and
manual create/restore/remove checkpoints. Only initial/final states and
bounded checkpoints are retained; intermediate steps are replayed
deterministically.

## Event representation

Each `GeologicalEvent` has unique id, label, type, start/duration, enabled,
intensity, seed, dependencies, spatial influence (whole map/circle/ellipse/
oriented band with smooth falloff) and typed parameters. Supported types and
data changes:

| Type | Approximation / resulting data |
|---|---|
| Tectonic Uplift / Subsidence / Mountain Building | Broad spatially varying vertical displacement from influence × wavelength/seed noise (mountain building adds ridged/wave pattern); updates heights, uplift/subsidence fields, event volume/min/max; preserves strata continuity/bounds. |
| Folding | Sinusoidal anticline/syncline displacement (axis orientation, wavelength, amplitude, phase, hinge sharpness, extent); updates heights/folding field and adds `GeologicalFold` structure; folded strata follow deformed surface. |
| Faulting | Finite-width continuous fault zone with normal/reverse vertical throw ramp or strike-slip horizontal shear resample plus small vertical component; adds `GeologicalFault`, updates fault displacement/fracture fields, lowers resistance/increases erosion susceptibility near zone; end tapers/finite zone preserve ray-march continuity. |
| Sedimentation | Adds a chronological layer of chosen deposit type with variable bounded thickness, orientation (dip/strike), optional unconformity flag; raises surface and records deposited volume. |
| Compaction | Porosity/thickness approximation reducing deposited layer thickness/surface in region, updating layer compaction factor and preserving initial thickness. |
| Hydraulic Erosion / Thermal Erosion / Weathering / River Incision | Reuses existing `ErosionField` solver over temporary existing `EnvironmentalField`/`HydrologyField` built on the evolved state; forms use event-specific process toggles/iterations/strengths. Delta sampled from solver grid; removal erodes youngest strata first then original substrate; positive delta creates Alluvial layer. Resistance/rate provider feeds actual strata/fault/weathering + climate precipitation/temperature + vegetation heuristic. |
| Glacial | Temperature eligibility (existing `ClimateField` or fallback sea-level temperature with lapse), snow accumulation scale, configured region; bounded ice thickness field, deterministic downhill/directional flow iterations, glacial erosion/trough/cirque-head approximation, terminal moraine/GlacialTill deposition and proglacial lake-basin overdeepening; stores glacier extent/thickness, erosion/deposition/moraine fields and till layer. |
| Sea-Level Change | Updates separate `seaLevelMeters`/history (terrain is not displaced by sea-level delta); shoreline-band wave erosion on land and CoastalSediment nearshore deposition; flooded lowlands/exposed shelves derive from elevation vs sea level. |
| Volcanic | Optional cone (height/radius), crater (radius/depth), caldera collapse (radius/collapse), lava flow capsule (length/width/thickness/direction/taper) and plateau deposit; adds Volcanic layer, raises/depresses heights, updates volcanic/deposition fields; high-resistance layer feeds subsequent erosion. |

Presets: Ancient Mountain Range, Young Uplifted Mountains, Eroded Plateau,
Glacial Alpine Landscape, Volcanic Region, Sedimentary Basin, River-Carved
Canyon and Coastal Landscape, each with real event sequences/parameters. Event
records store compact metrics only (no duplicate grids).

## Geological state, strata and exposure

`GeologicalState` owns a world-space grid at the configured resolution with
initial/current heights, cumulative uplift/subsidence/folding/fault/erosion/
deposition/hydraulic/thermal/weathering/river-incision/glacial/moraine/glacier
extent+thickness/coastal/volcanic/sediment/resistance/exposure/soil fields,
layers, folds, faults, event records and sea-level history. Layers store
current and initial thickness grids; layer 0 is the original substrate and
later layers represent deposited sediments/volcanic/glacial/coastal material.
Current exposed surface is the youngest layer with positive thickness; erosion
reduces layers newest→oldest exposing older units/substrate. Weathering depth
is tracked separately; temporary environmental material appearance stays in
the Stage F presentation tint. `sampleColumn()` returns actual layer
boundaries/top/bottom/thickness/age/material/orientation/resistance/exposed
flags; `sampleAtElevation()` resolves a layer at an absolute elevation.

`GeologicalState` implements:

- `ErosionResistanceProvider`: dimensionless resistance multiplier from
  exposed layer material/resistance, compaction, fracture and weathering;
  `erosionRateScale()` adds climate precipitation/temperature, vegetation
  heuristic and fault fracture modulation. `ErosionField` multiplies its
  existing resistance/susceptibility by these bounded factors (null provider
  preserves legacy behavior).
- `ErosionSampleProvider`: returns aggregate erosion/deposition/weathering/
  river-incision/resistance/exposure/soil/slope sample for
  `SurfaceFormationField`.
- `GeologicalExposureProvider`: overrides `EnvironmentalField` geological
  class/hardness/exposure/soil class/depth/layer id at a surface point from
  the actual exposed layer, enabling Stage F/G and legacy environment fields
  to see older exposed units while analytic classification remains unchanged
  when no provider is attached.

## SDF, octree and multi-scale integration

The simulation produces a heightfield, not replacement meshes. Orientation
uses the conservative `TerrainColumnGrid` heightfield SDF contract: negative
below surface, positive above, conservative slope-envelope distance clamped to
probe radius. Height clamping preserves conservative map bounds. Fold/fault
features are continuous spatial fields; fault ramp width and end taper avoid
vertical discontinuities that would break ray marching. `GeologicalEvolvedTerrainSurface`
wraps the original base height/SDF and state, bakes one `TerrainColumnGrid`,
and supports spatially limited `rebuildRegion()` via
`TerrainColumnGrid::replaceHeightsInRegion()`; the octree/ray-marcher is not
rebuilt per local edit and no geological volumes are stored per octree node.
No QEF, Marching Cubes or Surface Nets are introduced.

Resolution is configurable (`resolutionMeters`, scaled by World Genesis
quality). The simulation grid is the regional-scale evolution resolution;
existing `ErosionField`/`HydrologyField` are rebuilt at that grid step for
erosion events (lower resolution = finer local erosion; coarser = faster
regional run), so coarse-scale deformation propagates consistently to all
dependent fields when World Genesis Stage E hands the evolved surface to F--I.
Quality/performance budgets reject grids above 2,000,000 cells; host memory
scales with cell count × fields/layers/checkpoints.

## Numerical stability and explicit approximations

- All heights are finite and clamped to map-box margins after every event;
  invalid/non-finite inputs sanitize to bounded defaults.
- Tectonic mountain building, folding, faults, volcanic shapes, glacial flow
  and coastal response are physically motivated approximations, not full
  planetary plate tectonics/mantle convection/ice-sheet/lava-fluid/ocean
  simulations. No real-world prediction without calibrated data is claimed.
- Erosion mass/sediment accounting remains in the existing `ErosionField`;
  geotime records event eroded/deposited volumes and height deltas; layer
  thickness and height can differ only by bounded map-edge clamping and
  approximate partial-progress interpolation. Compaction/weathering/glacier/
  coastal deposition are tracked separately.
- Pause/cancel stops between events; selected-age partial evaluation is
  deterministic; checkpoints are at event boundaries, manual restore resumes
  deterministically from stored state/event index.

## World Genesis and Open World integration

`OpenWorldTerrainSettings::geologicalTime` serializes as
`terrainConfiguration.geologicalTime` (default disabled). `WorldGenerationConfig`
includes it; `WorldGenerationCoordinator::effectiveConfig()` derives its seed
from the world seed/Stage E stream, scales resolution with quality and enables
it only when Stage E is enabled. Stage E `stageConfigJson` includes the
timeline JSON so timeline config/event changes invalidate Stage E--I while
unrelated climate runtime/material-tint changes keep existing Phase 11 rules.

When enabled in World Genesis Stage E:
1. `GeologicalTimeMachine` initializes from the Stage B surface with existing
   climate/hydrology/environment/erosion configs and runs the timeline.
2. `WorldGenerationData` gains `geologicalEvolution` and
   `geologicalEvolvedSurface`; `erodedSurface`/`erosionField` remain null
   because erosion is owned by the timeline; final height/distance surfaces
   point to the evolved wrapper.
3. Effective world water level becomes the final simulated sea level.
4. Final environment/hydrology are rebuilt over evolved terrain/final sea
   level with the final `GeologicalState` exposure provider; Stage F
   `SurfaceFormationField` receives the state as erosion provider; Stage G
   ecosystem consumes the resulting environment/surface; Stage H linear
   features/build and Stage I environment preparation use final surfaces/sea
   level/exposure provider. Unchanged runs reuse the cached Stage E timeline
   and all dependent stages.

Legacy Open World (World Genesis disabled) also runs the timeline before its
final environment/hydrology/water/forest build, skips the separate direct
Phase 6 erosion pass (the timeline owns erosion events), wraps the evolved
surface and uses final sea level + exposure provider. Default-off preserves
the exact legacy path.

`OpenWorldTerrainWidget` adds the Phase 12 section: enable, preset selector,
seed, start/end age, resolution, checkpoint interval/max, simulation speed,
fallback temperature, event add/remove/select/edit (type, spatial influence,
enable, intensity, start/duration and type-specific fields), timeline
preview/age scrub/snapshot navigation, play/pause/reset preview, checkpoint
marker create/restore, location sample with column/layer/event inspection,
cross-section line controls/preview, and 25-channel CPU debug map. Previews
consume actual `GeologicalEvolutionResult` states; no GPU pass/texture is
added. `MyApp` forwards `SceneContentBuilder::geologicalEvolution()` and
exposes `geologicalState()`. Task 28 extends the same state/presets with rock
properties/weathering/sediment budget/regional profiles and adds the
`substrateRockType` configuration field; Task 29 adds the deterministic
integer-tick `GeologicalHistoryTimeline` (epochs, shared checkpoints,
checkpoint-assisted random access, branching, region profiles, history
serialization) and `GeologicalHistoryDiagnostics` for runtime validation.
`VULKAN_GEOLOGY_VALIDATION_VIEW` opens a compact snapshot/cross-section/debug-
map/compare/response/Task-29 diagnostics overlay and `VULKAN_GEOLOGY_SNAPSHOT_INDEX`/
`VULKAN_GEOLOGY_DEBUG_CHANNEL`/`VULKAN_GEOLOGY_DEBUG_RES` select its initial
state; the timeline shares the app-wide Task 27 `MemoryBudgetController`
through the Open World layer octree.

## Performance, tests and limitations

Benchmark `scripts/bench_geological_time_machine.sh` writes
`logs/geological-time-machine/measurement/geological_time_benchmark.json`
(all presets at 256 m on an 8,192 m world, resolution sweep, checkpoint
resume, cross-section/compare timing, peak RSS, World Genesis Classic/
Fibonacci integration); maps/cross-sections are generated by
`scripts/generate_geological_time_maps.sh`; tests are
`scripts/test_geological_time_machine.sh` (227 checks).

Known limitations: Phase 7 remains absent; strata are semantic procedural
classes (not mineralogy/geochemistry); glacial/coastal/volcanic/tectonic
models are approximations with no full fluid/mantle/ice physics; erosion runs
on the timeline grid via existing solver at that resolution; checkpoints are
bounded snapshots and manual UI markers reference actual snapshots; per-cell
layers store thickness grids only (no 3-D voxel/mineral composition); fault
structures are continuous ramps, so displacement is smoothed over the fault
zone rather than a discontinuous vertical cliff; CPU timings are
host-dependent and GPU runtime evidence remains 1280×720 debug-build smoke
verification only.


## Phase 13 surface-delta handoff

`GeologicalState::applySurfaceDeltaField()` accepts an external world-space
height-delta grid from dynamic hydrological evolution (World Genesis Stage E or
legacy Open World when both phases are enabled), applies erosion/youngest-first
removal or adds an Alluvial chronological layer and appends a
`hydrological-landscape-evolution` event record. This keeps exposed strata and
surface heights consistent with the dynamic river/flood/delta surface while
retaining the thickness-grid strata approximation; see
[`dynamic-hydrological-landscapes.md`](dynamic-hydrological-landscapes.md).
