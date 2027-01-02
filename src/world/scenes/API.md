# `src/world/scenes/` API

Public header contracts for scene documents, the generic builder, components
and scene helpers. Include the owning header directly.

## `.vkscene` documents (`document/`)

- `SceneDocument` (`SceneDocument.hpp`): `kFormatVersion = 1`,
  `kFormatIdentifier = "vulkan-scene"`, `kCompatibilityFormatIdentifier =
  "vulkan-engine-scene"`; metadata, `sceneType`, `sceneName`, `worldSize`,
  `chunkSize`, `seed`, `sceneConfiguration`, `terrainConfiguration`,
  `initialEnvironment`, `proceduralSeeds`, `materials`,
  `dependencyVersions`, `weatherProfile`, `weatherSimulation`, `objects`,
  `dynamicLayers`, presentation flags, `camera`, `lights`, `assets`,
  `requiredFeatures`, `extraFields`; config accessors; `validate()`,
  `validateAssetAvailability()`, `validateWeatherProfileAvailability()`,
  `containsForbiddenState()`, `serialize()`, `deserialize()`,
  `saveToFile()`, `loadFromFile()`, `exportReferenced()`,
  `exportPortable()`, `contentHash()`.
- `SceneDocumentCamera`: `valid`, `position`, `yawDeg`, `pitchDeg`, `rollDeg`,
  `farPlane`; `orientation()`, `validate()`, `writeJson()`, `readJson()`.
- `SceneDocumentLight`: `Type { Directional, Point }`, name/enabled/
  castShadows/color/intensity/direction/position/attenuation/range;
  `validate()`, `writeJson()`, `readJson()`.
- `SceneDocumentLayer`: `name`, `id`, `renderer`, `role`, `enabled`, `global`,
  extras; `validate()`, `writeJson()`, `readJson()`.
- `SceneDocumentLibrary`: `loadDirectory()`, `loadBuiltins()`, `documents()`,
  `findByType()`, `clear()`, `static findBuiltinDirectory()`.
- `SceneDocumentScene` (`SceneDocumentScene.hpp`): generic `SceneContentBuilder`
  for every `.vkscene` document (see `document/API.md` for the full method and
  authored-object schema).
- JSON helpers (`DocumentJson.hpp` in `core/io/`): `documentJsonWrite/String/
  Member/MutableMember/SetMember/Vec3/Vec4/ReadNumber/ReadString/ReadBool/
  ReadVec3/Equal/ParseOrNull/Hash/IsFiniteNumber`.

## Core interfaces and containers

- `Scene` (`Scene.hpp`): abstract layer storage,
  `loadScene(SceneContentBuilder&, handlers...)`, SDF/raymarch table builders,
  light collection, scene environment, SDF compression config/documents.
- `LocalScene` (`LocalScene.hpp`): `explicit LocalScene(MemoryBudgetController* memoryBudget = nullptr)` and `setMemoryBudgetController(MemoryBudgetController*)`/`memoryBudgetController()` share one optional Task 27 controller across all layer octrees (add/load/global layers); octree-backed scene, `.scene` V1–V9
  bundles, incremental raymarch tables, scene-forest late-binding drain,
  `kSceneRootBudget = 32`, `kRendererRootLimit = 32`. Optional default-off
  Phase 4 residency: `enableChunkResidency(const ChunkResidencyConfig&, MemoryBudgetController* = nullptr)`, `shutdownChunkResidency()`, `chunkResidencyEnabled()`, `chunkResidency()`, `registerChunkInLayer(Layer&, const ChunkKey&)` (rejects global/Video layers), `pollChunkResidency()`. `World::chunkResidency()` delegates to the local scene. Reset/load/removeLayer/stopPools/destructor shut down pager workers and clear callbacks before octrees/layers die.
- `RemoteScene` (`RemoteScene.hpp`): chunk-streaming scene.
- `SceneContentBuilder` (`SceneContentBuilder.hpp`): layer snapshot,
  `loadScene()`, `layerImpostors()`, `layerFoliage()`, `cameraPose()`,
  event-listener hooks (`eventHandler()`, `rebindEventHandlers()`,
  `eventLayerOctree()`, `hasPendingEvents()`, `processPendingEvents()`).
- `SceneCameraPose` (`SceneCameraPose.hpp`): `valid`, `position`,
  `orientation`, `farPlane`; `makeSceneCameraPose(position, yawDeg, pitchDeg,
  rollDeg)`.
