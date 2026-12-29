# `src/world/worldgen/`

Vulkan-free Phase 11 integrated world-generation architecture. It coordinates
the existing terrain, geological/environmental, climate, hydrology, erosion,
surface formation, ecosystem, vegetation-density and linear-feature systems
through an explicit dependency DAG, deterministic world identity and
manifest, independent per-stage random streams, selective regeneration,
regional/chunk sampling and cooperative cancellation.

**API reference:** [API.md](API.md)  
**Specification:** [`docs/specs/integrated-world-generation.md`](../../../docs/specs/integrated-world-generation.md)  
**Dated evidence:** [`docs/reports/integrated_world_generation.tex`](../../../docs/reports/integrated_world_generation.tex)

The module owns **no GPU resources** and does not replace any terrain renderer,
SDF/octree architecture, hydrology, material, vegetation or weather renderer.
World Genesis is disabled by default in `OpenWorldTerrainSettings` so existing
scenes preserve exact legacy generation and placement behavior.

## Files

| File | Public type / role |
|---|---|
| `WorldGenerationStage.hpp/.cpp` | `WorldGenerationStage` A--I (Foundation, Geological Structure, Climate, Hydrology, Landscape Evolution, Surface Formation, Ecosystems, Linear Features, Environment Preparation), count, names/letters/parser, per-stage algorithm versions and bit masks. |
| `WorldGenerationStageStatus.hpp` | `WorldGenerationStageStatus` (Pending/Running/Completed/Reused/Skipped/Failed/Cancelled) and names. |
| `WorldGenerationQuality.hpp/.cpp` | `WorldGenerationQuality` (Draft/Standard/High) and resolution scales. |
| `WorldGenerationSeed.hpp/.cpp` | `worldGenerationSplitMix64` and independent `worldGenerationStageSeed(worldSeed, stage, baseSeed, stream)`. |
| `WorldGenerationDependencyGraph.hpp/.cpp` | Acyclic canonical A->I dependency graph; custom graph construction, prerequisite/dependent queries, deterministic topological order, missing-prerequisite/self/cycle validation, transitive invalidation and prerequisite closure. |
| `WorldGenesisConfig.hpp/.cpp` | Scene-local orchestration block serialized as `terrainConfiguration.worldGenesis` (enabled, seed, quality, resolution scale, world size, chunk size, enabled stage mask, authored-feature preservation, regional generation, transient force-regeneration mask). |
| `WorldGenerationConfig.hpp/.cpp` | Complete value snapshot of existing generation blocks/terrain parameters plus genesis, bounds, water level and terrain tile size; `sanitize()` and deterministic JSON serialization for identity/hash. |
| `WorldIdentity.hpp/.cpp` | `WorldIdentity` / `makeWorldIdentity` / `worldGenerationConfigHash` from seed, normalized configuration and `kWorldGenerationAlgorithmVersion`. |
| `WorldGenerationStageResult.hpp` | Per-stage manifest result (status, config hash, output id, regional flag, duration for UI/logs, message). |
| `WorldGenerationManifest.hpp/.cpp` | Compact reproducible manifest (`formatVersion=1`, world identity, seed, algorithm version, config hash, stage masks, dependency masks, stage config/output hashes/status, optional region); JSON codec; excludes wall-clock timing and large runtime structures. |
| `WorldGenerationProgress.hpp` | Live/completed progress snapshot (current stage, overall/stage progress, completed/rebuilt/reused/failed masks, message/error, running/cancelled/failed flags). |
| `WorldEnvironmentPreparation.hpp` | Stage I runtime season/weather/atmosphere parameter snapshot and presentation-only material tint. |
| `WorldGenerationRegion.hpp` | Inclusive world-space XZ rectangle. |
| `WorldGenerationChunkGrid.hpp/.cpp` | Deterministic chunk partition/coordinate/bounds/index mapping for regional generation. |
| `WorldGenerationChunkSample.hpp` | Deterministic world-space chunk sample POD. |
| `WorldChunkSampler.hpp/.cpp` | Deterministic chunk sampler over shared world-space generated fields (height, environment, climate, hydrology, erosion, surface, ecosystem), independent of chunk request order. |
| `WorldGenerationData.hpp/.cpp` | Immutable output bundle: base/geological/eroded/road/final terrain surfaces, environment/climate/hydrology/pre-erosion-hydrology/erosion/surface/ecosystem/vegetation-density fields, linear network, environment preparation and manifest; memory accounting. |
| `WorldGenerationResult.hpp` | One coordinator pass result (success/cancelled/error/data/progress); failures/cancellations carry no partial data. |
| `WorldGenerationCache.hpp/.cpp` | Thread-safe scene-independent cache/latest data/manifest/progress/cancel flag shared across Open World rebuilds; failed/cancelled passes keep previous data active. |
| `WorldGenerationDebugChannel.hpp` | 13 CPU diagnostic channel identifiers/names (geological regions, elevation, slope, climate, precipitation, watersheds, rivers, erosion, soil, materials, biomes, species density, stage/chunk boundaries). |
| `WorldGenerationCoordinator.hpp/.cpp` | Effective config/seed/resolution preparation, per-stage config hashes, dependency invalidation, full/selective/forced/regional generation with reuse, progress callbacks, cooperative cancellation and failure recovery. |

