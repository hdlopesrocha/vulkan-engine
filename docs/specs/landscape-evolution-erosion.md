# Landscape evolution, geological erosion and sediment transport (Phase 6)

This specification defines the optional, scene-local, deterministic CPU
landscape-evolution layer for Open World scenes. Dated evidence and benchmarks
are in [`../reports/landscape_evolution_erosion.tex`](../reports/landscape_evolution_erosion.tex);
source, tests, scripts, this specification and the handbook are authoritative
for live behaviour.

## Prerequisite verification and scope

All six Phase 1--5 prerequisite reports and live implementations were verified:
environmental/geological fields and formation, vegetation density, linear
features, hydrology and (Phase 8) climate. Existing audit found **no prior CPU
water erosion/landscape-evolution solver**: only static `GeologicalFormation`
erosion-influence metadata, `HydrologyField` static erosion/sediment influence
fields, ridged terrain "erosion-mimic" parameters and material/shader erosion
masks. This phase adds one deterministic, data-driven CPU evolution model; it
does not duplicate an existing erosion pipeline or replace the terrain/octree
renderer.

Implemented:

- default-disabled world-space `ErosionField` under `src/world/erosion/` using
  existing `HeightFunction`, `EnvironmentalField` and `HydrologyField` data;
- preserved original terrain heights/height queries separate from cumulative
  erosion/deposition fields and final evolved heights;
- independently configurable hydraulic erosion, thermal erosion (fine +
  optional multi-scale coarse pass), geological weathering, sediment transport
  and deposition, geological resistance and slope stability;
- hydraulic detachment from existing hydrology flow accumulation/relative
  flow/channel membership/erosion potential, slope and soil/rock erodibility;
  channel incision constrained to preserve non-increasing downstream bed
  profiles;
- thermal talus/weathering redistribution above configurable slope threshold,
  modulated by rock resistance and multi-scale coarse-neighbour transfer;
- sediment routing along existing D8 direction in deterministic upstream->
  downstream order, transport capacity vs supply, slope/basin/lake/wetland-
  enhanced deposition, alluvial fan/floodplain/basin accumulation and explicit
  exported-sediment accounting with reported height/sediment errors;
- geological differential erosion using existing sampled rock hardness,
  formation-class resistance, rock exposure, soil class/depth and geological
  layer metadata; no invented mineralogy/strata volume representation;
- `ErodedTerrainSurface` implementing `HeightFunction` and
  `SignedDistanceFunction` through one baked `TerrainColumnGrid` with
  conservative slope bounds/probe-radius distance, preserving the existing
  octree/ray-march contract;
- Open World `terrainConfiguration.erosion` codec, load order (initial
  hydrology -> erosion -> evolved wrapper -> optional final hydrology/fields/
  vegetation/roads/water/forest), logs with counts/volumes/accounting/memory/
  time, explicit `recalculateHydrology` policy and preserved road features
  re-evaluated on the evolved surface;
- `OpenWorldTerrainWidget` Phase 6 controls, regional processing bounds,
  14-mode cached CPU debug preview, sample readout and applied-field summary;
- tests, CPU benchmark, both-generator 14-map fixtures, report/spec/handbook.

Exclusions: full fluid/Navier-Stokes/atmospheric/climate/rainfall simulation,
groundwater, particle sediment simulation, physically exact geological-time
calibration, plate tectonics/planetary geology, replacement terrain/octree/
material mixer, neural erosion and replacement renderer.

## Module and ownership

| File | Public type / role |
|---|---|
| `ErosionConfig.hpp/.cpp` | Scene-local config (`enabled`, seed, grid resolution, iterations, process toggles/strengths, sediment capacity/deposition, geological resistance, slope threshold, caps, regional bounds, multi-scale, recalculate hydrology), sanitize and JSON codec. |
| `ErosionSample.hpp` | POD world-space sample: initial/final/delta height, erosion/deposition depths, hydraulic/thermal/weathering/river incision/alluvial/thermal deposition/sediment transport/deposition, resistance, rock exposure, soil depth, slopes, layer id, exposed bedrock, channel/deposition flags. |
| `ErosionField.hpp/.cpp` | CPU grid baker/simulator; bilinear `sample()`/`sampleCell()`, original/eroded/delta height queries, changed bounds, volumes/accounting errors/timing/memory. |
| `ErodedTerrainSurface.hpp/.cpp` | `HeightFunction` + `SignedDistanceFunction` wrapper baking final evolved heights into one conservative `TerrainColumnGrid`. |

