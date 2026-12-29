# `src/world/hydrology/`

Vulkan-free hydrology domain module. It contains the Phase 5 static
terrain-aware hydrology analysis/water-stamp helpers and the Phase 13
deterministic dynamic hydrological landscape/river evolution extension over
those same fields.

**API reference:** [API.md](API.md)  
**Specifications:** [`docs/specs/terrain-aware-hydrology.md`](../../../docs/specs/terrain-aware-hydrology.md),
[`docs/specs/dynamic-hydrological-landscapes.md`](../../../docs/specs/dynamic-hydrological-landscapes.md)  
**Dated evidence:** [`docs/reports/terrain_aware_hydrology.tex`](../../../docs/reports/terrain_aware_hydrology.tex),
[`docs/reports/dynamic_hydrological_landscapes.tex`](../../../docs/reports/dynamic_hydrological_landscapes.tex)

No GPU resource, pass, shader, texture, binding or replacement terrain/water/
SDF renderer is added. Both phases are deterministic CPU preprocessing/
analysis; Phase 13 is not per-frame simulation and does not replace the
existing `HydrologyField`, `ErosionField`, `GeologicalState`, water renderer
or conservative terrain SDF contract.

## Phase 5 files (static analysis and existing-water integration)

| File | Public type / role |
|---|---|
| `HydrologyConfig.hpp/.cpp` | Scene-local static hydrology configuration/sanitize/JSON codec. |
| `HydrologyFlowAlgorithm.hpp/.cpp` | D8/MFD flow algorithm enum/names/parser. |
| `HydrologyDepressionMode.hpp/.cpp` | PreserveBasins/FillOnly/RawSinks depression handling. |
| `HydrologyFlowDirection.hpp/.cpp` | D8 flow direction codes, names and offsets. |
| `HydrologyChannelClass.hpp/.cpp` | HeadwaterStream/Stream/Tributary/River/MainRiver/Distributary classes. |
| `HydrologyLakeClass.hpp/.cpp` | Pond/Lake/ClosedBasin lake classes. |
| `HydrologyWetnessClass.hpp/.cpp` | Dry/MoistRiparian/FloodProne/Wetland/OpenWater classes. |
| `HydrologySample.hpp` | World-space hydrology sample POD. |
| `HydrologyRiverPoint.hpp` | River centerline sample (static hydraulic fields plus Phase 13 dynamic depth/discharge/sediment/curvature fields). |
| `HydrologyRiverSegment.hpp` | Connected river segment (stable ids, links, Strahler/class, points, widths/slope plus Phase 13 depth/discharge/sediment/curvature/migration/cutoff/distributary/source/provenance fields). |
| `HydrologyLake.hpp` | Depression lake record (ids, outlet, class, center, spill/water/bed elevations, depth, area, volume, closed flag/shoreline). |
| `HydrologyRoadImpact.hpp` | Road/path interaction diagnostics. |
| `HydrologyField.hpp/.cpp` | CPU-baked deterministic hydrology: priority-flood routing, D8/MFD accumulation, watersheds, channel initiation/widths/confluences, lakes/wetlands/moisture/flood/erosion influence, O(1) sampling and tracing. |
| `HydrologyRunoffInput.hpp` | Optional climate rainfall/snowmelt/soil-moisture runoff grid. |
| `HydrologyRoadInteraction.cpp` | `HydrologyField::analyzeLinearFeatures()` over `LinearFeatureNetwork`. |
| `HydrologyWaterStamp.hpp/.cpp` | Existing-water integration: opaque river marker paint via `PaintSignedDistanceOperation`/`RiverPaintBrush` and transparent lake prism stamping via `SimpleBrush(1)`. |

## Phase 13 files (dynamic landscape evolution)

| File | Public type / role |
|---|---|
| `HydrologyEvolutionConfig.hpp/.cpp` | Config, sanitize, bounded effective steps/time step and JSON codec (`terrainConfiguration.hydrologicalEvolution`). |
| `HydrologyLandscapePreset.hpp/.cpp` | Six synthetic process presets, names/keys/apply. |
| `HydrologySedimentGrain.hpp` | Gravel/Sand/Silt/Clay category enum/names. |
| `HydrologySedimentSample.hpp` | Sediment concentration/capacity/load/deposition/erosion/grain/provenance sample. |
| `HydrologySedimentBudget.hpp` | Bulk-volume sediment accounting and process totals. |
| `HydrologyEvolutionSample.hpp` | Complete dynamic landscape sample. |
| `HydrologyEvolutionHistoryEntry.hpp` | Compact per-step history snapshot. |
| `HydrologyLakeStatus.hpp` | Dynamic lake/oxbow status enum/names. |
| `HydrologyLakeState.hpp` | Dynamic lake/oxbow record and shoreline/cells. |
| `HydrologyWaterfall.hpp` | Waterfall/knickpoint record. |
| `HydrologyDeltaLobe.hpp` | Delta lobe/distributary record. |
| `HydrologyEvolutionInput.hpp` | Borrowed existing-system inputs/configs/water level. |
| `HydrologyEvolutionProgress.hpp` | Progress/pause/cancel/failure snapshot. |
| `HydrologyEvolutionResult.hpp` | Immutable result wrapper. |
| `HydrologyEvolutionField.hpp/.cpp` | Immutable evolved grid/fields, samples, history/budget, provider interfaces and memory accounting. |
| `HydrologyEvolutionSimulator.hpp/.cpp` | Deterministic stateful simulator (step/simulate/simulateToStep/pause/resume/reset/replay/checkpoints/result). |
| `HydrologyEvolvedTerrainSurface.hpp/.cpp` | Conservative `TerrainColumnGrid` height/SDF wrapper with regional rebuild. |
| `HydrologyEvolutionDebugChannel.hpp` | 12 CPU diagnostic channels. |
| `HydrologyEvolutionDebugMap.hpp/.cpp` | CPU RGBA diagnostic map renderer. |

## Key invariants

- Routing/channels/lakes from Phase 5 are preserved; Phase 13 delegates
  hillslope/thermal/weathering/transport passes to existing `ErosionField` when
  `useExistingErosionSolver` is enabled and rebuilds existing
  `EnvironmentalField`/`HydrologyField` over the evolving grid each step.
- Managed sediment obeys
  `eroded + imported = deposited + exported + remainingSuspended`; every own
  deposit consumes tracked suspended supply. Existing solver accounting is
  tracked separately and half of its exported load is imported.
- Water levels/lake surfaces/delta standing water and incision floors respect
  the base water level; every height/coordinate is finite and map-bounded.
- The evolved surface is a conservative heightfield SDF wrapper
  (`TerrainColumnGrid`), not a mesh replacement. World-space fields are
  chunk-independent and sample bilinearly/nearest deterministically.
- `HydrologyEvolutionField` exposes `HydrologicalLandscapeProvider` and
  `ErosionSampleProvider`; consumers with no provider keep exact prior
  behavior. World Genesis Stage E and legacy Open World run the CPU pass on the
  background content path before final fields/renderers.
