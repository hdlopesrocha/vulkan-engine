# Integrated world generation (Phase 11)

Status: live implementation (29 December 2026). Dated evidence, measurements
and test results are in
[`../reports/integrated_world_generation.tex`](../reports/integrated_world_generation.tex);
source, tests, scripts, this specification and the handbook are authoritative
for live behaviour.

## Prerequisite verification and missing dependency

Verified existing and reused:

- Open World scene/settings/widget, Classic fBM and Fibonacci Curves terrain
  surfaces, shared `TerrainColumnGrid`/SDF wrappers and octree raymarching.
- Phase 1/2 `EnvironmentalField`/`GeologicalFormation`/
  `GeologicalTerrainSurface`, Phase 3 vegetation density and tree/grass/SDF
  placement, Phase 4 terrain-aware linear features, Phase 5 hydrology, Phase 6
  erosion/`ErodedTerrainSurface`, Phase 8 climate/weather/seasonal fields,
  Phase 9 atmosphere/sky/cloud/fog/precipitation rendering and Phase 10
  ecosystem/emergent-biome field.
- Existing scene document codec (`terrainConfiguration`), `OpenWorldTerrain`
  deferred rebuild path, `BiomeForestBuilder` and `WorldGeneration`-style
  cancellation/progress patterns (`SceneForestBuild`, `BlenderExport`).

**Missing:** Phase 7 geological material formation has no report
(`docs/reports/geological_material_formation.tex`), specification or runtime.
Phase 11 does not fabricate a Phase 7 layer; Stage F consumes existing Phase
1--2 geological/soil/rock/formation metadata and adds a lightweight
`SurfaceFormationField` substrate/soil/material-distribution stage without
replacing the material renderer. All 32 `EnvironmentProperty` bits remain
occupied; no new bit or environmental field duplication is added.

## Architecture and responsibilities

New Vulkan-free module `src/world/worldgen/` separates:

- **World configuration** (`WorldGenesisConfig`, `WorldGenerationConfig`):
  global seed, map bounds/dimensions, terrain algorithm/parameters,
  environment/formation, climate, hydrology, erosion, surface formation,
  ecosystem, vegetation density, linear features, quality/resolution scale,
  chunk size and enabled stage mask. Existing per-tab `OpenWorldTerrainSettings`
  remains the UI/scene codec and converts to the coordinator snapshot through
  `toWorldGenerationConfig()`; `terrainConfiguration.worldGenesis` and
  `terrainConfiguration.surfaceFormation` are added default-disabled blocks.
- **World generation coordinator** (`WorldGenerationCoordinator`): validates
  the dependency DAG, prepares effective stage configs/seeds/resolutions,
  computes per-stage hashes/invalidation, executes/reuses stages in
  topological order, emits progress, accepts cooperative cancellation, builds
  complete `WorldGenerationData` separately and publishes only on success.
- **World data** (`WorldGenerationData`, `WorldGenerationManifest`,
  `WorldGenerationData` surfaces/fields): base/geological/eroded/road/final
  terrain, environment, climate, hydrology, pre-erosion hydrology, erosion,
  surface formation, ecosystem, vegetation density, linear network,
  environment preparation, manifest and memory accounting.
- **World runtime integration**: `OpenWorldTerrain` consumes coordinator/cache
  outputs for the existing stamping/water/forest pipeline when World Genesis is
  enabled; `MyApp` owns the shared `WorldGenerationCache`, forwards manifest/
  progress/cancel state to `OpenWorldTerrainWidget`, and persists applied Open
  World terrain configuration in `.vkscene` saves. Existing Open World controls
  and renderers remain authoritative; no separate demonstration scene bypasses
  the real systems.

## Dependency graph and stages

Canonical acyclic graph is the A--I chain (custom graphs are supported for
validation):

| Stage | Name | Prerequisite | Existing/new work |
|---|---|---|---|
| A | Foundation | — | Existing selected Classic fBM/Fibonacci surface with deterministic stage-derived seeds/resolutions. |
| B | Geological Structure | A | Existing optional `GeologicalTerrainSurface` + initial `EnvironmentalField`. |
| C | Climate | B | Existing `ClimateField` (including orography/wind/solar/snow) attached to environment. |
| D | Hydrology | C | Existing climate runoff grid + `HydrologyField` (priority-flood/D8-MFD channels/watersheds/lakes/wetlands). |
| E | Landscape Evolution | D | Existing `ErosionField` + `ErodedTerrainSurface`; explicit policy: if `recalculateHydrology`, rebuild environment over evolved heightfield and hydrology with climate runoff; pre-erosion hydrology preserved separately; optional `recalculateHydrology=off` explicitly reuses pre-erosion hydrology. |
| F | Surface Formation | E | Existing final environmental field over evolved terrain + new `SurfaceFormationField` (substrate/material/soil/exposure/alluvial/organic/forest-soil potential) consuming environment/hydrology/erosion/climate. |
| G | Ecosystems | F | Existing `EcosystemField` consuming final environment/climate/hydrology and optional Stage F surface field (bounded fertility/moisture adjustment); includes continuous niches/competition/succession/forest structure/floor/root-soil/biomes. |
| H | Linear Features | G | Existing `LinearRoutePlanner::resolveRequests`, `LinearFeatureNetwork::build`, optional `RoadModifiedTerrainSurface`; preserves authored features and responds to terrain/geology/hydrology/route constraints. |
| I | Environment Preparation | H | Final runtime climate refresh over final terrain/hydrology, final `EnvironmentalField`, `VegetationDensityField` with linear clearance + default profiles, and `WorldEnvironmentPreparation` season/weather/atmosphere/material-tint inputs. |

