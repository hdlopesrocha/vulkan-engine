# `scenes/`

All scene code: the Vulkan-free `Scene` documents (`Scene`, `LocalScene`,
`RemoteScene`), the loader contract and every concrete loader, the
application-side scene lifecycle (`SceneManager`, `SceneTab`, `SceneType`), the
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
| `LocalScene.hpp/.cpp` | Octree-backed `Scene`: owns a `ThreadPool` and shared `Layer` objects, saves/loads `.scene` bundles and deduplicates chunk revisions already on the GPU. Its raymarch-table build has an incremental path that rebuilds only one dirty layer's contiguous BFS slice and splices it into the previous revision. |
| `RemoteScene.hpp/.cpp` | `Scene` backed by the chunk-streaming server; downloads the snapshot, replays records through stub nodes and receives live batches on a receiver thread. |
| `SceneLoaderCallback.hpp`, `SceneCameraPose.hpp` | Loader contract (layer octrees/handlers, impostor and foliage bindings, persistent event listener) and the optional framing pose/far plane a loader supplies. |
| `MainSceneLoader.hpp` | Full Main scene: a round heightmap island clipped to a ball, with a flat-topped sea, fire, roads, the shared `TestObjectCatalog` and nine concurrently stamped tree layers (branch SDF, baked impostors and retained leaf-card sources); owns the camera-following `InfiniteTerrainListener`. |
| `OpenWorldLoader.hpp` | Inigo Quilez-style open world: a 30.7 km square island height field with ridged mountains and an exact shoreline water clip. |
| `LisbonLoader.hpp` | Real-world Lisbon scene: a 15 km square of downloaded Copernicus GLO-30 elevation, sampled by `SatelliteDistance` at the raster's native 30 m tile size, clipped to the map box, plus the Tagus/Atlantic water volume over a prepared −5 m seabed. |
| `ChristRedeemerSceneLoader.hpp` | Lisbon's Cristo Rei monument in SDF: 82 m arched pedestal, plaza and terraces, and a 27 m figure built from a fluted `RobeDistanceFunction`, tapered-capsule arms/fingers and ellipsoid head/face details. |
| `TestSceneLoader.hpp`, `TestScene.hpp` | Test-object loader and its document: single-shape mode stamps the selected `TestShape` (the enum itself stays in `utils/TestShape.hpp`) at the origin, with per-shape camera framing. |
| `TestObjectCatalog.hpp` | Shared catalogue that stamps every test shape (including generated trees) into layer octrees, used by the Main and Test loaders. |
| `MusicSceneLoader.hpp`, `MusicScene.hpp` | Music-reactive scene: seven horizontal capsules on nine secondary-SDF pattern slots, with its descriptor and camera pose. |
| `PatternTestLoader.hpp`, `BlendTestLoader.hpp`, `DisplacementTestLoader.hpp` | Focused deterministic test scenes for pattern displacement, smooth blending and true displacement without the full catalogue build. |
| `InfiniteTerrainListener.hpp/.cpp` | Extends the Main height field around the camera: one smooth heightmap volume per update after an occupancy probe (coverage radius horizontally, map-ball radius vertically), using the initial map sphere for the probe height and plane, deferred until after submission. |
| `SceneMaterialTable.hpp/.cpp`, `SceneTextureTriple.hpp`, `SceneMixerDesc.hpp` | Built-in 35 texture triples, 12 generated mixer layers, stable `kSceneLayerBark*` indices and the default `MaterialProperties` table shared with the headless paths. |
| `SceneManager.hpp/.cpp` | Tab list, deferred switch/close/new/load requests, background content build, content state/error and the main-thread `poll()`; also defines `LoadContext` and the `SceneHost` hooks. |
| `SceneTab.hpp/.cpp` | One scene document: owned `World`, persisted `Camera`, type id, selected `TestShape`, tree parameters, source path, ready flag and the loader kept alive for persistent listeners. |
| `SceneType.hpp/.cpp` | Built-in type ids (`empty`, `main`, `open-world`, `lisbon`, `christ-redeemer`, `test`, `music`, `pattern-test`, `blend-test`, `displacement-test`), `LoadOptions`, factory/presentation metadata and `SceneTypeRegistry::builtins()`. |
| `SceneMaterialController.hpp/.cpp` | Owns the nine secondary-SDF pattern material slots: authored catalogue defaults vs MusicScene axis/displacement setup, plus per-frame music modulation from `MusicAudioFrame`. |
| `SceneDebugOverlayController.hpp/.cpp` | Keeps SDF-cube and mesh bounding-box debug overlays in sync with their settings; toggling on performs the one-shot chunk collection. |
| `SceneWindowLayout.hpp` | Header-only binary split-tree layout for tiled scene panes: open/close/focus/maximize, flattened pane rectangles and draggable splitter handles. |

## Notes

- `SceneLoaderCallback` is the loader contract: `SceneManager` looks a type up
  in its `SceneTypeRegistry`, the type's factory creates a loader, and the
  loader populates the tab's layer octrees and supplies optional impostor
  assets, foliage assets, a camera pose and a persistent event listener. The
  application supplies GPU wiring through the `SceneHost` interface, so the
  documents and managers here stay CPU-only.
- `SceneTab` keeps its `SceneLoaderCallback` alive so a loader-owned event
  listener (for example the Main scene's infinite terrain) outlives the content
  build.
- `SceneManager::stopPools()` is terminal because thread pools cannot restart;
  it is only for shutdown or the device-lost path.
- `SceneManager`, `SceneTab`, `SceneType`, `SceneMaterialController` and
  `SceneDebugOverlayController` are app-only: the Makefile's `SERVER_OBJS`
  filter excludes their `.o` files from `bin/server`. `Scene`, `LocalScene`,
  `RemoteScene` and `SceneMaterialTable` are Vulkan-free and are shared with
  the headless server and the offline Blender exporter.
- `SceneMaterialTable` must match the texture-array layer order; the CPU
  `GrassPlacement`/`LandBrush` shader twins and the layer/impostor assets remain
  in [utils/README.md](../utils/README.md).
- The tiled workspace and its per-pane rendering are described in
  [docs/scene-windows.md](../docs/scene-windows.md).
