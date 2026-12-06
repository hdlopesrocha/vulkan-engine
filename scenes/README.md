# `scenes/`

All scene code: the Vulkan-free `Scene` documents (`Scene`, `LocalScene`,
`RemoteScene`), the loader contract and every concrete loader, the
application-side scene lifecycle (`SceneManager`, `SceneTab`, `SceneType`,
`SceneTypeRegistry`), the
scene material table and Main's infinite-terrain listener. The folder
deliberately mixes Vulkan-free documents that the headless server and offline
exporters share with app-only managers, so it is the scene *code* folder, not
the saved `.scene` bundle directory: bundles are read and written through
`LocalScene` but are not stored here.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `Scene.hpp/.cpp` | Abstract scene: dynamic layer list, loader entry point, chunk-topology flattening, SDF region/raymarch tables, debug cube walks and layer id constants. |
| `LocalScene.hpp/.cpp` | Octree-backed `Scene`: owns a `ThreadPool` and shared `Layer` objects, saves/loads `.scene` bundles and deduplicates chunk revisions already on the GPU. It adopts the app-global tree layers through `addGlobalLayers` and preserves them across reset/save/load/pool shutdown; `removeGlobalLayers` drops them from a single scene (Lisbon/Madeira and the isolated test/music/pattern scenes do not adopt the shared forest; Lisbon/Madeira build their own scene-local forests instead). Its raymarch-table build has an incremental path that rebuilds only one dirty layer's contiguous BFS slice and splices it into the previous revision. |
| `GlobalTrees.hpp/.cpp` | App-global procedural biome forest for Main/Open World: owns the nine shared tree `Layer`s (ids 3..11), starts its background build lazily when a terrain tab adopts it, uses the shared `BiomeTreeCache`, publishes the assets once on the main thread and stops the octree pools at shutdown. Vulkan-free. |
| `BiomeForestBuilder.hpp/.cpp`, `BiomeForestBuildSettings.hpp`, `BiomeForestAssets.hpp` | Shared forest build used by `GlobalTrees` and the Lisbon/Madeira loaders: places groves with `treeimpostor::findBiomeForests`, takes the cached nine tree models, creates per-place impostor/leaf-card assets and stamps the SDF into the target octrees. The scene path resets each target to the terrain's root cube and uses the scene's own DEM height function. |
| `BiomeTreeCache.hpp/.cpp`, `BiomeTreeModel.hpp` | App-owned cache of the nine baked tree models (generated `TreeHandler` + immutable `LayerImpostorAtlas`). The first forest builds it once; Main, Lisbon and Madeira then only place/stamp instances and share the atlases. Thread-safe lazy build with cancellation. |
| `RemoteScene.hpp/.cpp` | `Scene` backed by the chunk-streaming server; downloads the snapshot, replays records through stub nodes and receives live batches on a receiver thread. |
| `SceneLoaderCallback.hpp`, `SceneCameraPose.hpp` | Loader contract (layer octrees/handlers, impostor and foliage bindings, persistent event listener) and the optional framing pose/far plane a loader supplies. |
| `MainSceneLoader.hpp` | Full Main scene: a round heightmap island clipped to a ball, with a flat-topped sea, fire, roads, the shared `TestObjectCatalog`; owns the camera-following `InfiniteTerrainListener`. The biome trees are no longer part of this loader — `GlobalTrees` builds them lazily when a Main/Open World tab adopts the shared layers. |
| `OpenWorldLoader.hpp` | Inigo Quilez-style open world: a 30.7 km square island height field with ridged mountains and an exact shoreline water clip. |
| `LisbonLoader.hpp` | Real-world Lisbon scene: a 40 x 50 km UTM 29N crop built at runtime by opening the zipped EU-DEM tiles one by one through GDAL and warping the mosaic in memory, the Tagus/Atlantic water volume, a scene-local nine-layer biome forest placed on the real DEM, the five per-scene landmark layers (`Cristo Rei`, `Ponte 25 de Abril`, `Castelo de São Jorge`, `Aqueduto das Águas Livres`, `Padrão dos Descobrimentos`) and the OSM main-highway network stamped into the terrain as additive asphalt benches/embankments; forest and landmark layers use near-SDF/far-impostor hand-off. |
| `LisbonGeoreference.hpp` | UTM crop bounds, landmark coordinates/yaw and bridge bearing shared by the loader and `models/`. |
| `MadeiraLoader.hpp` | Madeira archipelago scene: three Copernicus GLO-30 DSM tiles under `heightmaps/madeira/`, opened one by one through GDAL and warped to UTM 28N at 200 m; terrain, Atlantic water and a scene-local nine-layer biome forest placed on the real DEM. |
| `MadeiraGeoreference.hpp` | UTM 28N centre, 112 x 88 km crop, 200 m grid, elevation range and `utmToWorld`. |
| `TestSceneLoader.hpp`, `TestScene.hpp` | Test-object loader and its document: single-shape mode stamps the selected `TestShape` (the enum itself stays in `utils/TestShape.hpp`) at the origin, with per-shape camera framing. |
| `TestObjectCatalog.hpp` | Shared catalogue that stamps every test shape (including generated trees) into layer octrees, used by the Main and Test loaders. |
| `MusicSceneLoader.hpp`, `MusicScene.hpp` | Music-reactive scene: seven horizontal capsules on nine secondary-SDF pattern slots, with its descriptor and camera pose. |
| `PatternTestLoader.hpp`, `BlendTestLoader.hpp`, `DisplacementTestLoader.hpp` | Focused deterministic test scenes for pattern displacement, smooth blending and true displacement without the full catalogue build. |
| `InfiniteTerrainListener.hpp/.cpp` | Extends the Main height field around the camera: one smooth heightmap volume per update after an occupancy probe (coverage radius horizontally, map-ball radius vertically), using the initial map sphere for the probe height and plane, deferred until after submission. |
| `SceneMaterialTable.hpp/.cpp`, `SceneTextureTriple.hpp`, `SceneMixerDesc.hpp` | Built-in 35 texture triples, 12 generated mixer layers, stable `kSceneLayerBark*` indices and the default `MaterialProperties` table shared with the headless paths. |
| `SceneManager.hpp/.cpp` | Tab list, deferred switch/close/new/load requests, background content build, content state/error and the main-thread `poll()`. The host boundary lives in `SceneHost.hpp`, the per-build snapshot in `LoadContext.hpp`. |
| `SceneHost.hpp` | Application-side hooks implemented by `MyApp`: quiesce/rebuild GPU state, fill load options, snapshot layer handlers and switch tabs. |
| `LoadContext.hpp` | Per-build snapshot of layer handlers, material slots and settings handed to the content build thread. |
| `SceneTab.hpp/.cpp` | One scene document: owned `World`, persisted `Camera`, type id, selected `TestShape`, tree parameters, source path, ready flag and the loader kept alive for persistent listeners. |
| `SceneType.hpp` | Built-in type ids (`empty`, `main`, `open-world`, `lisbon`, `madeira`, `test`, `music`, `pattern-test`, `blend-test`, `displacement-test`), factory/presentation metadata (`testShapePicker`, `musicReactive`, `editable`, `globalForest`, `sceneForest`) and the `SceneType` value. |
| `LoadOptions.hpp` | Loader parameters resolved on the main thread (selected test shape, material slots, settings pointer, tree inputs, foliage snapshot, keep-camera flag). |
| `SceneTypeRegistry.hpp/.cpp` | Registry of procedural scene factories and `SceneTypeRegistry::builtins()`. |
| `SceneMaterialController.hpp/.cpp` | Owns the nine secondary-SDF pattern material slots: authored catalogue defaults vs MusicScene axis/displacement setup, plus per-frame music modulation from `MusicAudioFrame`. |
| `MusicAudioFrame.hpp` | Compact per-frame music analysis (amplitude, bass/mid/high, beat, playing) consumed by the material layer. |
| `SceneDebugOverlayController.hpp/.cpp` | Keeps SDF-cube and mesh bounding-box debug overlays in sync with their settings; toggling on performs the one-shot chunk collection. |
| `SceneWindowLayout.hpp` | Header-only binary split-tree layout for tiled scene panes: open/close/focus/maximize, flattened pane rectangles and draggable splitter handles. |

