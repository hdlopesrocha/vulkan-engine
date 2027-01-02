# `src/world/scenes/`

All scene code: the Vulkan-free `Scene`/`LocalScene`/`RemoteScene` layer, the
generic `.vkscene` content builder, reusable terrain/forest components, the
`.vkscene` document and program interpreters, scene material/lighting helpers,
and the Main infinite-terrain listener. The built-in scene definitions live in
[`assets/scenes/`](../../assets/scenes/README.md); application scene managers
live in `src/app/scenes/`.

**API reference:** [API.md](API.md)

> **No per-scene loaders:** every scene type is defined inside a `.vkscene`
> document and built by the single generic `SceneDocumentScene` (with
> `SceneProgramScene` for program documents). `SceneLoaderFactory` and all
> per-scene `*Loader` classes were removed. `SceneContentBuilder` is the
> generic builder interface; `SceneDocumentScene` dispatches document
> components (`objects`, `program`, `test-shape`, `procedural-texture-lab`,
> terrain/forest/landmark/plant `.vkscene` configuration) in
> [document/`SceneDocumentScene`](document/README.md). An optional
> `sceneConfiguration.settlementLayout` block (TASK A4, default off) runs the
> bounded settlement planner on the active component's real
> `environmentField()`/`linearFeatureNetwork()` and stamps preflighted A2 root
> layers through `BuildingMultiRootStamper`; no terrain/road duplicate is
> created.
> Landmark geometry is authored in `assets/models/*.vkmodel` and executed by
> the generic `ModelDocument` interpreter (`src/world/landmarks/document/`).

## Contents