Integration: `OpenWorldTerrainSettings` (`erosion` block under
`terrainConfiguration.erosion`), `SceneContentBuilder::erosionField()`,
`OpenWorldTerrain` pre-road/initial field+hydrology erosion and evolved surface
load order, `OpenWorldTerrainWidget` controls/debug preview,
`MyApp::syncOpenWorldTerrainWidget` field sync. No renderer, shader, material
mixer, descriptor or GPU resource is added.

## Configuration defaults and sanitized ranges

| Field | Default | Range/rule |
|---|---|---|
| `enabled` | `false` | gate for field/wrapper/load-order integration |
| `seed` | `0x45524F53` | deterministic config seed/codec |
| `resolutionMeters` | `64` m | `[8, 512]` world-space grid step |
| `iterations` | `6` | `[1, 64]` deterministic build-time iterations |
| `hydraulicErosion` / `thermalErosion` / `geologicalWeathering` | `true` | independent process gates |
| `multiScale` | `true` | adds coarse-neighbour (stride 2) thermal pass |
| `recalculateHydrology` | `true` | final hydrology on evolved terrain; false reuses pre-erosion hydrology |
| `regionBoundsEnabled` | `false` | optional world XZ region limit |
| `regionMinX/MinZ/MaxX/MaxZ` | ±4096 m | min/max repaired finite; outside region original preserved exactly |
| `erosionIntensity` | `1.0` | `[0, 4]` overall multiplier |
| `simulationScale` | `1.0` | `[0.05, 4]` overall numerical scale |
| `hydraulicStrength` | `1.0` | `[0, 4]` |
| `thermalStrength` | `0.6` | `[0, 4]` |
| `weatheringStrength` | `0.5` | `[0, 4]` |
| `sedimentTransportCapacity` | `1.0` | `[0, 4]` |
| `depositionStrength` | `0.8` | `[0, 2]` |
| `geologicalResistance` | `0.65` | `[0, 1]` influence strength |
| `slopeStabilityThreshold` | `0.85` | `[0.05, 5]` rise/run thermal threshold |
| `maxErosionDepthMeters` | `12` m | `[0, 200]` cumulative per-cell erosion cap |
| `maxDepositionHeightMeters` | `8` m | `[0, 200]` cumulative per-cell deposition cap |

The `.vkscene` `terrainConfiguration.erosion` object reads optional members over
defaults, sanitizes and writes deterministically; absent blocks keep disabled
defaults. Scene-local independence is tested.

## Numerical model and approximations

The field samples original heights, environment properties (slope,
curvature, ridge/valley, geological class/rock exposure/hardness, soil class/
depth/moisture, formation class/structure/layer id/orientation) and hydrology
samples (flow direction, contributing area, relative flow, channel initiation/
membership, runoff, erosion/sediment potential, lake/ocean/wetland flags) once
at grid nodes. Geological resistance is
`clamp(0.22 + 0.52*hardness + 0.26*formationResistance + 0.10*rockExposure - 0.12*soilCoverage, 0.05, 1)`; erosion susceptibility
combines `1 - resistanceInfluence*(resistance-0.15)*0.95` with soil
erodibility (bedrock low, alluvial/sandy/loam high). This is a deterministic
procedural classification, not real mineralogy.

Each iteration performs:

1. **Thermal** (if enabled): fine 8-neighbour pass plus optional coarse
   stride-2 pass (35% weight) for multi-scale hillslope/talus evolution.
   Neighbours steeper than
   `slopeStabilityThreshold * (1 + 0.35*resistanceInfluence*resistance)` with
   positive drop receive transfer weighted by slope, capped by remaining
   erosion budget and 25% of donor-to-lowest-neighbour height difference.
   Donor thermal erosion/recipient thermal deposition are tracked; resistant
   rock sustains steeper slopes. No arbitrary decorative cliff offsets.
2. **Hydraulic + weathering**: detachment rate combines normalized log
   flow accumulation/relative flow, slope term, channel vs hillslope term,
   runoff/erosion potential, susceptibility, configured strengths/scale.
   Channel cells limit incision so evolved channel elevation remains at least
   0.01 m above the downstream neighbour (when valid); lake cells use 0.15x
   hydraulic / 0.35x weathering factors to avoid aggressive subaqueous
   carving; ocean cells are protected. Weathering uses rock exposure,
   slope, resistance and soil cover. Both obey cumulative max erosion cap.