`WorldGenerationDependencyGraph` supports `addDependency`, `removeDependency`,
prerequisite/dependent queries, prerequisite closure, deterministic topological
ordering, validation (unknown mask bits, self-dependency, missing prerequisite
for enabled stage, cycle path) and transitive invalidation. Enabled stages must
include their prerequisites; valid subsets are dependency-closed configurations
(e.g. prefix A..D for hydrology without erosion). When World Genesis is enabled
the stage mask is authoritative for which stages execute; per-stage config
blocks parameterize them. When disabled, legacy Open World path is unchanged.

## Deterministic identity and independent streams

- `kWorldGenerationAlgorithmVersion = "phase11-worldgen-v1"`.
- `makeWorldIdentity()` computes `configHash` with deterministic
  `documentJsonHash(config.toJson())` and a stable `worldId`
  `wg1-<configHash>-<seed>`; `seed`, algorithm version and config hash are
  stored in the manifest.
- `worldGenerationStageSeed(worldSeed, stage, baseSeed, stream)` uses a stable
  SplitMix64-based mixing of world seed, stage salt, base seed and substream.
  Effective config derives separate seeds for environment/geology, climate,
  hydrology, erosion, linear features, ecosystems, vegetation density, Classic
  fBM flatten/ridge seeds and Fibonacci seed. Changing one stage's config/seed
  only changes that stage and graph dependents; e.g. climate seed invalidates
  C--I only, vegetation density invalidates I only, material appearance
  invalidates none.
- Stage config hashes include stage-specific configuration, effective seeds,
  resolutions, bounds and algorithm version. Climate bake hash excludes runtime
  `season`, `seasonTransition`, `weatherState`, `weatherTransitionSeconds` and
  `temperatureOffsetC` (owned by Stage I); `precipitationIntensity` remains in
  climate bake because it drives hydrology runoff. `SurfaceFormationConfig::
  materialTint` is presentation-only and excluded from all stage hashes.
- Stage output IDs mix world config hash, stage algorithm version, stage config
  hash and prerequisite output IDs; reused and freshly generated compatible
  stages therefore produce identical IDs. Manifest JSON excludes host timing
  and large runtime structures so identical seed/config produce byte-identical
  serialized manifests.
- Determinism does not depend on thread scheduling, chunk request order,
  request/cache order or global mutable RNGs; parallel coordinator runs with
  identical config compare equal in tests. Floating-point determinism is for
  the same build/host/platform; bit-identical GPU results across different
  hardware are not promised.

## Generation quality and resolution

`WorldGenerationQuality` Draft/Standard/High scales field grid resolutions
(`2.0/1.0/0.5`) multiplied by `genesis.resolutionScale` (clamped `[0.25,4]`):
environment sample step, climate/hydrology/erosion/surface/ecosystem grid
steps. The final terrain SDF lattice/column contract stays on the existing
Open World 16 m octree tile, preserving raymarching/SDF compatibility.

## Regional, chunk and incremental generation

- `WorldGenerationChunkGrid` deterministically partitions bounds by
  `chunkSizeMeters` with negative/large coordinate support and clipped edge
  chunks; `WorldChunkSampler::sampleChunk` samples shared world-space fields
  (height/environment/climate/hydrology/erosion/surface/ecosystem) in
  deterministic row-major order including chunk-boundary endpoints, so chunk
  request order and scheduling cannot change results and adjacent chunk
  boundaries agree.
- `WorldGenerationCoordinator::generate(config, previous, ...)` reuses cached
  outputs for unchanged compatible stages (`Reused`) and rebuilds only
  invalidated stages plus dependents. `regenerateStages(..., forceMask)`
  forces selected stages + dependents. Complete new data is built separately;
  `WorldGenerationCache::publishResult` replaces the active data only on
  success, preserving previous data on cancellation/failure.
