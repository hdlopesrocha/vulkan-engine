# `src/world/scenes/components/` API

All components implement `SceneContentBuilder` and are owned by
`SceneDocumentScene`; they receive the `.vkscene` document through
`setSceneDocument()`.

- `HeightmapIslandTerrain`: `HeightmapIslandTerrain()`, `explicit HeightmapIslandTerrain(Settings*)`, `setSettings(Settings*)`, `eventHandler()`, `rebindEventHandlers()`, `eventLayerOctree()`, `hasPendingEvents()`, `processPendingEvents()`, `cameraPose()`, `loadScene()` (document-driven heightmap island, sea, fire, catalogue display and infinite-terrain listener).
- `OpenWorldTerrain`: constants `kTileSize`, `kTiles`, `kMapSize`, `kHalfExtent`, `kPeakHeight`, `kMinY`, `kMaxY`, `kWaterLevel`, `kMapRootSize`, `kTextureCycleMeters`, `kTextureUvScale`; `static OpenWorldTerrainSettings defaultTerrainSettings()`; constructor `(foliage::FoliageSettings, shared_ptr<BiomeTreeCache>)`; `setTerrainSettings()`, `terrainSettings()`, `setTerrainBrushIndex()`, `setSceneLayers()`, `layerImpostors()`, `layerFoliage()`, `takePendingSceneForest()`, `loadScene()`, `cameraPose()`, `static stampWater(Octree&, const BoundingBox&, float waterLevel, float tileSize, Handler&, Handler&, float marginTiles = 2.0f, float tileMultiplier = 4.0f)`; `ecosystemField()` and `static createEcosystemField(const EcosystemConfig&, const std::shared_ptr<const EnvironmentalField>&)` (returns null when disabled/invalid); `surfaceFormationField()`, `worldGenerationManifest()`, `worldGenerationProgress()`, `worldGenerationData()`. Constructor `(foliage::FoliageSettings = {}, shared_ptr<BiomeTreeCache> = {}, shared_ptr<WorldGenerationCache> = {})`; when `settings.worldGenesis.enabled` runs `WorldGenerationCoordinator` with optional cached previous data, assigns all resulting surfaces/fields (base/geological/eroded/road/final, environment/climate/hydrology/erosion/surface/ecosystem/vegetation/linear), throws before mutating live octrees on cancel/failure, and logs worldId/seed/configHash/stage summary.
- `LisbonTerrain`: constructor `(foliage::FoliageSettings, shared_ptr<BiomeTreeCache>)`; `setSceneLayers()`, `loadScene()` (reads all crop/model placement from the document; stamps landmarks via `ModelDocument::stamp()`; stamps only OSM lakes into the transparent water layer via `stampInlandWater()` and paints OSM rivers into the opaque terrain via `paintInlandRivers()` using `sceneConfiguration.riverPaint` `RiverSurfaceConfig`; `VULKAN_NO_INLAND_WATER` skips both), `layerImpostors()`, `layerFoliage()`, `cameraPose()`, `takePendingSceneForest()`.
- `MadeiraTerrain`: same interface as `LisbonTerrain`; reads crop/ocean/directory parameters from the document; same lake-preserving/opaque-river painting integration and `VULKAN_NO_INLAND_WATER` skip.
- `MadeiraCinematicScene` (`MadeiraCinematicScene.hpp`): `SceneContentBuilder` + `sceneforest::SceneForestLateBinding` wrapper around `MadeiraTerrain`; constants `kTropicalLayerName = "Madeira Tropical Canopy"`, `kBananaLayerName = "Madeira Banana Plants"`, `kRiparianLayerName = "Madeira Riverbank Trees"`, `kForegroundLayerCount = 3`; constructor `(const foliage::FoliageSettings& = {}, std::shared_ptr<sceneforest::BiomeTreeCache> = {})`; overrides `setSceneLayers()`, `loadScene()`, `layerImpostors()`, `layerFoliage()`, `cameraPose()`, `takePendingSceneForest()`. Reads `sceneConfiguration.madeiraCinematic` (`enabled`, `riverName`, `corridorStartKm`/`corridorEndKm`, `focusStartKm`/`focusEndKm`, `tropicalTrees`/`bananaPlants`/`riparianTrees`, `minOffsetMeters`/`maxOffsetMeters`, `seed`), projects the river with `MadeiraCinematicRiver`, samples heights from the GDAL DEM mosaic, and stamps/impostor-bakes foreground tree layers (authored Madeira species keywords preferred with semantic material plan preflight/stamping and activation transport; generated banana/willow/cork-oak fallbacks clear the binding and use explicit legacy raw policy). Foreground layer stamping uses `stampForegroundUnit()` with one `OctreeTransaction` per layer, private staged assets, exact rollback on post-preflight failure/cancellation and atomic asset publication on commit; `#ifdef MADEIRA_CINEMATIC_SCENE_TEST_SEAM` exposes `ForegroundUnitTestHook` + `stampForegroundUnitForTest(...)`. Honours `VULKAN_NO_TREES`, `VULKAN_TREES_PER_FAMILY=0`, `VULKAN_MADEIRA_FOREGROUND=0`, `VULKAN_MADEIRA_FOREGROUND_SCALE`.
- `MadeiraCinematicRiver` (`../MadeiraCinematicRiver.hpp`): `kRiverName = "Ribeira da Janela"`; `static resolveDataPath(configured)`, `static loadWorldPolyline(geo, featureName, waterDataPath, outWorldXZ, error)`, `static polylineLength(points)`, `static samplePolyline(points, distanceAlong, outPoint, outTangent)`; WGS 84 lon/lat -> UTM 28N -> scene metres (+X east, +Z south).
- `DesertBiome`: constants `kHalfExtent`, `kMinY`, `kMaxY`, `kTileSize`, `kRootSize`, `kRootMinY`, `kDefaultPlantsPerLayer`, `kPlantLayerCount`; constructor `(foliage::FoliageSettings, shared_ptr<PlantCache>)`; `setSceneLayers()`, `loadScene()`, `layerImpostors()`, `layerFoliage()`, `cameraPose()`.