| File / folder | Purpose |
|---|---|
| `Scene.hpp/.cpp` | Abstract scene: dynamic layers, content entry point, SDF/raymarch tables, per-scene lights/environment/compression state. |
| `LocalScene.hpp/.cpp` | Octree-backed `Scene`: layer ownership, optional Task 27 `MemoryBudgetController` shared by every layer octree (`setMemoryBudgetController`/`memoryBudgetController`), `.scene` bundles, incremental raymarch tables, scene-local forest late-binding drain, layer event listeners and optional default-off Phase 4 persistence-aware chunk residency manager (`enableChunkResidency`/`registerChunkInLayer`/`pollChunkResidency`/`shutdownChunkResidency`; global/Video layers rejected). |
| `RemoteScene.hpp/.cpp` | Chunk-streaming remote `Scene`. |
| `SceneContentBuilder.hpp`, `SceneCameraPose.hpp` | Generic content-builder interface (layers/handlers, impostor/foliage bindings, event listener, camera pose). |
| `SceneType.hpp` | Registry entry (`id`, `displayName`, presentation flags, `makeBuilder`, `cameraPose`, authoritative `SceneDocument`). |
| `SceneLightPresets.hpp/.cpp` | Applies authored lights from `.vkscene` documents. |
| `SceneInitialEnvironmentApplicator.hpp/.cpp` | Applies `.vkscene`/`.vkanim` `initialEnvironment` blocks (weather/sky/clouds/atmosphere/wind/sun/snow/fog/lights plus `surfaceWater` clamped settings, dust and optional volumetric-sunlight settings; `applyDust`/`applyVolumetricSunlight` exposed for recipe replay). |
| `document/` | `.vkscene` format/library plus the generic `SceneDocumentScene` builder (authored object interpreter, specialized view components, world component adapters). |
| `program/` | Data-driven `.vkscene` scene program compiler/runner (`SceneProgram`, `SceneProgramScene`). |
| `components/` | Generic terrain/biome/validation components (`HeightmapIslandTerrain`, `OpenWorldTerrain`, `LisbonTerrain`, `MadeiraTerrain`, `MadeiraCinematicScene`, `DesertBiome`, `MoonTerrainScene`, `WaterEnvironmentsScene`, `TreeLabValidationScene`) driven by document configuration. Lisbon/Madeira stamp OSM lakes as transparent prisms and paint rivers into the opaque terrain with `InlandWaterStamp::paintInlandRivers` (`riverPaint` document block). |
| `MadeiraCinematicRiver.hpp/.cpp` | CPU-only OSM river corridor helper: projects the named Ribeira da Janela waterway from `madeira_water.geojson` into Madeira scene metres (UTM 28N origin, +X east, +Z south) and samples arc-length points/tangents for foreground placement and CPU validation. |
| `components/MadeiraCinematicScene.hpp/.cpp` | Wraps `MadeiraTerrain` and adds the additive Madeira river cinematic foreground vegetation (tropical canopy, banana plants, riverbank trees) on three extra layers, preferring authored Madeira `.vktree` species assets with deterministic fallbacks; rows/offsets follow the real OSM river corridor and DEM. |
| `TestObjectCatalog.hpp`, `TestShapeMaterials.hpp/.cpp`, `TestScene.hpp` | Shared test-shape geometry catalogue, per-role material catalogue and camera helper used by the generic `test-shape` view. Catalogue stamps use `painterScale` (default `1.0`, real-world 1 m triplanar cycle); Main's `HeightmapIslandTerrain` overrides it to `0.01` (historical 100 m cycle) and the generic Test/Lab views read `sceneConfiguration.painterScale`. |
| `MusicScene.hpp/.cpp` | Music-scene descriptor/camera fallback; capsule instances are `.vkscene` objects. |
| `ProceduralBiomeTextLayout.hpp` | Shared layout constants for the biome-text cinematic runtime. |
| `BiomeForestBuilder.hpp/.cpp`, `BiomeForestBuildSettings.hpp`, `BiomeForestAssets.hpp`, `BiomeTreeCache.hpp/.cpp`, `BiomeTreeModel.hpp`, `BiomeTreeGeometryArtifact.hpp`, `BiomeTreeAtlasArtifact.hpp`, `PlantCache.hpp/.cpp`, `GlobalTrees.hpp/.cpp` | Shared scene-local/global forest and plant builders, caches and late-binding assets. `BiomeTreeCache` separates immutable geometry, impostor-atlas and semantic-material view artifacts with domain-separated keys; authored `.vktree` assets (`TreeDocumentLibrary`) are fully fingerprinted and material-only changes reuse geometry/atlas while returning a fresh view. Authored libraries are parsed once into an immutable snapshot guarded by a cheap canonical-directory + recursive `.vktree`/resolved-sidecar metadata signature, single-flight atomic refresh with post-load race retry and explicit `invalidateAuthoredLibrarySnapshot()` for in-process edits; snapshot memory is accounted and reclaimable without invalidating held snapshots/models/artifacts. `BiomeForestBuilder` validates one reusable `TreeMaterialStampPlan` per unit before any stamping, reports unavailable bindings fail-closed with slot/species diagnostics, preserves empty-binding legacy raw policy, and forwards procedural-brush activation requests through the cache transport. |
| `SceneStatistics.hpp/.cpp`, `SceneLayerStatistics.hpp` | Per-scene resource snapshot for MP4 export stats JSON: layer list, per-layer octree node count/memory estimate, impostor atlas/instance memory, foliage card/transform memory, process RSS and optional GPU heap usage/budget. |
| `InfiniteTerrainListener.hpp/.cpp` | Camera-following terrain listener used by `HeightmapIslandTerrain`. |
| `OpenWorldTerrainConfig.hpp/.cpp`, `OpenWorldTerrainSettings.hpp/.cpp` | Open-world scale constants and `.vkscene` terrain configuration codec, including optional `ecosystem` (`EcosystemConfig`), `worldGenesis` (`WorldGenesisConfig`) and `surfaceFormation` (`SurfaceFormationConfig`) blocks alongside environment/vegetation/linear/hydrology/climate/erosion blocks. |
| `InlandWaterStamp.hpp/.cpp` | OSM inland water: lake-only transparent water prism stamping (`stampInlandWater`) and material-only river painting into the opaque terrain (`paintInlandRivers` with `RiverPaintBrush` + `PaintSignedDistanceOperation`). |
| `RiverSurfaceConfig.hpp/.cpp` | CPU configuration/constants/marker helpers and downhill-flow math for painted rivers; parses/serializes `sceneConfiguration.riverPaint` and mirrors `shaders/includes/octree/RiverSurface.glsl`. |
| `SceneEnvironment.hpp/.cpp` | Per-scene weather/sky/cloud/atmosphere/water/wind document. |
| `SceneMaterialGroups.hpp/.cpp`, `SceneVegetationRules.hpp/.cpp` | Material/vegetation classification helpers. |
| `LandmarkLayer.hpp` | Legacy `{id,name}` record; new scenes declare landmark layers in `.vkscene` `dynamicLayers`. |