- `regenerateRegion(config, region, previous, ...)` re-evaluates Stage F
  `SurfaceFormationField::rebuildRegion` and Stage G
  `EcosystemField::rebuildRegion` derived cells from compatible previous data
  inside the inclusive XZ rectangle, preserving outside values and marking
  F/G regional in the manifest. Existing field APIs lacking regional rebuild
  are reused rather than falsely claimed incremental; changes to terrain,
  climate, hydrology or erosion rebuild their dependency stages globally.

## Manifest and reproducibility

`WorldGenerationManifest` format version 1 contains: world id, algorithm
version, seed, config hash, enabled/completed/rebuilt/reused/skipped masks,
dependencies (per-stage prerequisite masks), per-stage algorithm version,
status, config hash, output id, regional flag and message, plus compact
metadata. `toJson()`/`fromJson()` round-trip deterministic fields; `complete()`
checks enabled stages are completed/reused; `compatible(version)` checks format
and algorithm version. Same seed/configuration/algorithm versions reproduce
the same manifest and generated field samples/ids. Host timing is kept only in
transient stage results for logs/UI and not serialized.

## Surface formation, soil and materials

`SurfaceFormationField` (Stage F, Stage 11 new, in `src/world/environment/`)
runs on a world-space grid (`SurfaceFormationConfig.resolutionMeters`) and
samples existing environment (geological/soil/rock/moisture), hydrology
(water/flood/wetland/channel), erosion (exposed bedrock, sediment, deposition
zones) and climate (soil moisture/moisture availability). It computes bounded
exposed rock, soil depth/fertility, moisture/wetness, organic matter, alluvium,
sand, gravel, clay, loam, forest-soil potential and normalized substrate/
material weights (Bedrock/Gravel/Sand/Alluvium/Loam/Organic), with summaries
and regional `rebuildRegion()`. It is a generation/debug/material-hint field
consumed by Stage G ecosystem suitability (bounded soil fertility/moisture
adjustment) and widget/offline maps; existing material mixing/rendering
systems remain responsible for rendering and are not replaced. Existing
Phase 8 snow/wetness and Phase 10 forest floor/root-soil outputs remain the
corresponding surface appearance/ecological paths.

## Open World controls, persistence and debug

`OpenWorldTerrainWidget` adds **World Genesis - Integrated Procedural World
Formation (Phase 11)**: enable; world seed; Draft/Standard/High quality;
resolution scale; chunk size; read-only world extent; preserve authored linear
features; allow regional generation; A--I enabled stage checkboxes with
manifest statuses; regeneration selection toggles; Generate World; Regenerate
Selected Stages; Rebuild Invalidated Stages (computed via
`WorldGenerationCoordinator::invalidatedStages`); Reset to Original Generated
Terrain (disables erosion/road terrain modification while preserving authored
linear features); Restore Saved Configuration; Cancel Generation; progress bar,
error/current-stage/message and manifest stage readout; 13-channel cached CPU
debug preview (geological regions, elevation, slope, climate, precipitation,
watersheds, rivers, erosion, soil, materials, biomes, species density, stage/
chunk boundaries). `OpenWorldTerrainWidget` receives the applied
surface-formation field, manifest/progress and cancel callback from `MyApp`;
`MyApp::saveActiveSceneDocument()` writes applied Open World
`terrainConfiguration` back into saved `.vkscene` recipes so configuration/
stage settings restore with the scene. Debug channels are CPU previews, not
new GPU `DebugMode` IDs/passes/textures.

## Existing terrain/rendering preservation and exclusions

Classic fBM, Fibonacci Curves, selectable configurations, `TerrainColumnGrid`/
conservative SDF wrappers, octree raymarching, water renderer, biome forest,
tree/grass/SDF placement and material/weather/atmosphere renderers are
unchanged. Phase 11 adds no replacement renderer/SDF/hydrology/vegetation/
material system, no planetary/real-world geological prediction, no full
geological time simulation, no neural generation, no multiplayer sync and no
automatic destruction of user-authored scene content. World Genesis default is
off; legacy scenes preserve exact behavior.

## Tests, benchmark and evidence

- `scripts/test_world_generation.sh` (`tests/world_generation_test.cpp`, **229
  checks, 0 failures**): stage names/versions/quality; dependency graph
  ordering/missing prerequisites/cycles/self-dependency/unknown bits/removal/
  reset/invalidation; config/sanitize/JSON/OpenWorld codec/conversion/scene
  isolation; identity determinism/config sensitivity; effective seeds/
  resolutions/quality/independent streams/stage hashes; surface field
  validity/weights/regional rebuild/invalid inputs/hydrology response; chunk
  grid bounds/negative-large coordinates/adjacent boundary continuity/order
  determinism; full staged generation and field validity; manifest
  completeness/content/round-trip/compactness/algorithm compatibility;
  deterministic and parallel generation; release-layout finite samples;
  hydrology/watershed/downstream coherence; erosion changes/accounting/original
  preservation; climate->hydrology response; erosion recalculation policy;
  original terrain restoration; selective reuse/forced/vegetation/material
  appearance/erosion changes; Stage F->G ecosystem feedback; authored feature
  preservation + route resolution + road-modified terrain; cache publish/
  cancel/failure retention; failed Foundation stage recovery/retry; Fibonacci
  path; coordinator cyclic graph rejection.