## Stage pipeline

Canonical dependency chain (each stage's output ID mixes its stage config hash,
algorithm version, world config identity and prerequisite output IDs):

1. **A Foundation** — selected Classic fBM/Fibonacci terrain surface with
   deterministic stage seeds.
2. **B Geological Structure** — optional `GeologicalTerrainSurface` wrapper and
   initial `EnvironmentalField`.
3. **C Climate** — spatial `ClimateField` attached to the environment.
4. **D Hydrology** — climate runoff input + terrain-aware `HydrologyField`.
5. **E Landscape Evolution** — `ErosionField` + `ErodedTerrainSurface`;
   explicit policy recalculates hydrology on evolved terrain when configured,
   preserving pre-erosion hydrology separately.
6. **F Surface Formation** — final environmental field over evolved terrain +
   `SurfaceFormationField` (soil/material/exposure/alluvial/organic outputs)
   consuming environment, hydrology, erosion and climate.
7. **G Ecosystems** — `EcosystemField` consuming the Stage F surface field
   (bounded soil/moisture adjustment) and final environmental/climate/hydrology.
8. **H Linear Features** — resolves authored/route-request features against the
   generated environmental field via existing `LinearRoutePlanner`, builds
   `LinearFeatureNetwork` and optional conservative `RoadModifiedTerrainSurface`;
   authored features are preserved.
9. **I Environment Preparation** — final runtime climate refresh over final
   terrain/hydrology, final environmental field, `VegetationDensityField` with
   linear-feature clearance, and runtime season/weather/atmosphere/material-tint
   preparation.

When World Genesis is enabled the stage mask is authoritative: a stage runs when
its bit is set, and its existing config block only parameterizes that stage.
Disabled scenes call the legacy Open World path unchanged.

## Determinism, invalidation and integration

- **Identity:** `makeWorldIdentity()` hashes the normalized configuration
  snapshot (including seed/terrain/fields/stages/bounds) and global algorithm
  version into `worldId`/`configHash`. Stage config hashes exclude runtime
  season/weather from Climate and material tint from generation stages so those
  changes do not rebuild ecosystems; Stage I owns runtime preparation.
- **Independent streams:** each stage derives its seed from the world seed,
  stable stage salt, optional base seed and substream; changing climate seed
  only invalidates Climate and dependents, changing vegetation density only
  Environment Preparation, changing material appearance invalidates no stage.
- **Selective regeneration:** `WorldGenerationCoordinator::generate()` reuses
  compatible cached stage outputs from the previous `WorldGenerationData`;
  `regenerateStages()` forces selected stages plus transitive dependents;
  `invalidatedStages()` previews the graph-invalidated mask for UI/benchmarks.
  A new data bundle is built separately and published only after every enabled
  stage completes, so failed/cancelled runs never partially replace the active
  world (`WorldGenerationCache::publishResult`).
- **Regional/chunk generation:** `WorldGenerationChunkGrid` and
  `WorldChunkSampler` provide deterministic chunk bounds/indexing/sampling over
  shared world-space fields, preserving cross-chunk hydrological/vegetation/
  terrain continuity and request-order independence. `regenerateRegion()`
  re-evaluates Stage F `SurfaceFormationField` and Stage G `EcosystemField`
  derived cells inside a region via their existing `rebuildRegion()` methods
  from compatible previous data, preserving outside values and marking the
  manifest regional. Field types without regional APIs are reused rather than
  pretending to be incrementally recomputable; changed terrain/climate/erosion
  stages rebuild through the dependency graph.
- **Cancellation/progress:** `generate()` checks a cooperative atomic cancel
  flag between/around stages and emits `WorldGenerationProgress` callbacks.
  `WorldGenerationCache` exposes the cancel flag/progress to the widget.
- **Open World/runtime integration:** `OpenWorldTerrainSettings` serializes
  `worldGenesis` and `surfaceFormation`, converts to `WorldGenerationConfig`,
  and `OpenWorldTerrain::loadScene()` runs the coordinator when enabled, assigns
  all resulting surfaces/fields/manifest/data and shares the cache through
  `scene::LoadOptions`. `MyApp` owns the cache, publishes state to the widget
  and persists applied Open World terrain configuration in `.vkscene` saves.
  `OpenWorldTerrainWidget` exposes enable/seed/quality/resolution/chunk/stage
  controls, Generate World, Regenerate Selected Stages, Rebuild Invalidated
  Stages, Reset to Original Generated Terrain, Restore Saved Configuration,
  Cancel Generation, progress/manifest readout and a 13-channel cached CPU
  debug preview.

