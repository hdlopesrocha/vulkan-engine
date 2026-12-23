# `src/world/scenes/components/`

Generic document-driven terrain/forest/plant content components used by
`SceneDocumentScene`. They contain engine algorithms, not scene geometry:
all sizes, placements, paths, biome/forest/rock/plant recipes and layer names
come from the active `.vkscene` document (and optional per-tab terrain settings
snapshots). Per-scene C++ loader classes and `SceneLoaderFactory` no longer
exist.

**API reference:** [API.md](API.md)

| File | Role |
|---|---|
| `HeightmapIslandTerrain.hpp` | Heightmap-island terrain component (`main.vkscene`): reads terrain/fire/testCatalogue config, builds the round clipped heightmap island, sea, fire, catalogue display geometry and camera-following `InfiniteTerrainListener`. Keeps Main's historical `0.01` triplanar UV scale (100 m texture cycle). |
| `OpenWorldTerrain.hpp` | Open-world terrain component (`open-world`/`dynamic-materials`): Classic fBM or Fibonacci Curves surface, water slab, scene-local biome forest late binding and `defaultTerrainSettings()`/`stampWater()` helpers; real-world `1.0` uvScale (1 m cycle). |
| `LisbonTerrain.hpp` | Satellite DEM component for Lisbon: all UTM crop/directory/landmark placement values come from `lisbon.vkscene`; landmarks are stamped from `.vkmodel` documents; OSM lakes are stamped as transparent prisms and rivers are painted into the opaque terrain (`sceneConfiguration.riverPaint`) for `RiverSurface.glsl`; OSM woodland/inland water and scene-local biome forest use the real-world `1.0` uvScale (1 m cycle). |
| `MadeiraTerrain.hpp` | Satellite DEM component for Madeira: crop/directories/elevation/ocean parameters from `madeira.vkscene`; OSM lakes are transparent prisms and rivers/levadas are painted into the opaque terrain (`sceneConfiguration.riverPaint`); OSM woodland/water and scene-local biome forest use the real-world `1.0` uvScale (1 m cycle). |
| `DesertBiome.hpp/.cpp` | Dune/rock/plant biome component: all dune, rock and plant parameters come from `desert.vkscene`; eight plant layers with shared atlas/card bindings; terrain, rocks and plant stamps use the real-world `1.0` uvScale (1 m cycle). |
