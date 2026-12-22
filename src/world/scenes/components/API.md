# `src/world/scenes/components/` API

All components implement `SceneContentBuilder` and are owned by
`SceneDocumentScene`; they receive the `.vkscene` document through
`setSceneDocument()`.

- `HeightmapIslandTerrain`: `HeightmapIslandTerrain()`, `explicit HeightmapIslandTerrain(Settings*)`, `setSettings(Settings*)`, `eventHandler()`, `rebindEventHandlers()`, `eventLayerOctree()`, `hasPendingEvents()`, `processPendingEvents()`, `cameraPose()`, `loadScene()` (document-driven heightmap island, sea, fire, catalogue display and infinite-terrain listener).
- `OpenWorldTerrain`: constants `kTileSize`, `kTiles`, `kMapSize`, `kHalfExtent`, `kPeakHeight`, `kMinY`, `kMaxY`, `kWaterLevel`, `kMapRootSize`, `kTextureCycleMeters`, `kTextureUvScale`; `static OpenWorldTerrainSettings defaultTerrainSettings()`; constructor `(foliage::FoliageSettings, shared_ptr<BiomeTreeCache>)`; `setTerrainSettings()`, `terrainSettings()`, `setTerrainBrushIndex()`, `setSceneLayers()`, `layerImpostors()`, `layerFoliage()`, `takePendingSceneForest()`, `loadScene()`, `cameraPose()`, `static stampWater(Octree&, const BoundingBox&, float waterLevel, float tileSize, Handler&, Handler&, float marginTiles = 2.0f, float tileMultiplier = 4.0f)`.
- `LisbonTerrain`: constructor `(foliage::FoliageSettings, shared_ptr<BiomeTreeCache>)`; `setSceneLayers()`, `loadScene()` (reads all crop/model placement from the document; stamps landmarks via `ModelDocument::stamp()`), `layerImpostors()`, `layerFoliage()`, `cameraPose()`, `takePendingSceneForest()`.
- `MadeiraTerrain`: same interface as `LisbonTerrain`; reads crop/ocean/directory parameters from the document.
- `DesertBiome`: constants `kHalfExtent`, `kMinY`, `kMaxY`, `kTileSize`, `kRootSize`, `kRootMinY`, `kDefaultPlantsPerLayer`, `kPlantLayerCount`; constructor `(foliage::FoliageSettings, shared_ptr<PlantCache>)`; `setSceneLayers()`, `loadScene()`, `layerImpostors()`, `layerFoliage()`, `cameraPose()`.
