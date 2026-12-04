# `utils/`

Vulkan-free scene/content layer used by the application, the headless server
and the offline exporters. It defines the `Scene` abstraction and its local and
remote implementations, the procedural scene loaders, layers/impostors, the
shared material and tree catalogues, and the small file/network helpers those
paths need.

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
| `TestSceneLoader.hpp`, `TestScene.hpp`, `TestShape.hpp` | Test-object loader: single-shape mode stamps the selected `TestShape` at the origin, with per-shape camera framing and the enum used by the UI. |
| `TestObjectCatalog.hpp`, `TreeShapeCatalog.hpp` | Shared catalogue that stamps every test shape (including generated trees) plus the `TestShape` -> `tree::TreePreset` mapping. |
| `MusicSceneLoader.hpp`, `MusicScene.hpp` | Music-reactive scene: seven horizontal capsules on nine secondary-SDF pattern slots, with its descriptor and camera pose. |
| `PatternTestLoader.hpp`, `BlendTestLoader.hpp`, `DisplacementTestLoader.hpp` | Focused deterministic test scenes for pattern displacement, smooth blending and true displacement without the full catalogue build. |
| `BlenderExport.hpp/.cpp` | Offline `.glb`/`.blend` export of the tessellated octree, including materials, grass, water and SDF effect proxies. |
| `Layer.hpp`, `LayerImpostor.hpp`, `LayerImpostorInstance.hpp`, `LayerFoliage.hpp`, `LayerRendererType.hpp` | One scene layer (octree + renderer kind + enabled/impostor gates), the CPU billboard atlases (premultiplied albedo + mip chain, plus the normal/leaf-mask/AO shading atlas), one world placement per baked instance, and the instanced leaf-card asset with the source tree/transforms used to rebuild it. |
| `SceneMaterialTable.hpp/.cpp`, `SceneTextureTriple.hpp`, `SceneMixerDesc.hpp` | Built-in 35 texture triples, 12 generated mixer layers, stable `kSceneLayerBark*` indices and the default `MaterialProperties` table shared with the headless paths. |
| `TreeBiomeCatalog.hpp`, `TreeImpostor.hpp/.cpp` | Three tree families x three generations: biome gates/placement profiles, sphere-limited map placement, and CPU baking/placement of their 12x3-view billboard atlases. The bake draws the branch skeleton plus leaf cards sampled from `textures/foliage/atlas/leaf_atlas_{color,normal,params}.png`, records unlit linear albedo, a tree-space canopy normal with leaf-normal detail, leaf/trunk coverage and depth AO, and generates the premultiplied mip chain. No SDF leaf volume is baked. |
| `GltfWriter.hpp/.cpp` | Minimal self-contained glTF 2.0 binary writer: aligned buffer views, triangle/point primitives, embedded images, PBR materials and float custom attributes. |
| `WsClient.hpp/.cpp`, `WsSha1.hpp` | Blocking masked WebSocket client with fragmentation, ping/pong and gzip payloads; shared RFC 6455 SHA-1/Base64 handshake helper. |
| `GraphicsSettingsCommand.hpp` | Applies the `Maximum`/`Minimal` graphics presets to global `Settings`; per-layer water values and `textureArraySize` are left untouched. |
| `Brush3dManager.hpp`, `BrushControlMode.hpp`, `BrushPaintMode.hpp`, `BrushDragMode.hpp` | Brush entry list, selection and the shared control/paint/drag modes used by the radial menu and brush panels. |
| `GrassPlacement.hpp/.cpp` | Deterministic CPU grass placement and biome gate, the offline twin of `VegetationPlacement.comp`. |
| `LandBrush.hpp/.cpp` | CPU terrain material classification for the LandBrush sentinel and normal brushes, the twin of `LandBrush.glsl`. |
| `InfiniteTerrainListener.hpp/.cpp` | Extends the Main height field around the camera: one smooth heightmap volume per update after an occupancy probe (coverage radius horizontally, map-ball radius vertically), using the initial map sphere for the probe height and plane, deferred until after submission. |
| `OctreeRaymarchTable.hpp/.cpp`, `OctreeRaymarchNode.hpp`, `OctreeRaymarchRoot.hpp`, `OctreeRaymarchPayload.hpp` | CPU-side flattened SDF raymarch table and its shader-mirrored node/root/payload layouts. The table also carries host-only build provenance (`incrementalSafe`, `layerSignature`) and a deterministic byte hash for full-vs-incremental verification. |
| `RaymarchDirtyRegion.hpp`, `RaymarchBuildMode.hpp` | The paint funnel's dirty layer + world AABB (or whole-layer fallback) consumed by the incremental table/vegetation revision, and the full-vs-incremental build mode the worker reports back for the publish log. |
| `FileReader.hpp/.cpp` | Static whole-file loader returning `std::vector<char>`. |

## Notes

- The folder is deliberately Vulkan-free: the Blender exporter and
  `bin/server` reuse it without linking the renderer. `Scene` also declares the
  GPU-topology flattening interface without knowing the GPU types.
- Loaders implement `SceneLoaderCallback`; `scene::SceneTab` owns the loader for
  the tab's lifetime, which keeps persistent listeners valid. See
  [scene/README.md](../scene/README.md).
- `GrassPlacement` and `LandBrush` must stay in sync with their GLSL twins;
  `SceneMaterialTable` must match the texture-array layer order.
- A brush edit records one dirty layer + world AABB (`RaymarchDirtyRegion`).
  `LocalScene::buildRaymarchTableIncremental` rebuilds that layer's contiguous
  BFS slice, splices it into a copy of the published table, patches the shifted
  absolute child bases and later layer roots, and falls back to the full walk on
  any cap, layer-list or structural precondition it cannot prove. The untouched
  layers stay byte-identical, so a full rebuild of the same state is the
  reference (`VULKAN_RAYMARCH_VERIFY=1` compares both and logs `VERIFY MATCH`).
- A tree impostor colour atlas is 3072x768 RGBA8 (9.0 MiB); the full
  12-level premultiplied mip chain is 12.0 MiB, and the half-resolution
  shading atlas (octahedral normal + leaf mask + AO) adds 2.25 MiB. The Main
  scene's nine layers cost about 108 MiB + 20 MiB in the CPU assets and another
  128 MiB in the mirrored GPU images. The bake reads
  `textures/foliage/atlas/leaf_atlas_{color,normal,params}.png` relative to
  the working directory (the app runs from `bin/`); a missing leaf atlas leaves
  the bake with branches only. The three 2048x1024 maps are cached
  once per process (24 MiB total) and shared by every layer bake.
- `WsClient` is not internally synchronized; `RemoteScene` gives it a single
  owner. The wire format is documented in [docs/agent-api.md](../docs/agent-api.md).
  Export details live in [docs/blender_export.md](../docs/blender_export.md).