## Scene definitions

Every built-in scene is a `.vkscene` file:
- object/list scenes (lighting, volumetric-sunlight, visibility,
  sdf-materials, realism, music, surface-mapping, blend-test, pattern-test,
  displacement-test, wall-destruction, real-brick-wall-destruction, surface-effects-lab,
  brick-text-cinematic, procedural-biome-text) author all geometry in
  `objects` or a `program`;
- `real-brick-wall-destruction` shares the procedural brick floor object and hosts the individual-brick masonry film (Animation B); `wall-destruction` hosts the Voronoi film (Animation A) with the improved light rig/environment, both consuming dynamic SDF simulation layers;
- football-stadium is a complete `sceneConfiguration.models` model-program document;
- `football-stadium-human-walk` reuses the nine stadium model documents/pitch blocks and adds the `sceneConfiguration.character` definition plus `cinematicCharacterWalk` metadata for the 8 s stadium human-walk cinematic (`StadiumHumanWalkProject`; see `docs/specs/stadium-human-walk.md`);
- world scenes author terrain/water/forest/rock/plant/model placements and
  runtime recipes in `sceneConfiguration`; satellite-DEM scenes reference
  `.vkmodel` landmark documents from `sceneConfiguration.models`;
- every built-in scene except Main explicitly authors
  `sceneConfiguration.painterScale = 1.0` (real-world one texture cycle per
  metre, matching `OpenWorldTerrainConfig::kTextureUvScale`); Main keeps its
  historical `0.01` (100 m cycle) implicit in `HeightmapIslandTerrain`,
  `InfiniteTerrainListener`, `GlobalTrees` and its inherited test catalogue;
- `earth-global` drives the persistent global Earth planetary representation
  component (`EarthGlobalScene`): complete Level-A spherical globe map with
  zero terrain chunks, deterministic procedural Earth SDF, spherical Earth
  atmosphere + volumetric procedural clouds + WeatherSystem-driven Earth
  weather states (TASK 04), bounded priority-ordered regional/local/maximum
  octree refinement, optional Earth chunk residency and `VULKAN_EARTH_VIEW`
  framing (`orbit|space|globe|limb|upper|entry|clouds|descent|regional|local|
  surface|ocean|coast`); `VULKAN_EARTH_ZERO_TERRAIN=1` isolates atmosphere/cloud
  rendering with zero chunks.
- `moon-terrain` drives the persistent Moon-local SDF octree component
  (`MoonTerrainScene`, `src/world/planetary/`), camera-dependent progressive
  LOD and optional `VULKAN_MOON_VIEW` framing (`far|regional|local|surface`);
- `test` and `procedural-texture-lab` are dynamic runtime views selected by
  the document `sceneKind` and the tab's `TestShape`/`LabViewerSettings`.

See [docs/specs/scene-document.md](../../docs/specs/scene-document.md) and
[docs/specs/model-document.md](../../docs/specs/model-document.md).

## Phase 12 geological time

`OpenWorldTerrainSettings` adds default-disabled
`GeologicalTimelineConfig geologicalTime` (`terrainConfiguration.geologicalTime`,
sanitize/JSON/`toWorldGenerationConfig()`); `OpenWorldTerrain` exposes
`geologicalEvolution()`/`geologicalState()`/`geologicalEvolvedSurface()` and
consumes the timeline result through World Genesis Stage E or the legacy
loader. `SceneDocumentScene`/`SceneContentBuilder` forward the result; see
`docs/specs/geological-time-machine.md`.


