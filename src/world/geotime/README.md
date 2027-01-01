# `src/world/geotime/`

Vulkan-free Phase 12 **geological time machine** (deep-time landscape
evolution). It represents geological time explicitly, runs deterministic
data-driven geological events over a coarse/fine CPU world grid, preserves an
explicit strata/fold/fault/glacial/sea-level/volcanic history, delegates
hydraulic/thermal/weathering/river-incision events to the existing
`ErosionField` solver, and outputs conservative height/SDF surfaces and
exposure/resistance/erosion providers consumed by the existing World Genesis
and Open World systems.

**API reference:** [API.md](API.md)  
**Specification:** [`docs/specs/geological-time-machine.md`](../../../docs/specs/geological-time-machine.md)  
**Dated evidence:** [`docs/reports/geological_time_machine.tex`](../../../docs/reports/geological_time_machine.tex)

No GPU resource, render pass, shader, texture, binding or replacement terrain
renderer is added. Geological evolution is CPU preprocessing on the existing
background content thread, default-disabled for exact legacy parity. All
models are documented approximations, not full plate/mantle/ice/lava/ocean
physical simulations or calibrated mineral identification.

## Files

| File | Public type / role |
|---|---|
| `GeologicalTimeUnit.hpp` | Display/conversion unit enum (`Years`, `ThousandYears`, `MillionYears`). |
| `GeologicalTime.hpp/.cpp` | Canonical double-years timeline value with unit conversion/formatting (`fromYears/...`, `years()/millionYears()/format()`). |
| `GeologicalInfluenceShape.hpp` | Spatial support enum (`WholeMap`, `Circle`, `Ellipse`, `Band`) and key/name helpers. |
| `GeologicalSpatialInfluence.hpp/.cpp` | Event spatial region/falloff (`weightAt(x,z,bounds)`, sanitize, JSON codec). |
| `GeologicalEventType.hpp/.cpp` | Event kinds (tectonic uplift/subsidence/mountain building, folding, faulting, sedimentation, compaction, hydraulic/thermal erosion, weathering, river incision, glacial, sea-level change, volcanic), names/keys, solver/deposit predicates. |
| `GeologicalDepositType.hpp` | Semantic strata deposit classes (initial substrate, sedimentary, alluvial, sand, gravel, volcanic, glacial till, coastal sediment, weathered), class/material-key/substrate/resistance mappings reusing existing `GeologicalClass`/`SurfaceSubstrate`. |
| `GeologicalFoldStyle.hpp`, `GeologicalFaultType.hpp` | Fold (anticline/syncline) and fault (normal/reverse/strike-slip) enums. |
| `GeologicalFold.hpp/.cpp` | Deterministic sinusoidal fold structure (orientation, wavelength, amplitude, hinge sharpness, extent) and displacement/envelope queries. |
| `GeologicalFault.hpp/.cpp` | Fault geometry with continuous finite-width ramp (normal/reverse throw, strike-slip horizontal shear, fracture zone, end taper). |
| `GeologicalEvent.hpp/.cpp` | Data-driven event definition: id/type/label/start/duration/enabled/intensity/seed/dependencies/spatial influence and type-specific tectonic/fold/fault/sediment/compaction/volcanic/glacial/sea-level/coastal/erosion parameters; sanitize/validate/JSON codec. |
| `GeologicalPreset.hpp/.cpp` | Eight named real event-sequence presets and `applyGeologicalPreset`. |
| `GeologicalTimelineConfig.hpp/.cpp` | Serialized `terrainConfiguration.geologicalTime` block: enabled/seed/start-end age labels/resolution/substrate/checkpoint/speed/temperature/events; duration/age mapping, validation (unique ids/dependencies/cycles/ranges) and JSON codec. |
| `GeologicalLayer.hpp` | Chronological layer record: id/name/source event/deposit type/material/deposition time+age/orientation/compaction/resistance/unconformity and current/initial thickness grids. |
| `GeologicalLayerSample.hpp`, `GeologicalColumnSample.hpp`, `GeologicalSample.hpp` | Value samples for one layer, a vertical column (surface/deposits/substrate/weathering/sea level/layers) and a surface/point geological summary. |
| `GeologicalSeaLevelRecord.hpp` | Historical sea-level snapshot (elapsed/age/level/source event). |
| `GeologicalEventRecord.hpp/.cpp` | Compact deterministic event result summary (applied fraction, impacted cells, height bounds, volumes, glacier area, sea level, created layer/structure, message) with JSON output. |
| `GeologicalState.hpp/.cpp` | Grid state (heights/original heights, uplift/subsidence/folding/fault/erosion/deposition/weathering/glacial/coastal/volcanic/resistance/exposure/soil/sediment fields, layers, folds, faults, event/sea-level history); O(1) surface/column/elevation sampling; implements existing `ErosionResistanceProvider`, `ErosionSampleProvider`, `GeologicalExposureProvider`; memory accounting/comparison helpers. |
| `GeologicalStateComparison.hpp/.cpp` | `compareGeologicalStates` age/height/erosion/glacier/sea-level/stratigraphy comparison summary. |
| `GeologicalSimulationInputs.hpp` | Borrowed existing World Genesis/Open World climate/hydrology/environment/erosion configs/pointers used by the timeline. |
| `GeologicalSimulationProgress.hpp` | Event progress/pause/cancel/failure snapshot. |
| `GeologicalEvolvedTerrainSurface.hpp/.cpp` | `HeightFunction` + `SignedDistanceFunction` wrapper baking the state heights into one conservative `TerrainColumnGrid`, preserving original base surfaces/SDF contract and supporting spatially limited `rebuildRegion`. |
| `GeologicalCrossSectionSettings.hpp`, `GeologicalCrossSection.hpp/.cpp` | CPU vertical cross-section renderer consuming actual layer/strata/sea-level/weathering/fault data and RGBA pixels; column helper. |
| `GeologicalDebugChannel.hpp`, `GeologicalDebugMap.hpp/.cpp` | 25 CPU diagnostic channels (elevation, uplift/subsidence, folding, faulting, erosion/deposition/sediment thickness, weathering, strata age, surface material, glacier extent/thickness, coastal erosion/deposition, volcanic deposit, sea-level/shoreline, resistance, bedrock rock type, porosity, permeability, weathering susceptibility, river incision, soil depth, drainage) over actual state samples. |
| `GeologicalHistoryDiagnostics.hpp/.cpp` | Task 29 runtime validation summary built from the real `GeologicalHistoryTimeline` API (epochs, random access, repeated-timestamp determinism, checkpoint-vs-scratch reconstruction, branching, region cache/chunk continuity, initial-vs-final elevation/river/soil/resistance comparison, environmental/rock response, cancellation, serialization round-trip, memory accounting); env-gated in the Open World validation overlay. |
| `GeologicalCheckpoint.hpp` | Named/automatic snapshot (state copy, elapsed/age, next event index, automatic flag). |
| `GeologicalEvolutionResult.hpp` | Complete result: valid flag, shared initial/final states, bounded checkpoints, event counts, simulation time/initial memory/error; checkpoint lookup. |
| `GeologicalTimeMachine.hpp/.cpp` | Stateful timeline engine: initialize from initial terrain, deterministic topological/start schedule, apply all event kinds, existing `ErosionField` delegation with resistance/strata/weathering/glacial/coastal/volcanic updates, forward simulate, selected-age evaluation, pause/resume, step, reset, replay, cancellation/progress, create/restore/remove checkpoints, event enable/intensity editing, result/scheduled events. |

