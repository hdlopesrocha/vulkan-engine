# `src/world/`

Vulkan-free world/domain layer (tier 2). Depends only on `src/core` and
`src/geometry`; renderers, UI and app code may depend on it, never the reverse.

**API reference:** [API.md](API.md)

## Submodules

| Folder | Role |
|---|---|
| [`lighting/`](lighting/README.md) | Directional/point lights and `LightCollection`. |
| [`weather/`](weather/README.md) | `WeatherSystem`, seasons/time-of-day, sky/cloud/atmosphere/water/wind/snow settings. |
| [`planetary/`](planetary/README.md) | Persistent Moon octree/terrain and persistent global Earth representation/terrain refinement over the core planetary frames, existing octree/SDF and chunk residency, plus TASK 04 spherical Earth atmosphere model, volumetric spherical cloud model, deterministic 8-state Earth weather profiles and renderer frame builder ([API](planetary/API.md)); also the Task-01 `MoonToEarthJourney` fixture. |
| [`vegetation/`](vegetation/README.md) | Material vegetation rules, forest configuration/distribution, grass placement and clump helpers. |
| [`trees/`](trees/README.md) | Procedural tree framework (attractor/growth/geometry/foliage/species), tree-biome catalogues, layer foliage assets and impostor placement/baking. |
| [`plants/`](plants/README.md) | Fibonacci desert plant families, generators and caches. |
| [`landmarks/`](landmarks/README.md) | Building/infrastructure/statue SDF models and OSM forest/water area readers. |
| [`characters/`](characters/README.md) | Character instances, deterministic walking/running gait, procedural locomotion/balance/IK/gesture runtime, analytic ground surfaces and Human Walk/Locomotion Animation Studio project builders. |
| [`layers/`](layers/README.md) | Scene `Layer` container, renderer type and impostor/foliage layer descriptors. |
| [`terrain/`](terrain/README.md) | Open World terrain generators and shared heightfield/SDF helpers: Classic fBM `OpenWorldSurface`, independent `FibonacciTerrainSurface`/`FibonacciCurveNetwork`, parameters, and `TerrainColumnGrid`. |
| [`environment/`](environment/README.md) | Scene-local CPU `EnvironmentalField`, geological formation/surface wrappers, geological/soil classes and property masks (Phases 1–2). |
| `climate/` | Optional Phase 8 deterministic spatial `ClimateField`, terrain orography/wind/moisture/snow/season queries, presets and config/codec. |
| [`worldgen/`](worldgen/README.md) | Optional Phase 11 integrated world-generation coordinator: `WorldGenerationStage` dependency DAG, `WorldGenesisConfig`/`WorldGenerationConfig`, deterministic stage streams, `WorldIdentity`/`WorldGenerationManifest`, `WorldGenerationCache`, selective/regional regeneration, chunk sampler, debug channels and `WorldGenerationData` over existing terrain/environment/climate/hydrology/erosion/surface/ecosystem/linear/vegetation systems. |
| [`ecosystem/`](ecosystem/README.md) | Optional Phase 10 deterministic CPU `EcosystemField`: species profiles/niches, competition, succession, disturbance/recovery, forest structure/floor, root/soil outputs, continuous biomes and placement-debug queries; Phase 14 adds life-history traits to the immutable species profiles. |
| [`wildlife/`](wildlife/README.md) | Optional Phase 15 persistent wildlife/animal ecosystem: `WildlifeWorld` (data-driven species profiles/catalogue, needs-driven deterministic behaviors, terrain-aware navigation, social groups, predator-prey dynamics, bounded feeding/seed/nutrient ecological feedback, reproduction/regulation, migration/region transfers, hierarchical individuals/cohorts, checkpoints/serialization, metrics/snapshots, 12-channel CPU debug maps), default-disabled `WildlifeConfig` (`terrainConfiguration.wildlife`) and `WildlifeRenderSnapshot`; paired with `src/render/passes/wildlife/WildlifeRenderer` for shared dynamic-SDF body batching. Task 05 adds read-only `wildlife/ground/` providers (see [`wildlife/ground/README.md`](wildlife/ground/README.md)). |
| [`ecology/`](ecology/README.md) | Optional Phase 14 persistent living worlds/long-term ecological evolution: `EcologicalWorld` (individual trees/shrubs + cohorts, growth/stress/competition, deterministic dispersal/regeneration, mortality/deadwood/litter/decomposition/recycling, climate/disturbance response, emergent succession, hierarchical representation, metrics/cache, incremental region refresh, versioned serialization/checkpoints/replay, stable world/region IDs), immutable `EcologicalRenderSnapshot`, configuration/codec and 12-channel CPU debug maps. |
| `erosion/` | Optional Phase 6 `ErosionField` hydraulic/thermal/weathering/sediment solver and `ErodedTerrainSurface` conservative wrapper. |
| [`hydrology/`](hydrology/README.md) | Optional Phase 5 terrain-aware hydrology routing/rivers/lakes/wetlands, water stamping and road interaction, extended with Phase 13 deterministic dynamic river/flood/sediment/lake/wetland/delta/waterfall evolution and conservative `HydrologyEvolvedTerrainSurface`. |
| `linear/` | Optional Phase 4 terrain-aware road/path curves, profiles, route planning and `RoadModifiedTerrainSurface`. |
| [`scenes/`](scenes/README.md) | Scene documents (`Scene`, `LocalScene`, `RemoteScene`), generic document builders/components, `.vkmodel` landmark documents, forest builders/caches, test catalogue and offline Blender export. |