## Notes

- `SceneLoaderCallback` is the loader contract: `SceneManager` looks a type up
  in its `SceneTypeRegistry`, the type's factory creates a loader, and the
  loader populates the tab's layer octrees and supplies optional impostor
  assets, foliage assets, a camera pose and a persistent event listener. The
  application supplies GPU wiring through the `SceneHost` interface, so the
  documents and managers here stay CPU-only.
- Landmark geometry and the OSM road reader live in [`models/`](../models/README.md)
  (`models/statues`, `models/buildings`, `models/infrastructure`); Lisbon
  appends five named per-scene Solid layers, `Cristo Rei`,
  `Ponte 25 de Abril`, `Castelo de São Jorge`, `Aqueduto das Águas Livres`
  and `Padrão dos Descobrimentos`, in `MyApp::prepareContentLoad` before the
  build. Roads reuse the opaque terrain layer, so they add no octree root.
  The loader receives their positional ids/names through
  `SceneLoaderCallback::setSceneLayers`, stamps them with no-op chunk
  collectors and returns near/far impostor bindings with
  the two independent gates; the raymarch table renders the real SDF and
  `TreeImpostorRenderer` the billboard.
- `GlobalTrees` is app-owned, not tab-owned: `MyApp` constructs it once, injects
  the same `Layer` objects into every terrain `LocalScene` that sets
  `SceneType::globalForest` (Main, Open World, and an unknown/loaded file)
  through `SceneHost::tabCreated`/`installGlobalLayers`, and publishes the
  finished assets from `postSubmit`. Its build starts lazily on the first tab
  that adopts it, so Lisbon/Madeira/Test tabs do not pay for the shared forest.
  `Scene::globalLayerCount/globalLayerAt` expose that subset to the Layers
  widget. Global layers are marked `Layer::isGlobal()` and are skipped by
  per-scene reset, save and shutdown.