3. **Sediment routing**: upstream-to-downstream order is deterministic
   (`stable_sort` by accumulation, then cell index). Supply (hydraulic+
   weathering detachment plus upstream routed flux) is compared with local
   capacity `transportCapacity * 0.42 * (0.15+0.85*relativeFlow) *
   (0.20+0.80*clamp(slope/0.5,0,1.5)) * susceptibility`; excess settles by
   `clamp(depositionStrength * (0.45 + 0.90*flatness + lake0.5 + wetland0.3),0,1)`,
   capped by max deposition. Remaining sediment routes to the hydrology D8
   downstream cell; outlets/ocean/inactive-region boundaries export it.
   Flat slope transitions/lowlands/basins/lakes accumulate alluvial deposits
   and thermal talus.

The model stores cumulative erosion/deposition separately and preserves
original heights. It reports total eroded/deposited/exported volume and two
diagnostics: height mass-balance residual
`|(sum final - sum original) - (-sum erosion + sum deposition)|` and
sediment accounting residual
`|eroded - deposited - exported| / max(eroded, 1e-9)`. These are accounting
checks for the chosen heightfield approximation, not claims of physical mass
conservation, calibrated erosion rates or geological-time accuracy. No
erosion height offset is treated as an exact SDF distance: the evolved
wrapper bakes one `TerrainColumnGrid` and uses its conservative slope envelope/
probe radius exactly like geological/road wrappers.

## Determinism, tiling and downstream integration

All sampling, iteration order, neighbour order, thermal scratch accumulation,
stable sediment ordering and tie-breaks are deterministic and independent of
thread scheduling/frame timing/octree traversal; the simulation runs once in
the Open World background content build, never per frame. World-space bounds
support negative/large coordinates (tested at -10,000,-8,000 m and
120,000,160,000 m). Regional bounds preserve cells outside exactly; full-grid
results are world-space/chunk-independent. There is no incremental erosion
grid update yet; config/terrain changes rebake explicitly through Apply/
Regenerate. Original terrain is restored by disabling erosion and regenerating
(the evolved wrapper is bypassed and base generator/geological surface used).

Open World load order: base/geological surface $\rightarrow$ internal
environment field + initial hydrology on that surface $\rightarrow$
`ErosionField` iterations $\rightarrow$ `ErodedTerrainSurface` conservative
grid replacing height/SDF surfaces $\rightarrow$ route resolution/linear
features/re-evaluated roads on evolved terrain $\rightarrow$ final
environment/climate/hydrology (or reuse pre-erosion hydrology when
`recalculateHydrology` is false) $\rightarrow$ vegetation density $\rightarrow$
terrain/road/river/lake/water/forest stamping. Existing road features are
preserved and re-evaluated on evolved terrain (logged policy); route planners
and vegetation density consume final evolved-surface fields. Hydrology
recalculation is explicit and one-way — no automatic climate-hydrology-
erosion feedback loop.

## Open World controls, debug and tests/measurements

`OpenWorldTerrainWidget` exposes **Landscape Evolution and Geological Erosion
(Phase 6)**: enable, hydraulic/thermal/weathering toggles, erosion intensity,
simulation scale, hydraulic/thermal/weathering strengths, sediment transport
capacity, deposition strength, geological resistance, slope threshold,
max erosion/deposition caps, resolution, iterations, multi-scale, recalculate
hydrology, regional bounds X/Z min/max, and a 14-channel cached CPU debug
map: original elevation, evolved elevation, erosion depth, deposition height,
hydraulic influence, thermal influence, sediment transport, sediment
accumulation, geological resistance, exposed layers, river incision, alluvial
deposits, terrain change (iterations), resolution/active region; plus world
X/Z sample readout and applied volume/time/memory summary. Offline maps
`scripts/generate_erosion_maps.sh` write 14 maps for both generators.