Phase 13: `OpenWorldTerrainSettings::hydrologicalEvolution`
(`HydrologyEvolutionConfig`, default disabled, `terrainConfiguration.
hydrologicalEvolution` codec and forwarding in `toWorldGenerationConfig()`);
`OpenWorldTerrain` runs the dynamic pass via World Genesis Stage E or the
legacy loader before final environment/hydrology/water/forest, skipping direct
Phase 6 erosion, applies dynamic surface deltas to geotime strata, exposes
`hydrologicalEvolution()`/`hydrologyEvolutionField()`/
`hydrologicalEvolvedSurface()` and passes the provider into environment/
surface formation fields.

Phase 15: `OpenWorldTerrainSettings::wildlife` (`WildlifeConfig`, default
disabled, `terrainConfiguration.wildlife` JSON codec and
`toWorldGenerationConfig()` forwarding); `OpenWorldTerrain` builds the
persistent wildlife world via World Genesis Stage G or the legacy loader after
the optional ecological world and before placement, exposes `wildlifeWorld()`
and `wildlifeRenderSnapshot()`, and `SceneContentBuilder`/
`SceneDocumentScene` forward both getters to `MyApp`/widget. See
`docs/specs/wildlife-ecosystem-simulation.md`.

Phase 14: `OpenWorldTerrainSettings::ecologicalEvolution`
(`EcologicalEvolutionConfig`, default disabled, `terrainConfiguration.
ecologicalEvolution` JSON codec and `toWorldGenerationConfig()` forwarding);
`OpenWorldTerrain` runs/simulates the persistent world via World Genesis
Stage G or the legacy loader after final environment/climate/hydrology/
ecosystem state and before forest/grass placement, exposes
`ecologicalWorld()`/`ecologicalRenderSnapshot()` and forwards the snapshot to
`BiomeForestBuildSettings`; `SceneContentBuilder`/`SceneDocumentScene` forward
both getters to `MyApp`/widget. See
`docs/specs/persistent-living-worlds.md`.


## Phase 16 insect ecology

`OpenWorldTerrainSettings::insectEcology` (`InsectEcologyConfig`, default
disabled, `terrainConfiguration.insectEcology` JSON codec and
`toWorldGenerationConfig()` forwarding); `OpenWorldTerrain` builds the
persistent insect/pollinator/soil/fungal world via World Genesis Stage G or
the legacy loader after the ecological world and before wildlife (wiring the
wildlife food provider), exposes `insectEcologyWorld()` and
`insectRenderSnapshot()`, and `SceneContentBuilder`/`SceneDocumentScene`
forward both getters to `MyApp`/widget. See
`docs/specs/insect-ecology-pollination-soil-networks.md`.

## Stadium weathering controls

`StadiumWeatherControls.hpp/.cpp` parses the optional
`sceneConfiguration.proceduralWeathering` object (enabled, intensity, dust,
dirt, moisture, rain, sun, oxidation, scratches, wear, variation) and packs
its eight-bit controls plus the enabled flag into the three unused words of
`UniformObject.surfaceRuntime` (y/z/w; x remains the geometric Surface Effects
gate). `MyApp::preRenderPass()` loads the active document's block, defaults to
subtle operational-venue values, and passes the packed words to the procedural
scene-context appearance path; existing GPU layouts and
`ProceduralTextureParamsGpu` stay untouched.

Phase 5 additions to `LocalScene`: monotonic CPU `chunkContentEpoch()`/`bumpChunkContentEpoch()`, `invalidateChunkPointerCaches()`, whole-tree operation read guard, coherent shared-lock saves, and `withLayerTreeReadLock()` for nested debug/reemit walks. Chunk residency coordination is explicit opt-in and remains Vulkan-free at this layer. Phase 6B Task E binds its CPU-only `ProgressiveResidencyCoordinator` to this opt-in manager through `MyApp::bindChunkResidency`/`pumpChunkResidency`/`unbindChunkResidency`, using `chunkContentEpoch()` as the authoritative source epoch; the coordinator owns no scene/manager lifecycle and registers no production work by default (see [`src/app/controllers/progressive/README.md`](../../app/controllers/progressive/README.md)).


## Semantic material runtime integration (Task 30)