- `SceneType` (`SceneType.hpp`): id/display/category/presentation flags (including `kVolumetricSunlightType = "volumetric-sunlight"`, `kWallDestructionType = "wall-destruction"`, `kRealBrickWallDestructionType = "real-brick-wall-destruction"`, `kMadeiraRiverCinematicType = "madeira-river-cinematic"`, `kBrushShowcaseType = "brush-showcase"`, `kTreeLabValidationType = "tree-lab-validation"`, `kArchitectureLabType = "architecture-lab"`, `kReligiousArchitectureLabType = "religious-architecture-lab"`, `kGardenLabType = "garden-lab"`, `kAgricultureLabType = "agriculture-lab"` and `kMoonTerrainType = "moon-terrain"` and `kEarthGlobalType = "earth-global"`),
  `makeBuilder(const LoadOptions&)`, `cameraPose(const LoadOptions&)`,
  authoritative `SceneDocument`.
- `SceneEnvironment` (`SceneEnvironment.hpp`): per-scene sky/cloud/atmosphere/
  water/wind/WeatherSystem document (format 9, WeatherSystem format 6) with
  binary save/load and live-block copy helpers.
- `SceneInitialEnvironmentApplicator` (`SceneInitialEnvironmentApplicator.hpp`):
  `apply(block, sky, clouds, atmosphere, wind, lights, weatherSystem, VolumetricSunlightSettings* = nullptr)`, `applyDust(block, DustSettings&)`, `applyVolumetricSunlight(block, VolumetricSunlightSettings&)`; applies authored weather/sky/cloud/atmosphere/wind/sun/snow/fog/`surfaceWater` (clamped via `clampSurfaceWaterSettings`) and dust blocks plus optional volumetric-sunlight blocks.
- `SceneLightPresets` (`SceneLightPresets.hpp`):
  `applySceneLightPreset(LightCollection&, typeId|SceneDocument)`.

## Components (`components/`)

See `components/API.md` for `HeightmapIslandTerrain`, `OpenWorldTerrain`,
`LisbonTerrain`, `MadeiraTerrain`, `MadeiraCinematicScene` and `DesertBiome`.

- `MadeiraCinematicRiver` (`MadeiraCinematicRiver.hpp`): `kRiverName = "Ribeira da Janela"`; `static resolveDataPath(configured)`, `static loadWorldPolyline(geo, featureName, waterDataPath, outWorldXZ, error)`, `static polylineLength(points)`, `static samplePolyline(points, distanceAlong, outPoint, outTangent)`; projects OSM WGS 84 lon/lat -> UTM 28N -> Madeira scene metres (+X east, +Z south).
- `SceneDocumentScene` dispatches `sceneType == "madeira-river-cinematic"` under `sceneKind: "satellite-dem"` to `MadeiraCinematicScene` (all other Madeira documents keep `MadeiraTerrain`).

## Shared helpers

- `SceneProgram` / `SceneProgramScene` (`program/`): parsed `.vkscene`
  `sceneConfiguration.program` and generic execution/baking
  (`setProgram()`, `setProgramJson()`, `loadScene()`, `layerImpostors()`,
  `graphicsPolicy()`, `graphicsPolicyValue()`, `proceduralMaterialBases()`,
  `materialBaseHsv()`, `error()`, `succeeded()`).
- `TestObjectCatalog` (`TestObjectCatalog.hpp`): shared single-shape/catalogue
  SDF stamping, material role overrides, text/tree/named shape catalogue.
  `float painterScale = 1.0f` / `setPainterScale(float)` control the
  triplanar UV scale (default `1.0` real-world 1 m cycle; Main's
  `HeightmapIslandTerrain` sets `0.01` for its historical 100 m cycle);
  `applySelectedShape` uses the same scale for its generated-tree stamp.
- `TestShapeMaterials` (`TestShapeMaterials.hpp`): `kNoTestMaterialOverride`,
  `TestShapeMaterialRole`, `testShapeMaterialRoleCount()`,
  `testShapeMaterialRole()`.
- `TestScene` (`TestScene.hpp`): `TestScene(TestShape)`, `shape()`,
  `setShape()`, `static cameraPose(TestShape, TestTextConfig)`.