`scripts/test_erosion_field.sh` (`tests/erosion_field_test.cpp`, 84 checks):
config/codec/sanitize/scene isolation, disabled exact parity, deterministic
rebuild/totals, original recovery, mass/sediment accounting, synthetic
inclined plane, isolated mountain, mountain range, V-shaped valley, river
channel, closed basin, alluvial fan/steep-to-flat transition, steep cliff,
resistance/exposed layers differential erosion, independent process toggles,
multi-scale/iterations, regional bounds, negative/large coordinates, cache
invalidation, evolved environmental/vegetation/linear-feature/hydrology
recalculation, conservative eroded SDF/sign/probe checks and both Classic fBM/
Fibonacci Curves generators. Benchmark
`logs/landscape-evolution-erosion/measurement/erosion_benchmark.json`
(AMD Ryzen 9 6900HX, g++ `-O2`, 28 December 2026; host-dependent): synthetic
2048 m resolution sweep 16/32/64/128 m: 16,641/4,225/1,089/289 cells,
erosion 14.73/3.61/0.94/0.25 ms (hydrology 13.12/3.31/1.00/0.32 ms) and
1,814,917/461,573/119,749/32,549 B; iteration sweep 1/2/4/8 on 1024 m 32 m:
0.660/0.734/0.889/1.232 ms with eroded volume 8,532/17,059/34,093/68,077 m³;
process cases all/hydraulic/thermal/weathering/disabled; sample query 50 ns;
eroded wrapper bake 0.235 ms / 34,144 B. Open World 8.192 km at 64 m: Classic
surface 607 ms + hydrology 55.4 ms + erosion 61.0 ms + wrap 19.9 ms,
16,641 cells / 12,357 changed, eroded 3.27M m³ / deposited 2.39M m³,
accounting error 0; Fibonacci surface 150 ms + hydrology 20.6 ms + erosion
25.2 ms + wrap 16.8 ms, 13,858 changed, eroded 6.22M m³ / deposited 5.65M m³,
error 0; field 1.81 MB + surface 2.11 MB, query 59/56 ns, deterministic;
peak benchmark RSS 18,388 KiB; no new GPU resources.

## Limitations

Procedural deterministic approximations only; no Navier-Stokes/groundwater/
climate/rainfall/particle/geological-time calibration; erosion rates are
dimensionless strengths scaled by resolution/config, not calibrated physical
masses. Single-grid world-space simulation (no stream-power PDE solver, no
implicit diffusion, no mesh erosion, no sub-cell channel geometry); multi-scale
is coarse-neighbour thermal transfer rather than a full multigrid solver.
Geological resistance/layers use static sampled Phase 1/2 surface properties,
not evolving buried strata or a new 3D layer volume; differential erosion
responds to sampled hardness/formation/exposure/soil/layer metadata only.
Thermal talus is local neighbour transfer (one/two cells per iteration),
not angle-of-repose continuum mechanics; deposition uses heuristic
capacity/deposition fractions and sediment routing along D8 samples from
hydrology, not particle transport; lakes may receive sediment but do not
simulate water-depth coupling. Original terrain preserved; no incremental
regional erosion update, no dynamic hydrology/erosion feedback loop, no GPU
evolution shader/texture (CPU-only preprocess; runtime terrain remains the
existing conservative SDF octree path). Phase 7 geological material formation
remains a future phase; no new mineral/soil chemistry is claimed.

## Recommended next phase

Implement Phase 7 geological material formation/stratification consuming
exposed layers/sediment/alluvial/weathering fields from this phase through the
existing material mix/surface properties; later add optional incremental
regional erosion tiles and explicit user-triggered multi-cycle hydrology-
erosion recomputation with measured feedback controls if required.

## Phase 11 integration

Phase 11 orchestrates this system as a named dependency-graph stage in the unified world-generation coordinator; see [`integrated-world-generation.md`](integrated-world-generation.md).

## Phase 12 geological resistance/sample extension

`ErosionField` accepts an optional third constructor argument
`const ErosionResistanceProvider*` (default null preserves exact legacy
behavior) and implements `ErosionSampleProvider`. Its build multiplies
existing geological resistance/susceptibility by the provider's bounded
`geologicalResistanceMultiplier(x,z)`/`erosionRateScale(x,z)`. Phase 12
`GeologicalState` implements the provider from exposed layer material/
resistance/compaction/weathering/fault fracture plus climate/vegetation
heuristics, and delegates hydraulic/thermal/weathering/river-incision events
to the existing solver rather than adding another hydraulic solver. See
[`geological-time-machine.md`](geological-time-machine.md).


## Phase 13 delegation

Phase 6 `ErosionField` remains the only hillslope hydraulic/thermal/weathering/
transport solver. Phase 13 dynamic hydrological evolution optionally delegates
its regional hillslope pass to `ErosionField` (accounting solver metrics
separately), while managing channel meanders/cutoffs, floodplain flooding,
grain-sorted sediment provenance, waterfall retreat, lakes/wetlands/groundwater
and delta/coastal growth itself. Dynamic evolution skips direct Phase 6 erosion
ownership in Stage E/legacy Open World when enabled so only one landscape owner
runs; see [`dynamic-hydrological-landscapes.md`](dynamic-hydrological-landscapes.md).