## Limitations

This is an integration/orchestration architecture over existing procedural
systems, not a new scientific simulation. Phase 7 geological material formation
remains unimplemented; Stage F uses existing Phase 1--2 geological/soil/rock/
formation metadata and adds a lightweight substrate/surface field, not a
replacement material renderer. Stage revisions are explicit algorithm version
strings, not automatic field-level migration of old cached data. No GPU field
storage, planetary simulation, real-world geological prediction, neural world
generation, multiplayer synchronization or automatic destruction of authored
content is implemented. `regenerateRegion()` covers derived Stage F/G fields
only; full terrain/hydrology/erosion changes require their dependency stages to
rebuild.

## Phase 12 geological time Stage E integration

`WorldGenerationConfig`/`OpenWorldTerrainSettings` add default-disabled
`geologicalTime` (`GeologicalTimelineConfig` serialized as
`terrainConfiguration.geologicalTime`). When enabled in Stage E,
`WorldGenerationCoordinator` runs `GeologicalTimeMachine`, stores
`WorldGenerationData::geologicalEvolution` and `geologicalEvolvedSurface`,
updates `effectiveWaterLevelMeters` to final sea level, and rebuilds final
environment/hydrology/Stage F/G/H/I over the evolved surface with the
`GeologicalState` exposure/erosion providers. Timeline configuration changes
invalidate Stage E--I and unchanged runs reuse the cached timeline. See
`docs/specs/geological-time-machine.md`.


## Phase 13 dynamic hydrological Stage E integration

`WorldGenerationConfig`/`OpenWorldTerrainSettings` add default-disabled
`hydrologicalEvolution` (`HydrologyEvolutionConfig`, serialized under
`terrainConfiguration.hydrologicalEvolution`, derived from stage seed stream
3 and quality-scaled resolution 8--128 m). When enabled in Stage E,
`WorldGenerationCoordinator` first runs `GeologicalTimeMachine` if configured,
then `HydrologyEvolutionSimulator` over the evolved surface (passing existing
climate/environment/hydrology/geological state/configs and cancellation token),
stores `WorldGenerationData::hydrologicalEvolution` and
`hydrologicalEvolvedSurface`, applies surface deltas back into
`GeologicalState` via `applySurfaceDeltaField`, sets effective water level,
rebuilds final environment/hydrology with the dynamic provider and forwards
the provider to Stage F/G/I. Without geotime the dynamic pass owns Stage E and
direct Phase 6 erosion is skipped. Config changes invalidate Stage E and
dependents; unchanged runs reuse cached output; cancellation maps to a clean
cancelled result.

## Phase 14 persistent ecological Stage G integration

`WorldGenerationConfig`/`OpenWorldTerrainSettings` add default-disabled
`ecologicalEvolution` (`EcologicalEvolutionConfig`, serialized under
`terrainConfiguration.ecologicalEvolution`, stage seed stream 1, quality-scaled
resolution 8--256 m, enabled only with Stage G). Stage G creates and simulates
`EcologicalWorld` after the existing ecosystem field when configured, stores
`WorldGenerationData::ecologicalWorld` and `ecologicalRenderSnapshot`, reports
their memory, propagates cancellation, and includes the config in Stage G hash/
invalidation/cache reuse. Unchanged runs reuse the cached ecological state and
snapshot. See `docs/specs/persistent-living-worlds.md`.


## Phase 15 persistent wildlife Stage G integration

`WorldGenerationConfig`/`OpenWorldTerrainSettings` add default-disabled
`wildlife` (`WildlifeConfig`, serialized under `terrainConfiguration.wildlife`,
stage seed stream 2, quality-scaled resolution 8--256 m, enabled only with
Stage G). Stage G creates `WildlifeWorld` after the optional ecological world
when configured (passing environment/surface/ecological inputs, optional
`initialSimulationYears` warm-up with cancellation), stores
`WorldGenerationData::wildlifeWorld` and `wildlifeRenderSnapshot`, reports
their memory, and includes the config in Stage G hash/invalidation/cache
reuse. See `docs/specs/wildlife-ecosystem-simulation.md`.


## Phase 16 insect ecology Stage G integration

`WorldGenerationConfig`/`OpenWorldTerrainSettings` add default-disabled
`insectEcology` (`InsectEcologyConfig`, serialized under
`terrainConfiguration.insectEcology`, stage seed stream 3, quality-scaled
resolution 8--256 m, enabled only with Stage G). Stage G creates
`InsectEcologyWorld` after the optional ecological world and before wildlife
when configured (passing environment/surface/ecological inputs and running
optional warm-up years with cancellation), stores
`WorldGenerationData::insectEcologyWorld` and `insectRenderSnapshot`, reports
memory, wires `WildlifeWorld::setInsectFoodProvider()` when both are enabled,
and includes the config in Stage G hash/invalidation/cache reuse. See
`docs/specs/insect-ecology-pollination-soil-networks.md`.