- `MusicScene` (`MusicScene.hpp`): capsule descriptor/counts and camera pose
  fallback (instances come from the document `objects`).
- `ProceduralBiomeTextLayout` (`ProceduralBiomeTextLayout.hpp`): shared
  biome-text layout constants.
- `InfiniteTerrainListener` (`InfiniteTerrainListener.hpp`): camera listener
  extending the Main heightmap around the camera.
- `OpenWorldTerrainConfig` (`OpenWorldTerrainConfig.hpp`): real-world scale
  constants and `terrainParameters()`/`fibonacciParameters()`.
- `OpenWorldTerrainSettings` (`OpenWorldTerrainSettings.hpp`): per-tab algorithm
  settings plus environment/vegetation/linear/hydrology/climate/erosion and
  Phase 10 `EcosystemConfig ecosystem;` (default disabled; `sanitize()` calls
  `ecosystem.sanitize()`; `readConfiguration()`/`writeConfiguration()`
  read/write `terrainConfiguration.ecosystem` with
  `EcosystemConfig::fromJson()/toJson()`); Phase 11 adds `WorldGenesisConfig worldGenesis;`
  (`terrainConfiguration.worldGenesis`) and `SurfaceFormationConfig surfaceFormation;`
  (`terrainConfiguration.surfaceFormation`), both default disabled, plus
  `WorldGenerationConfig toWorldGenerationConfig() const` snapshot conversion.