- Lisbon and Madeira set `SceneType::sceneForest`: `MyApp` adds their nine
  scene-local tree layers (ids 3..11) before the content build, and the loader
  stamps them with `sceneforest::build` on its own DEM height function. The
  global forest stays off for those types. Test/Music/pattern types set both
  flags false, so a TestScene capture stays at 2 roots / ~900 nodes instead of
  11 roots / ~220k nodes and cannot trip the GPU watchdog.
  `BiomeTreeCache` generates and bakes the nine models once (default four
  `VULKAN_TREE_BAKE_UNITS`); every later scene forest only creates instance
  lists and stamps them (default six `VULKAN_TREE_STAMP_UNITS`), so a scene
  switch no longer pays the 9--12 s generation/atlas bake again. The cached
  `LayerImpostorAtlas` data is shared by Main, Lisbon and Madeira; each layer
  keeps only its own `LayerImpostorInstance` list and `LayerFoliage` cards.
  The forest layers are appended after the Lisbon landmarks, so their roots
  form the trailing raymarch tail: `MyApp::updateTreeRealLayer` hides a root
  outside its grove hand-off, trims the trailing hidden root count and removes
  the matching leaf-card tail. At the default cameras Lisbon visits 6 of 16
  roots (0.999--1.004 s) and Madeira 2 of 11 (0.729 s), with the billboards
  covering the gap up to the 1.10/1.30 hand-off hysteresis.
- `.scene` V3 bundles no longer store the nine tree layers; V2 bundles that do
  are still readable (their positions 3..11 are consumed and discarded because
  the forest is rebuilt at startup).
- `SceneTab` keeps its `SceneLoaderCallback` alive so a loader-owned event
  listener (for example the Main scene's infinite terrain) outlives the content
  build.
- `MainSceneLoader::loadScene` prints one `[load] <phase> <ms>` line per phase
  (`terrain`, `props`, `objects`, `water`, `fire+road`, `triangle strips`,
  `paint boxes`) plus `[load] loader total <ms>`. `GlobalTrees` runs on its own
  setup thread and prints `[load] global trees placement|bake|stamp|total
  <ms>` plus `[load] global trees published <ms>` when the main thread attaches
  the shared assets. `MyApp` adds `[load] impostor upload <ms>` for the
  synchronous GPU mirror that runs on the render thread before the first
  drawable frame. These lines are the attribution source for the loader budget
  in
  [docs/renderdoc/mainscene_loader_rendering.tex](../docs/renderdoc/mainscene_loader_rendering.tex).
- `SceneManager::stopPools()` is terminal because thread pools cannot restart;
  it is only for shutdown or the device-lost path.
- `SceneManager`, `SceneTab`, `SceneTypeRegistry`, `SceneMaterialController` and
  `SceneDebugOverlayController` are app-only: the Makefile's `SERVER_OBJS`
  filter excludes their `.o` files from `bin/server`. `Scene`, `LocalScene`,
  `RemoteScene` and `SceneMaterialTable` are Vulkan-free and are shared with
  the headless server and the offline Blender exporter.
- `SceneMaterialTable` must match the texture-array layer order; the CPU
  `GrassPlacement`/`LandBrush` shader twins and the layer/impostor assets remain
  in [utils/README.md](../utils/README.md).
- The tiled workspace and its per-pane rendering are described in
  [docs/scene-windows.md](../docs/scene-windows.md).
