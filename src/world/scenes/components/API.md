# `src/world/scenes/components/` API

All components implement `SceneContentBuilder` and are owned by
`SceneDocumentScene`; they receive the `.vkscene` document through
`setSceneDocument()`.

- `HeightmapIslandTerrain`: `HeightmapIslandTerrain()`, `explicit HeightmapIslandTerrain(Settings*)`, `setSettings(Settings*)`, `eventHandler()`, `rebindEventHandlers()`, `eventLayerOctree()`, `hasPendingEvents()`, `processPendingEvents()`, `cameraPose()`, `loadScene()` (document-driven heightmap island, sea, fire, catalogue display and infinite-terrain listener).
- `OpenWorldTerrain`: constants `kTileSize`, `kTiles`, `kMapSize`, `kHalfExtent`, `kPeakHeight`, `kMinY`, `kMaxY`, `kWaterLevel`, `kMapRootSize`, `kTextureCycleMeters`, `kTextureUvScale`; `static OpenWorldTerrainSettings defaultTerrainSettings()`; constructor `(foliage::FoliageSettings, shared_ptr<BiomeTreeCache>)`; `setTerrainSettings()`, `terrainSettings()`, `setTerrainBrushIndex()`, `setSceneLayers()`, `layerImpostors()`, `layerFoliage()`, `takePendingSceneForest()`, `loadScene()`, `cameraPose()`, `static stampWater(Octree&, const BoundingBox&, float waterLevel, float tileSize, Handler&, Handler&, float marginTiles = 2.0f, float tileMultiplier = 4.0f)`.
- `LisbonTerrain`: constructor `(foliage::FoliageSettings, shared_ptr<BiomeTreeCache>)`; `setSceneLayers()`, `loadScene()` (reads all crop/model placement from the document; stamps landmarks via `ModelDocument::stamp()`; stamps only OSM lakes into the transparent water layer via `stampInlandWater()` and paints OSM rivers into the opaque terrain via `paintInlandRivers()` using `sceneConfiguration.riverPaint` `RiverSurfaceConfig`; `VULKAN_NO_INLAND_WATER` skips both), `layerImpostors()`, `layerFoliage()`, `cameraPose()`, `takePendingSceneForest()`.
- `MadeiraTerrain`: same interface as `LisbonTerrain`; reads crop/ocean/directory parameters from the document; same lake-preserving/opaque-river painting integration and `VULKAN_NO_INLAND_WATER` skip.
- `DesertBiome`: constants `kHalfExtent`, `kMinY`, `kMaxY`, `kTileSize`, `kRootSize`, `kRootMinY`, `kDefaultPlantsPerLayer`, `kPlantLayerCount`; constructor `(foliage::FoliageSettings, shared_ptr<PlantCache>)`; `setSceneLayers()`, `loadScene()`, `layerImpostors()`, `layerFoliage()`, `cameraPose()`.

Real-world texture scale: `OpenWorldTerrain`, `LisbonTerrain`, `MadeiraTerrain`,
`DesertBiome` and `InlandWaterStamp` construct their `TriplanarMappingPainter`
(and tree `uvScale`) with `glm::vec2(1.0f)` — one texture cycle per metre,
matching `OpenWorldTerrainConfig::kTextureUvScale`. `HeightmapIslandTerrain`
(catalogue and terrain) and `InfiniteTerrainListener` keep Main's historical
`glm::vec2(0.01f)` (100 m cycle) exception. `BiomeForestBuildSettings` defaults
`treeUvScale` to `1.0`; `GlobalTrees` overrides it to `0.01` for Main while
Open World, Lisbon and Madeira pass/use `1.0`.