`BiomeTreeCache` owns three immutable artifact pools:
`BiomeTreeGeometryArtifact` (skeleton/clusters/seed only, keyed by
`treeGeometryConfig()` for generated parameters or a complete document
fingerprint covering tree type, every node/cluster/root/feature/cavity/detail
field, impostor seed and geometry parameters for authored documents),
`BiomeTreeAtlasArtifact` (impostor atlas keyed by geometry key, family, seed
base, effective tint and bark colour), and lightweight `BiomeTreeModel`
material views keyed by geometry+atlas+material group (`treeMaterialConfig()`
plus the explicit six-slot binding and legacy scalar), world height, seed and
legacy trunk presentation field. Geometry and atlas caches never hash the
semantic binding, so material-only edits reuse them. `getOrBuild(settings)`
includes every canonical unit's current authored/generated view key in its
composed key, so authored-library binding changes refresh material views; all
builds are single-flight per key, cancellation never caches a partial
artifact, and memory accounting counts geometry/atlas/view bytes once while
retaining any artifact still referenced by a live view or model set.
`setMaterialActivationCallback`/`requestMaterialActivation` provide the
worker-to-main-thread activation transport (plain raw procedural brushes only).

`getOrBuild()` additionally caches an immutable authored-library snapshot
(`shared_ptr<const ...>`): warm calls perform only sorted recursive `.vktree`
and resolved `.vkfoliage` metadata scans (canonical directory, relative path,
size, nanosecond mtime, including external relative sidecars), comparing an
exact signature before reusing parsed documents. Refreshes are single-flight on
a dedicated mutex/condition variable without holding `mutex_` during
filesystem/parse work, recompute the signature after loading, discard/retry
inconsistent candidates (bounded), publish atomically, and retain the previous
snapshot on failure/cancellation. The same snapshot drives authored lookup,
composed model-set key calculation and `build()`. In-process Tree Lab asset
writes call `invalidateAuthoredLibrarySnapshot()` through `MyApp`; explicit
invalidation forces the next lookup to reload even when size/mtime are
unchanged, without disturbing generated species-profile sets or active
builders. Snapshot bytes join `memoryCacheBytes`/entries/accounting; active
references pin it, LRU reclaim may drop an unreferenced snapshot without
invalidating models/artifacts, and the next call reloads it.

`BiomeForestBuilder` preflights a unit's semantic binding into one shared
`TreeMaterialStampPlan` before creating assets or mutating the target octree;
non-empty unavailable/invalid bindings skip the unit with species/asset/slot/
catalogue diagnostics and no published impostor/foliage assets. Empty bindings
use an explicit legacy raw policy. Successful stamping calls the semantic
`TreeHandler::applyToOctree(..., plan, ...)` overload once per tree instance
and passes the view's `foliageWindResponse` to `FoliageSystem::buildTemplate`.
Each unit runs inside one `OctreeTransaction`: any post-preflight stamp,
asset-finalization or cancellation failure rolls back every instance octree
mutation and discards private staged impostor/foliage assets; successful
completion commits the octree and publishes the unit assets together through
the completion callback/final snapshot. Failure diagnostics carry unit,
instance, operation and rollback status, and every unit logs journal
entry/byte and transaction timing measurements. `TreeLabValidationScene` uses the same plan + explicit validation minimum-size
override, preserving transforms/height scaling/foliage/impostor/ground/camera
behavior, with per-stage fail-closed preflight. `MadeiraCinematicScene` uses
the semantic path for authored assets and explicitly clears generated
fallback bindings under the documented legacy raw policy; its foreground
layer stamping uses the same per-unit transactional mutation/publication
boundary (layer root reset is layer preparation before the stamp
transaction).


Task 05: `SceneContentBuilder::terrainHeightSurface()` exposes the authoritative read-only terrain `HeightFunction` selected by a loader (`OpenWorldTerrain` implements it; `SceneDocumentScene` forwards the active component); `WildlifeRenderer`/MyApp consumes it through the read-only `WildlifeHeightFunctionGroundProvider` adapter. `SceneDocumentScene` also accepts generic `heightmap` objects backed by `WildlifeAnalyticTerrain` + the existing `HeightMapDistanceFunction` SDF for the Task 05 diagnostic terrain scene.