## Key invariants

- Event times are elapsed years from timeline start; `startAgeMa`/`endAgeMa`
  are geological age labels (older to younger). All heights/elevation outputs
  are clamped to the conservative map box; all values are finite.
- Layers preserve initial substrate vs deposited sediment/volcanic/glacial/
  coastal material vs weathered depth field vs current exposed surface;
  temporary material appearance remains in Stage F presentation tint.
- Folding/faulting are stored structures applied as continuous spatial fields
  (never merely drawn lines), update terrain and strata geometry, and fault
  zones modify fracture intensity, resistance and erosion susceptibility.
- Erosion-style events never duplicate the hydraulic solver: they build
  temporary `EnvironmentalField`/`HydrologyField` over the current state and
  invoke existing `ErosionField` with `GeologicalState` as resistance provider.
- World Genesis Stage E replaces direct Phase 6 erosion when geological time is
  enabled, wraps the evolved state in `GeologicalEvolvedTerrainSurface`, passes
  the state as `EnvironmentalField` exposure provider and
  `SurfaceFormationField` erosion provider, and updates effective sea level.
  Legacy Open World (World Genesis off) uses the same module before its final
  environment/hydrology/water/forest build.
- Checkpoints are bounded; intermediate event steps are replayed
  deterministically rather than all retained. Same config, seed and input
  terrain produce identical heights, strata and event records for the same
  build/host/platform.


## Phase 13 external surface delta

`GeologicalState::applySurfaceDeltaField()` applies an external world-space
height-delta grid (dynamic river/flood/delta/lake evolution) into the strata:
erosion removes youngest layers then substrate, positive deltas create an
alluvial chronological layer, and an event record summarises impacted cells,
height deltas and volumes. It is used by World Genesis Stage E and the legacy
Open World loader when both geological time and dynamic hydrological evolution
are enabled.