`SceneManager`, `SceneTab`, `SceneTypeRegistry` and `SceneMaterialController`
live in `src/app/scenes/`; `SceneMaterialTable` lives in
`src/geometry/materials/`; `World` and `SceneDebugOverlayController` live in
`src/render/scene/`; remote chunk wire records live in `scenes/remote/protocol/`.

## Phase 12 geological time module

[`geotime/`](geotime/README.md) is the Vulkan-free deep-time geological time
machine (`GeologicalTimeMachine`, `GeologicalState`, timeline/events/presets,
strata/folds/faults, glacial/coastal/volcanic approximations, conservative
`GeologicalEvolvedTerrainSurface`, cross-section/debug maps). `environment/`
adds `GeologicalExposureProvider`; `erosion/` adds
`ErosionResistanceProvider`/`ErosionSampleProvider`; `worldgen/` runs the
timeline in Stage E when `terrainConfiguration.geologicalTime` is enabled and
interoperates with legacy Open World/widget/runtime evidence. See
[`docs/specs/geological-time-machine.md`](../../docs/specs/geological-time-machine.md).


## Phase 13 dynamic hydrological landscapes

[`hydrology/`](hydrology/README.md) now also contains the optional Phase 13
dynamic hydrological landscape/river evolution module
(`HydrologyEvolutionSimulator`/`HydrologyEvolutionField`,
`HydrologyEvolvedTerrainSurface`, `HydrologyLandscapePreset`, sediment/lake/
waterfall/delta records and 12-channel debug maps). It extends the existing
`HydrologyField`/`ErosionField`/`GeologicalState`/`EnvironmentalField`/
`SurfaceFormationField` systems with dynamic channels/meanders/cutoffs/oxbows,
floods/levees/soil, conserved grain-sorted sediment/provenance, river incision
and waterfall retreat, lake/wetland/groundwater evolution and delta/coastal
growth. `environment/` adds `HydrologicalLandscapeProvider`; `geotime/` adds
`GeologicalState::applySurfaceDeltaField`; `worldgen/` runs the evolution in
Stage E after geological time when `terrainConfiguration.hydrologicalEvolution`
is enabled; legacy Open World/widget/runtime integrate the same pass. See
[`docs/specs/dynamic-hydrological-landscapes.md`](../../docs/specs/dynamic-hydrological-landscapes.md).

## Phase 14 persistent living worlds

[`ecology/`](ecology/README.md) adds the optional Vulkan-free persistent
long-term ecological evolution module (`EcologicalWorld`,
`EcologicalRenderSnapshot`, `EcologicalEvolutionConfig`, organism/cohort/
disturbance/metrics/checkpoint records and 12-channel CPU debug maps). It
reuses existing environmental/climate/hydrology/surface/ecosystem/species-
catalogue state and the existing tree/grass placement pipelines through an
immutable snapshot; default-off preserves prior behavior. `ecosystem/` extends
`EcosystemSpeciesProfile` with default-preserving life-history traits.
`worldgen/` Stage G and legacy Open World create/simulate the world and
snapshot; `trees/`/`scenes/`/`app/`/`ui/` consume and expose it. See
[`docs/specs/persistent-living-worlds.md`](../../docs/specs/persistent-living-worlds.md).


## Phase 15 persistent wildlife and animal ecosystem

[`wildlife/`](wildlife/README.md) adds the optional Vulkan-free persistent
wildlife/animal ecosystem module (`WildlifeWorld`, `WildlifeConfig`,
`WildlifeSpeciesCatalog`, `WildlifeRenderSnapshot`, `WildlifeDebugMap`).
It reuses `EnvironmentalField`/`ClimateField`/`HydrologyField` and optional
`EcologicalWorld` resources/`applyAnimalImpact()`, persists individuals/cohorts/
groups/carcasses/routes/hierarchical regions with deterministic hashed streams,
and is rendered through the existing shared dynamic-SDF body override without
new GPU resources. Default disabled preserves exact legacy behaviour; see
[`docs/specs/wildlife-ecosystem-simulation.md`](../../docs/specs/wildlife-ecosystem-simulation.md).