Real-world texture scale: `OpenWorldTerrain`, `LisbonTerrain`, `MadeiraTerrain`,
`DesertBiome` and `InlandWaterStamp` construct their `TriplanarMappingPainter`
(and tree `uvScale`) with `glm::vec2(1.0f)` — one texture cycle per metre,
matching `OpenWorldTerrainConfig::kTextureUvScale`. `HeightmapIslandTerrain`
(catalogue and terrain) and `InfiniteTerrainListener` keep Main's historical
`glm::vec2(0.01f)` (100 m cycle) exception. `BiomeForestBuildSettings` defaults
`treeUvScale` to `1.0`; `GlobalTrees` overrides it to `0.01` for Main while
Open World, Lisbon and Madeira pass/use `1.0`.

- `MoonTerrainScene` (`MoonTerrainScene.hpp`): `SceneContentBuilder` + `IEventHandler` for `sceneKind = "moon-terrain"`; constructor `MoonTerrainScene()` / `explicit MoonTerrainScene(scene::LoadOptions)`; overrides `setSceneLayers()`, `loadScene()`, `cameraPose()`, `eventHandler()`, `rebindEventHandlers()`, `eventLayerOctree()`, `hasPendingEvents()`, `processPendingEvents()`, `onEvent()`; accessors `moonOctree()`, `error()`, `layerIndex()`. Reads `terrainSeed` (fallback document seed), crater counts, relief scales, LOD cell sizes/radii from `sceneConfiguration`, initializes the live layer as a non-owning persistent `MoonTerrainOctree` and refines around the camera.
- `WaterEnvironmentsScene` (`WaterEnvironmentsScene.hpp`): constants `kSceneKind = "water-environments"`, `kViewCount = 9`; `static SceneCameraPose cameraPose(const SceneDocument& document)` returns the authored `views[VULKAN_WATER_ENV_VIEW]` pose (numeric index or view name; default index 0) for the water overhaul validation scene. No custom geometry loader: the scene uses generic document objects and one water layer.
- `TreeLabValidationScene` (`TreeLabValidationScene.hpp`): `SceneContentBuilder` for `sceneKind = "tree-lab-validation"`; constants `kSceneKind`, `kStageCount = 5`, `kStageSpacing = 18`, `kStageLayerNames` (`Tree Lab - Sapling`/`Young`/`Mature`/`Old`/`Ancient`); constructor `(const foliage::FoliageSettings& = {}, std::shared_ptr<sceneforest::BiomeTreeCache> = {})`; overrides `setSceneLayers()`, `loadScene()`, `layerImpostors()`, `layerFoliage()`, `cameraPose()`; static helpers `cameraPose(const SceneDocument&)`, `selectedSpeciesIndex()`, `selectedStageIndex()`, `selectedCameraIndex()`, `stagePosition(int)`. Reads the authored catalogue and `.vktree`/`.vkfoliage` library assets, preflights each stage's six-slot semantic binding into a reusable `TreeMaterialStampPlan` before mutating that stage octree, stamps the five age stages from the canonical-unit skeletons scaled by the same `makeInstances()` height factor as the impostor billboards using the semantic `TreeHandler::applyToOctree` overload with explicit validation minimum-size override `clamp(worldHeight*0.04, 0.25, 0.65)` m (radius floor still derives from `params.meshMinSize`), attaches cooked impostor atlases and leaf-card templates using the view `foliageWindResponse`, adds a thick ground slab in the default `Opaque` layer at y=0 (hidden for `closeup-root`), and honours `VULKAN_TREE_VALIDATION_SPECIES/_STAGE/_VIEW/_GROUND`. Unavailable non-empty bindings fail closed per stage with precise diagnostics, no stage assets/partial octree writes, and no interference with the ground slab or other stages.