- `scripts/bench_world_generation.sh` (`tests/world_generation_benchmark.cpp`)
  writes fresh JSON under `logs/integrated-world-generation/measurement/`:
  quality sweep/per-stage timings/memory, selective regeneration cases
  (including no-op material appearance and regional derived rebuild), chunk
  sampling and both Open World generators (Classic/Fibonacci) with
  determinism checks.
- `scripts/generate_world_generation_maps.sh`
  (`tests/world_generation_debug_maps.cpp`) writes 13 channel PPM/PNG maps,
  compact manifest JSON and summary JSON for both generators under
  `logs/integrated-world-generation/debug-maps/`.
- Maximum-quality runtime evidence under
  `logs/integrated-world-generation/` covers Classic fBM and Fibonacci Curves
  Open World scenes with World Genesis enabled (all stages generated, 1280×720,
  validation clean, forest/ecosystem integration).
- Standalone scripts linking `OpenWorldTerrainSettings.cpp` were updated for
  `SurfaceFormationConfig.cpp`, `WorldGenesisConfig.cpp`,
  `WorldGenerationQuality.cpp`, `WorldGenerationConfig.cpp` and required
  geometry/zlib link dependencies; scripts compiling `EcosystemField.cpp`
  include `SurfaceFormationField.cpp`/`ErosionField.cpp`.

## Limitations

Existing procedural systems remain approximations; Phase 7 geological material
formation is unimplemented; Stage F is a heuristic soil/substrate field, not
geochemistry or a material renderer; Stage I runtime weather/atmosphere
preparation exposes values for existing runtime consumers but does not replace
`WeatherSystem`/Phase 9 renderer; regional rebuild is limited to derived
Stage F/G fields; changed stage algorithms invalidate via explicit version
strings rather than migrating old cached data; no planetary scale, real-world
prediction, full geological time simulation, GPU universe fields or
multiplayer synchronization; host-dependent timings and only 1280×720 headless
runtime evidence are claimed.

## Phase 12 geological time integration

`WorldGenerationConfig` adds `GeologicalTimelineConfig geologicalTime`
(serialized as `terrainConfiguration.geologicalTime`, default disabled).
`effectiveConfig()` derives its seed from the world seed/Stage E stream,
scales its resolution with quality and enables it only when Stage E is
enabled. When enabled, Stage E runs `GeologicalTimeMachine` over the Stage B
surface with the existing climate/hydrology/environment/erosion configs,
replaces the direct Phase 6 erosion surface with
`GeologicalEvolvedTerrainSurface`, exposes `WorldGenerationData::geologicalEvolution`/
`geologicalEvolvedSurface`, rebuilds final environment/hydrology over evolved
terrain/final sea level with the state exposure provider and passes the state
as `SurfaceFormationField` erosion provider. Timeline config edits invalidate
Stage E--I; unchanged runs reuse the cached timeline and dependents. See
[`geological-time-machine.md`](geological-time-machine.md).


## Phase 13 hydrological evolution in Stage E

`WorldGenerationConfig` adds `hydrologicalEvolution` (Stage seed stream 3,
quality-scaled resolution 8--128 m, enabled only with Stage E). Stage E runs
optional Phase 12 geological time first and then the Phase 13 dynamic
hydrological landscape simulation over the evolved surface, stores
`WorldGenerationData::hydrologicalEvolution`/`hydrologicalEvolvedSurface`,
applies height deltas to `GeologicalState`, updates effective water level and
passes the provider to final environment/hydrology/Stage F--I. Cancellation is
propagated into the simulation, and config changes invalidate Stage E and its
dependents. See [`dynamic-hydrological-landscapes.md`](dynamic-hydrological-landscapes.md).

## Phase 14 persistent ecology in Stage G

`WorldGenerationConfig` adds `ecologicalEvolution` (`EcologicalEvolutionConfig`,
stage seed stream 1, quality-scaled resolution 8--256 m, enabled only with
Stage G). Stage G builds the optional Phase 10 ecosystem field and then
initializes/simulates `EcologicalWorld` over the environment/surface/ecosystem
inputs, stores `WorldGenerationData::ecologicalWorld`/`ecologicalRenderSnapshot`
and reports memory. Stage G config hash/invalidation/cache reuse/cancellation
cover the ecological config/output; unchanged runs reuse both. See
[`persistent-living-worlds.md`](persistent-living-worlds.md).