## Task 28 geological structure / deep-time additions

- `GeologicalRockType.hpp/.cpp` — simplified rock/lithology enum: Granite,
  Limestone, Sandstone, Shale, Basalt, Metamorphic, UnconsolidatedSediment.
- `GeologicalRockProperties.hpp` — normalized geological properties
  (relative age rank, strength, porosity, permeability, weathering
  susceptibility, fracture density, sediment character, erosion resistance,
  water retention, drainage, existing `GeologicalClass` material mapping).
- `GeologicalRockCatalog.hpp/.cpp` — static configurable rock presets and
  deposit→rock mapping; material appearance remains mapped to the existing
  `GeologicalClass`/`geologicalMaterialKey` procedural material path.
- `GeologicalRockSample.hpp`, `GeologicalRockPropertiesProvider.hpp` —
  read-only geological rock query interface exposing properties, soil depth,
  drainage, water retention and weathering potential for environment/ecology.
- `GeologicalWeatheringModel.hpp/.cpp` — practical deterministic weathering
  potential / sediment release / soil formation proxy considering rock
  properties, fracture, water, temperature variation, wet/dry cycling, slope
  and exposure; separate from fast real-time weather/rendering updates.
- `GeologicalSedimentBudget.hpp` — approximate removed/weathered/transported/
  deposited/retained/exported sediment budget summary with explicit residual.
- `GeologicalRegionProfile.hpp` — compact regional layer/rock/deformation
  descriptor (no grid duplication); `GeologicalState::regionProfile()`.
- `GeologicalLayer`/`GeologicalLayerSample`/`GeologicalSample`/`GeologicalColumnSample`
  carry rock type/properties; `GeologicalState` implements
  `GeologicalRockPropertiesProvider`, `sampleRockProperties()`,
  `sedimentBudget()` and `regionProfile()`.
- `GeologicalTimelineConfig::substrateRockType` (JSON `substrateRockType`)
  selects the initial substrate rock preset.
- `GeologicalDebugChannel` adds BedrockRockType, Porosity, Permeability,
  WeatheringSusceptibility and (Task 29 closure) RiverIncision, SoilDepth and
  Drainage CPU diagnostic channels.
- `GeologicalHistoryDiagnostics` (`GeologicalHistoryDiagnostics.hpp/.cpp`)
  exposes a bounded runtime validation summary from the Task 29 timeline API.
- `GeologicalTimeMachine` integrates Task 27 `MemoryBudgetController`:
  `setMemoryBudgetController()`, `memoryUsageBytes()`, admission for initial
  state/checkpoints, accounting charged as ReconstructibleDerived/Geology and
  released on destroy; denial fails cleanly with `lastBudgetDiagnostic()`.
- Validation/tests: `tests/geological_structure_evolution_test.cpp` and
  `scripts/test_geological_structure_evolution.sh`; report
  `docs/geological_structures_deep_time.tex`.

## Task 29 deterministic timeline / deep-time history additions

- `GeologicalTimePoint.hpp/.cpp` — integer ticks (1 tick = 1/1000 year) time
  model with deterministic conversions/comparison/interpolation.
- `GeologicalEpochMarker.hpp` — named epoch markers (id/name/time/description).
- `GeologicalHistoryDelta.hpp/.cpp` — compact per-event historical delta
  metadata (region bounds, volumes, height deltas; no full grid copies).
- `GeologicalHistoryCheckpoint.hpp` — shared immutable checkpoint state with
  stable generation, resumable boundary flag and initial marker.
- `GeologicalHistoryRegion.hpp` — compact region-local historical profile
  cache descriptor.
- `GeologicalHistoryTimeline.hpp/.cpp` — deterministic temporal architecture
  over the existing `GeologicalTimeMachine`: integer time/age mapping, epochs,
  branch-local event history editing with invalidation, shared checkpoints
  (no state copy on branch creation), transactional random-access evaluation
  from nearest resumable checkpoint, cancellation safety, spatial region
  history filtering/caching, historical deltas, Task 27 budget accounting
  (shared state charged once), versioned history serialization/restoration and
  diagnostics counters (`evaluationCount/replayEventsTotal/checkpointsUsedTotal`).
- `GeologicalTimeMachine::simulateFromStateToElapsedYears()` supports
  checkpoint-assisted replay.
- Validation/tests: `tests/geological_history_timeline_test.cpp` and
  `scripts/test_geological_history_timeline.sh`; report
  `docs/geological_timeline_deep_time.tex`.