Phase 12: `OpenWorldTerrain` forwards `geologicalEvolution()` (shared
`GeologicalEvolutionResult`), `geologicalState()` (final shared
`GeologicalState`), `geologicalEvolvedSurface()` and optional
`geologicalHistoryDiagnostics()` (Task 29 runtime validation summary, built
only when `VULKAN_GEOLOGY_VALIDATION_VIEW` is set); the GeologicalTimeMachine
shares the owning layer octree's Task 27 `MemoryBudgetController`; the
constructor keeps the optional `shared_ptr<WorldGenerationCache>` argument; `createMutableEnvironmentField`/
`createEnvironmentField` add an optional final `const GeologicalExposureProvider*`
argument. In legacy mode with World Genesis disabled but `geologicalTime.enabled`,
the timeline runs before final environment/hydrology and direct Phase 6
erosion is skipped (timeline owns erosion events).


Phase 13: `OpenWorldTerrain` adds `hydrologicalEvolution()` (shared
`HydrologyEvolutionResult`), `hydrologyEvolutionField()` (shared dynamic
field) and `hydrologicalEvolvedSurface()`; `createMutableEnvironmentField`/
`createEnvironmentField` add an optional final
`const HydrologicalLandscapeProvider* hydrologicalProvider = nullptr`;
legacy mode runs dynamic evolution after optional geotime and before final
environment/hydrology/water/forest, skipping direct Phase 6 erosion.


## Phase 16 additions

- `OpenWorldTerrain::insectEcologyWorld()` → `std::shared_ptr<InsectEcologyWorld>`
- `OpenWorldTerrain::insectRenderSnapshot()` → `std::shared_ptr<const InsectRenderSnapshot>`
- Legacy loader constructs insects after `ecologicalWorld_` and before
  `wildlifeWorld_`, then calls `wildlifeWorld_->setInsectFoodProvider(insectEcologyWorld_.get())`.

- `EarthGlobalScene` (`EarthGlobalScene.hpp`): `SceneContentBuilder` + `IEventHandler` for `sceneKind = "earth-global"`; constructors `EarthGlobalScene()` / `explicit EarthGlobalScene(scene::LoadOptions)`; overrides `setSceneLayers`, `loadScene`, `cameraPose`, `eventHandler`, `rebindEventHandlers`, `eventLayerOctree`, `hasPendingEvents`, `processPendingEvents`, `onEvent`; accessors `earthBody()`, `terrainOctree()`, `globalRepresentation()`, `residency()`, `lastRefinementStats()`, `terrainInitialized()`, `terrainNodeCount()`, `surfaceChunkCount()`, `error()`, `layerIndex()`. Reads terrain seed/relief scales/global map dims/LOD cells/radii/visible radius/residency store path from `sceneConfiguration`; builds the persistent global map immediately without generating terrain chunks, wraps the live opaque layer `Octree` non-owningly, initializes the Earth octree lazily only when a near-Earth refinement plan is requested, and follows `CameraMovedEvent`/`processPendingEvents` with priority-ordered regional/local/maximum refinement. `VULKAN_EARTH_ZERO_TERRAIN=1` is an explicit capture/isolation hook that keeps zero detailed terrain chunks at every altitude (proves atmosphere/cloud independence from chunk residency).