- `scene::LoadOptions`: optional `std::shared_ptr<WorldGenerationCache> worldGenerationCache;` and `MemoryBudgetController* memoryBudgetController = nullptr` (app-wide Task 27 controller passed into the new tab's `World`/`LocalScene` octrees).
  shared across Open World rebuilds for selective reuse/progress/cancellation;
  `OpenWorldTerrain` constructor accepts it as an optional third argument.
- `SceneContentBuilder`/`SceneDocumentScene`: virtual `surfaceFormationField()`,
  `worldGenerationManifest()` and `worldGenerationProgress()` (default null)
  forward Open World Phase 11 diagnostics/state.
- `GlobalTrees` (`GlobalTrees.hpp`), `BiomeForestBuilder`/`BiomeForestAssets`/
  `BiomeForestBuildSettings`/`BiomeTreeCache`/`PlantCache`: shared forest and
  plant model caches/builders and late-binding drain assets.
  `BiomeForestBuildSettings::treeUvScale` defaults to `glm::vec2(1.0f)`
  (real-world 1 m cycle); `GlobalTrees` overrides Main's app-global forest to
  `0.01` and Open World/Lisbon/Madeira use `1.0`.

Real-world texture convention: all built-in scenes except Main use
`sceneConfiguration.painterScale = 1.0` and loader/component uvScale `1.0`
(`OpenWorldTerrainConfig::kTextureUvScale`, one texture cycle per metre). Main
keeps its historical `0.01` (100 m cycle) in `HeightmapIslandTerrain`,
`InfiniteTerrainListener`, `GlobalTrees` and its inherited `TestObjectCatalog`.
- `InlandWaterStamp` (`InlandWaterStamp.hpp`): OSM inland water. `stampInlandWater(water, height, transparentLayer, transparentUpdateHandler, transparentDeleteHandler, radiusBoost, terrainTileSize, simplifier) -> size_t` stamps only lake/reservoir polygon prisms into the transparent layer (8 m tiles, `SimpleBrush(1)`, highest shore fill, `osmWaterRadiusBoost()`). `paintInlandRivers(water, height, opaqueLayer, opaqueUpdateHandler, opaqueDeleteHandler, terrainBrush, terrainPainter, config, terrainTileSize, simplifier) -> size_t` paints river/stream/canal centrelines (>500 m) into the opaque terrain with material-only `PaintSignedDistanceOperation` at `config.tile` (default 8 m), minimum width `config.width` (default 48 m), preserving terrain material through `RiverPaintBrush` and writing the reserved HSV marker; returns the painted river count (0 when disabled). `float osmWaterRadiusBoost()` reads `VULKAN_OSM_WATER_RADIUS` (default 28 m).
- `RiverSurfaceConfig` (`RiverSurfaceConfig.hpp`): fields `enabled`, `width`, `flowSpeed`, `waterColor`, `foam`, `wetness`, `tile`; defaults `true, 48, 6.0, (0.055,0.22,0.38), 1, 1, 8`; constants `kDefaultWidth`, `kDefaultFlowSpeed`, `kDefaultFoam`, `kDefaultWetness`, `kDefaultTile`, `kFallbackWaterBrightness = 0.08f`, `kMinPaintedWidth`/`kMaxPaintedWidth`, `kMinTile`/`kMaxTile`, `kMaxFlowSpeed`, `kMaxFoam`, `kMaxWetness`, `kMinPaintedRiverLength = 500.0f`, `kSampleSpacing = 10.0f`, `kMaxSlopeSteepness = 4.0f`, `kFlowSpeedMinFactor = 0.65f`, `kFlowSpeedMaxFactor = 1.75f`, `kFlowSlopeSmoothStart = 0.02f`, `kFlowSlopeSmoothEnd = 0.70f`; `static RiverSurfaceConfig fromSceneValue(const geojson::Value *riverPaint)`, `geojson::Value toSceneValue() const`, `static markerHsv()`, `static bool isMarkerHsv(hsv)`, `static float markerMask(hsv)`, `static glm::vec2 downhillDirection(geometricNormal, fallback = (0,1))`, `static float slopeSteepness(geometricNormal)`, `static float flowSpeedScale(slopeSteepness)`, `static float flowSpeedForSlope(baseFlowSpeed, slopeSteepness)`. Mirrors `shaders/includes/octree/RiverSurface.glsl`.
- `SceneMaterialGroups`, `SceneVegetationRules`: material/vegetation
  classification helpers.
- `SceneManager`/`SceneTab`/`SceneTypeRegistry` live in `src/app/scenes/`;
  `SceneMaterialTable` and `SurfaceEffectLabSetup` live in
  `src/geometry/materials/`.

## `SceneStatistics` (`SceneStatistics.hpp`) / `SceneLayerStatistics` (`SceneLayerStatistics.hpp`)

- `SceneLayerStatistics`: `id`, `name`, `renderer`, `enabled`, `hasOctree`, `octreeNodes`, `octreeMemoryBytes`, `impostorInstances`, `impostorMemoryBytes`, `foliageTransforms`, `foliageCards`, `foliageMemoryBytes`.
- `SceneStatistics`: `valid`, `sceneType`, `octreeNodes`, `octreeMemoryBytes`, `impostorMemoryBytes`, `foliageMemoryBytes`, `processMemoryBytes`, `gpuMemoryUsageBytes`, `gpuMemoryBudgetBytes`, `std::vector<SceneLayerStatistics> layers`; `static SceneStatistics collect(const Scene&)`; `static uint64_t residentMemoryBytes()`; `void setGpuMemory(uint64_t usageBytes, uint64_t budgetBytes)`.

## `BiomeTreeCache` artifacts and semantic views

- `BiomeTreeGeometryArtifact`: immutable `shared_ptr<const TreeHandler> tree`, `uint32_t seedBase`, `uint64_t geometryKey`.
- `BiomeTreeAtlasArtifact`: immutable `shared_ptr<const LayerImpostorAtlas> atlas`, `uint64_t atlasKey`.
- `BiomeTreeModel`: lightweight material view with canonical `geometry`/`atlasArtifact` plus compatibility aliases `tree`/`atlas`/`seedBase`, `BotanicalMaterialBinding materials`, `float foliageWindResponse`, `float worldHeight`, legacy `int trunkMaterial`, and `geometryKey`/`atlasKey`/`materialKey`/`viewKey`.
- `BiomeTreeCache::getOrBuild(const BuildSettings&, std::atomic<bool>*, const char* logName)` returns a shared model set; composed key covers settings and every canonical unit's current authored/generated view key (authored library snapshot changes refresh material views without rebuilding geometry/atlas). The authored `TreeDocumentLibrary` is parsed into an immutable `shared_ptr<const ...>` snapshot retained by the cache across warm calls; each call scans canonical directory + recursive sorted `.vktree` metadata (relative path, size, high-precision mtime) and resolved `.vkfoliage` sidecars (including external relative dependencies) without parsing documents, single-flights refreshes while holding no `BiomeTreeCache::mutex_`, recomputes the signature after loading with bounded race retries, publishes atomically, and always uses that same snapshot for authored lookup, model-set key composition and `build()`.
- `BiomeTreeCache::invalidateAuthoredLibrarySnapshot()` explicitly invalidates cached authored freshness state for known in-process writes without destroying snapshots held by active builders (called by `MyApp` after successful `TreeWidget` `.vktree`/`.vkfoliage` exports); generated species-profile model sets are untouched and filesystem metadata validation remains automatic.
- `BiomeTreeCache::getOrBuildModel(const tree::TreeParameters&, float worldHeight, treebiome::Family, const BuildSettings&, std::atomic<bool>*, const char*)` and `getOrBuildAuthoredModel(const TreeDocument&, treebiome::Family, const BuildSettings&, std::atomic<bool>*, const char*)` return immutable material views, reusing geometry/atlas artifacts for material-only changes; generated geometry uses `treeGeometryConfig()`, authored geometry hashes all geometry-affecting document content (never node/cluster counts).
- `BiomeTreeCache::setMaterialActivationCallback(std::function<void(int)>)`, `requestMaterialActivation(const tree::TreeMaterialStampPlan&)`, `ready()`: worker-safe transport of deduplicated raw procedural brush requests to the main/render-thread generator queue; no Vulkan/generator calls occur on worker threads.
- `MemoryReclaimProvider` overrides `memoryReclaimName()`/`memoryReclaimSubsystem()`/`memoryReclaimCategory()`/`memoryReclaimableBytes()`/`memoryCacheBytes()`/`memoryCacheEntries()`/`memoryReclaim(targetBytes, urgent)`; immutable artifacts referenced by live views/model sets are never reclaimed and byte accounting charges each artifact once. The retained authored snapshot is accounted as one cache entry (estimated document/vector/string capacity) and recorded once in `MemoryBudgetController` accounting when attached; active `shared_ptr` users pin it, unreferenced snapshots are LRU-reclaimable, and eviction invalidates neither held snapshots nor cached model sets/artifacts. `#ifdef BIOME_TREE_CACHE_TEST_SEAM` adds deterministic lifecycle/load-scan-publish counters, hook phases and metadata/key benchmark helpers without changing class layout across test/production translation units.
- `BiomeForestBuilder` (`BiomeForestBuilder.hpp`) resolves per-unit `TreeMaterialStampPlan`, fails closed on unavailable non-empty bindings without partial stamps/publication, preserves empty-binding legacy raw policy, and forwards activation requests through the cache. Each unit stamps inside one `OctreeTransaction`; all post-preflight failures/cancellations roll back every instance mutation and discard private unit assets, while commit publishes octree + assets together. `#ifdef BIOME_FOREST_BUILDER_TEST_SEAM` adds `UnitStampTestHook` and `buildWithTestSeam(...)` for deterministic CPU failure injection.
- `TreeLabValidationScene` uses semantic plans with explicit validation minimum-size override; `MadeiraCinematicScene` uses authored semantic bindings and explicit empty-binding legacy raw policy for generated fallbacks.

Phase 12: `OpenWorldTerrainSettings::geologicalTime`
(`GeologicalTimelineConfig`, default disabled, `terrainConfiguration.geologicalTime`
codec, included in `toWorldGenerationConfig()`); `OpenWorldTerrain::geologicalEvolution()`,
`geologicalState()`, `geologicalEvolvedSurface()`; `SceneContentBuilder`/
`SceneDocumentScene` forward `geologicalEvolution()`/`geologicalState()` and optional `geologicalHistoryDiagnostics()` (Task 29 runtime diagnostics built when `VULKAN_GEOLOGY_VALIDATION_VIEW` is set); `LoadOptions::worldGenerationCache` unchanged.


Phase 13: `OpenWorldTerrainSettings::hydrologicalEvolution`
(`HydrologyEvolutionConfig`, default disabled, `terrainConfiguration.
hydrologicalEvolution` JSON codec and `toWorldGenerationConfig()` forwarding);
`OpenWorldTerrain::hydrologicalEvolution()`,
`hydrologyEvolutionField()`, `hydrologicalEvolvedSurface()`; `SceneContentBuilder`/
`SceneDocumentScene` forward these methods; `createMutableEnvironmentField`/
`createEnvironmentField` add an optional final
`const HydrologicalLandscapeProvider*` argument.

Phase 15: `OpenWorldTerrainSettings::wildlife` (`WildlifeConfig`, default
disabled, `terrainConfiguration.wildlife` codec and `toWorldGenerationConfig()`
forwarding); `OpenWorldTerrain::wildlifeWorld()`
(`std::shared_ptr<WildlifeWorld>`) and `wildlifeRenderSnapshot()`
(`std::shared_ptr<const WildlifeRenderSnapshot>`); `SceneContentBuilder`/
`SceneDocumentScene` add matching virtual forwarding methods.

Phase 14: `OpenWorldTerrainSettings::ecologicalEvolution`
(`EcologicalEvolutionConfig`, default disabled, `terrainConfiguration.
ecologicalEvolution` codec and `toWorldGenerationConfig()` forwarding);
`OpenWorldTerrain::ecologicalWorld()` (`std::shared_ptr<EcologicalWorld>`) and
`ecologicalRenderSnapshot()`
(`std::shared_ptr<const EcologicalRenderSnapshot>`); `SceneContentBuilder`/
`SceneDocumentScene` add the same virtual forwarding methods;
`BiomeForestBuildSettings` adds `std::shared_ptr<const EcologicalRenderSnapshot>
ecologicalSnapshot`.


Phase 16: `OpenWorldTerrainSettings::insectEcology` (`InsectEcologyConfig`,
default disabled, `terrainConfiguration.insectEcology` codec and
`toWorldGenerationConfig()` forwarding); `OpenWorldTerrain::insectEcologyWorld()`
(`std::shared_ptr<InsectEcologyWorld>`) and `insectRenderSnapshot()`
(`std::shared_ptr<const InsectRenderSnapshot>`); `SceneContentBuilder`/
`SceneDocumentScene` add matching virtual forwarding methods. World Genesis
Stage G creates insects after ecology and before wildlife and wires the
wildlife `WildlifeInsectFoodProvider`.

## `StadiumWeatherControls` (`StadiumWeatherControls.hpp/.cpp`)

```cpp
struct StadiumWeatherControls {
    bool enabled = true;
    float intensity = 0.55f, dust = 0.38f, dirt = 0.35f, moisture = 0.32f;
    float rain = 0.28f, sun = 0.42f, oxidation = 0.35f;
    float scratches = 0.30f, wear = 0.38f, variation = 0.50f;
    static StadiumWeatherControls defaults();
    bool load(const geojson::Value& block);
    void sanitize();
    glm::uvec3 packedYZW() const;
};
```

`load()` accepts an optional `sceneConfiguration.proceduralWeathering` object,
clamps all controls to `[0,1]`, keeps defaults for missing/invalid fields, and
preserves deterministic bit packing. `packedYZW()` returns
`(dust | dirt<<8 | moisture<<16 | rain<<24, sun | oxidation<<8 | scratches<<16 | wear<<24,
intensity | variation<<8 | enabled<<16)` stored in
`UniformObject::surfaceRuntime.y/z/w`.

### LocalScene Phase 5 helpers
- `uint64_t chunkContentEpoch() const`, `uint64_t bumpChunkContentEpoch()` — monotonic CPU epoch checked by raymarch publication. Task E passes `chunkContentEpoch()` to `ProgressiveResidencyCoordinator` via MyApp bind; LocalScene residency API is unchanged.
- `void invalidateChunkPointerCaches()` — clears `emittedVersion_` across layers before detach/reuse.
- `void beginWholeTreeOperation()`, `void endWholeTreeOperation()`, `bool wholeTreeOperationActive() const` — whole-tree save/export guard queried by the gate.
- `void withLayerTreeReadLock(Layer&, const std::function<void()>& fn)` — one coherent shared `treeMutex` scope; nested `requestSDFCubes`/`requestBoundingBoxes`/`reemitLayer` reuse it.
- `save()` now holds shared tree locks for all serialized layers plus a whole-tree operation guard across serialization/SDF compression; format unchanged.


Task 05: `SceneContentBuilder::terrainHeightSurface()` exposes the authoritative read-only terrain `HeightFunction` selected by a loader (`OpenWorldTerrain` implements it; `SceneDocumentScene` forwards the active component); `WildlifeRenderer`/MyApp consumes it through the read-only `WildlifeHeightFunctionGroundProvider` adapter. `SceneDocumentScene` also accepts generic `heightmap` objects backed by `WildlifeAnalyticTerrain` + the existing `HeightMapDistanceFunction` SDF for the Task 05 diagnostic terrain scene.
