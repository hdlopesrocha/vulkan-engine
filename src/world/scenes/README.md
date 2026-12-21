# `src/world/scenes/`

All scene code: the Vulkan-free `Scene` documents (`Scene`, `LocalScene`,
`RemoteScene`), the loader contract and every concrete loader, the
application-side scene lifecycle (`SceneManager`, `SceneTab`, `SceneType`,
`SceneTypeRegistry`), the
scene material table and Main's infinite-terrain listener. The folder
deliberately mixes Vulkan-free documents that the headless server and offline
exporters share with app-only managers, so it is the scene *code* folder, not
the saved `.scene` bundle directory: bundles are read and written through
`LocalScene` but are not stored here. The built-in `.vkscene` scene documents
live in [`assets/scenes/`](../../assets/scenes/README.md) and are loaded by the
format code in [`document/`](document/README.md).

**API reference:** [API.md](API.md)

> **Module boundaries:** `SceneManager`, `SceneTab`, `SceneTypeRegistry` and
> `SceneMaterialController` live in `src/app/scenes/`; `SceneMaterialTable`
> and its descriptors live in `src/geometry/materials/`;
> `SceneDebugOverlayController` and `World` live in `src/render/scene/`;
> `ChunkProtocol`/`ChunkRecord`/`SceneMetaLayer`/`MeshData` live in
> `src/world/scenes/remote/protocol/`; `BlenderExport` lives in
> `src/world/scenes/export/`; `TestShape` lives in `src/core/types/`.


## Contents

| File / folder | Purpose |
|---|---|
| `SurfaceMappingTestLoader.hpp/.cpp` | Dedicated `surface-mapping` test scene (A sphere, B torus, C complex rock terrain, D recursive SDF CSG, E wavy chunk/LoD terrain slab) sharing one material so mapping modes can be compared without geometry/material changes; the default rock material is organic/natural (SDF Surface-Following per-material default), while `VULKAN_SURFACE_MAPPING_MODE` assigns that algorithm to every material for triplanar/sdf/spline benchmarks; `VULKAN_SURFACE_MAPPING_SCENE=1` or `VULKAN_GENERATE_SCENE=surface-mapping`. |
| `Scene.hpp/.cpp` | Abstract scene: dynamic layer list, loader entry point, chunk-topology flattening, SDF region/raymarch tables, debug cube walks, layer id constants, scene-owned `LightCollection`, per-scene `SceneEnvironment`, per-scene `SdfCompressionConfig`/`SdfCompressionStats` (`sdfCompression()`, `setSdfCompression()`, `markSdfCompressionChanged()`, `sdfCompressionRevision()`, `sdfCompressionStats()`), and validated compressed layer documents keyed by `Layer::Id` (`setCompressedLayerDocuments()`, `clearCompressedLayerDocuments()`, `compressedLayers()`, `compressedLayerIds()`, `compressedDocumentRevision()`). |
| `SceneEnvironment.hpp/.cpp` | Scene-owned weather document: `SkySettings`, `CloudSettings`, `AtmosphereSettings`, per-layer `WaterSettings`, `WindSettings`, the scene's own `weather::WeatherSystem`, and an `initialized` flag. `copyLiveToSceneEnvironment` / `copySceneEnvironmentToLive` mirror the live renderer/widget blocks on deactivate/activate so every tab keeps its own look. |
| `SceneLightPresets.hpp/.cpp` | Applies authored per-scene lights from the `.vkscene` documents (`applySceneLightPreset(lights, document)` and the `sceneType` overload resolving the built-in library); replaces, never appends, and applies only the Lighting Test `VULKAN_LIGHT_PROFILE`/`VULKAN_LIGHT_COUNT` benchmark overrides after the document preset. |
| `document/` | `.vkscene` scene document format (`SceneDocument`, `SceneDocumentCamera`, `SceneDocumentLight`, `SceneDocumentLayer`, `SceneDocumentLibrary`, JSON helpers): deterministic serialization, validation/forbidden-state rejection, portable export, content hash and built-in library loading. See [document/README.md](document/README.md) and [docs/specs/scene-document.md](../../docs/specs/scene-document.md). |
| `SceneLoaderFactory.hpp/.cpp` | Routes a `.vkscene` document first to the generic `SceneProgramScene` when `sceneConfiguration.program` is present, otherwise maps its `sceneType` builder id to the dedicated procedural loader; reports which scene types have option/environment-dependent camera poses. |
| `program/` | Data-driven `.vkscene` scene program compiler/runner: `SceneProgram` parses/validates the JSON program (root/defaults/buckets/limits/constants/materials/`BrushEntry` brushes/functions/steps/impostors/`graphicsPolicy`/procedural bases); `SceneProgramScene` resets layers, executes steps/functions, stamps SDFs, emits impostor instances and bakes SDF-model atlases. Uses the `src/core/expr/` expression core. See [program/README.md](program/README.md) and [program/API.md](program/API.md). |
| `OpenWorldTerrainSettings.hpp/.cpp` additions | `readConfiguration(geojson::Value)` / `writeConfiguration()` codec for the `.vkscene` `terrainConfiguration` block. |
| `LocalScene.hpp/.cpp` | Octree-backed `Scene`: owns a `ThreadPool` and shared `Layer` objects, saves/loads `.scene` bundles V1--V9 (V7 appends the per-scene compression config and optional per-layer `SdfCompressedOctree` sections; V8 appends a length-prefixed JSON SurfaceEffectStore document after the compression block; V9 carries the climate profile/simulation state through environment format 9 / WeatherSystem format 6; original octree streams remain exact fallback). On V7 save the computed documents are stored on the live scene via `setCompressedLayerDocuments()`; on V7 load each saved `layerIndex` is mapped to the corresponding current non-global layer's `Layer::Id`, out-of-range references warn and fall back to the original octree. It deduplicates chunk revisions already on the GPU. It adopts the app-global tree layers through `addGlobalLayers` and preserves them across reset/save/load/pool shutdown; `removeGlobalLayers` drops them from a single scene (Lisbon/Madeira/Open World/Dynamic Materials and the isolated test/music/pattern scenes do not adopt the shared forest; those terrain scenes build their own scene-local forests instead). Its raymarch-table build has an incremental path that rebuilds only one dirty layer's contiguous BFS slice and splices it into the previous revision; while walking stored nodes it records each layer's referenced procedural brush bases and raw brush indices (`OctreeRaymarchTable::layerProceduralBrushes`/`layerBrushIndices` and their `activeProceduralBrushes`/`activeBrushIndices` unions) so the app can scope procedural SDF/variant state without rescanning all profiles. It also owns the scene-local forest late-binding drain: `loadScene` takes a loader's still-running `sceneforest::SceneForestBuild`, attaches the finished units to the matching layers on a scene thread, exposes `sceneForestRevision()` as the poll and bumps `sceneForestRevision()` once after the far batch so the host rebuilds the SDF table. `loadScene` logs the loader-side raymarch root budget (`kSceneRootBudget = 32`, `kRendererRootLimit = 32`) so a scene cannot silently exceed it. |
| `GlobalTrees.hpp/.cpp` | App-global procedural biome forest for Main: owns the nine shared tree `Layer`s (ids 3..11), starts its background build lazily when a Main tab adopts it, samples `GradientPerlinSurface` with the same 16 m terrain step/frequency and map sphere as `MainSceneLoader` so trunks sit on the rendered terrain, uses the shared `BiomeTreeCache`, builds near-first and publishes each finished family/generation unit onto its shared layer as it completes (the host's per-frame asset sync and raymarch signature then show it), keeps `publish()` as the final main-thread completion step and stops the octree pools at shutdown. Vulkan-free. |
| `BiomeForestBuilder.hpp/.cpp`, `BiomeForestBuildSettings.hpp`, `BiomeForestAssets.hpp` | Shared forest build used by `GlobalTrees` and the Lisbon/Madeira loaders: places the forest with `treeimpostor::findBiomeForests` (32 m cell scatter inside an OSM mask, grove patches otherwise), takes the cached nine tree models, creates one shared local-space leaf-card set per unit (reused by every tree transform) plus the per-place impostor instances, and stamps the SDF into the target octrees. `memorySafeTreesPerFamily()` caps authored defaults (13,100/family for Lisbon/Madeira, 5,000 for Main and the Open World scene-local forest) by system RAM and the measured 15,000-tree ceiling; an explicit `VULKAN_TREES_PER_FAMILY` bypasses the guard for density measurements. The scene path resets each target to the terrain's root cube and uses the scene's own DEM height function. `BuildSettings::prioritizeView` + `preferredCenter` start the units nearest the view first and `UnitCompleteCallback` reports each finished unit while the far ones still stamp; placement, per-layer instance order, stamp work and the returned assets are unchanged. Each unit log carries the stamp split `sdf <busy> s, foliage <busy> s` (tree SDF apply vs leaf-card builder), added only as benchmark instrumentation. `BuildSettings::forestMask` optionally constrains placement to an OSM woodland mask (Lisbon/Madeira). `SceneForestBuild` is the off-thread wrapper: `launch()` resets the target roots on the calling (content) thread and starts the build; `waitForUnit`/`takeCompleted`/`finish` hand the finished units and the final `Assets` to the owning drain, which is what makes the scene load stop blocking on the far families. |
| `BiomeTreeCache.hpp/.cpp`, `BiomeTreeModel.hpp` | App-owned cache of baked tree models (generated `TreeHandler` + immutable `LayerImpostorAtlas`), keyed by stable `treeGenerationConfig()` hash plus atlas family/tint so species/age/noise/growth/LOD variants cannot collide. `getOrBuild()` returns the nine-model set for a settings configuration; `getOrBuildModel()` shares one immutable model per config with synchronized cancellation-aware builds. Thread-safe lazy build. |
| `PlantCache.hpp/.cpp` | App-owned cache of the eight baked desert plant models (`plantbiome::PlantFamily` × `kPlantGenerations`): generates each plant, bakes its 12×4 impostor atlas with the plant `bakeAtlas` overload and stores it as a `sceneforest::BiomeTreeModel`. Thread-safe lazy build; `VULKAN_PLANT_BAKE_UNITS` bounds the bake workers. |
| `RemoteScene.hpp/.cpp` | `Scene` backed by the chunk-streaming server; downloads the snapshot, replays records through stub nodes and receives live batches on a receiver thread. |
| `SceneLoaderCallback.hpp`, `SceneCameraPose.hpp` | Loader contract (layer octrees/handlers, impostor and foliage bindings, persistent event listener) and the optional framing pose/far plane a loader supplies. |
| `MainSceneLoader.hpp` | Full Main scene: a round heightmap island clipped to a ball, with a flat-topped sea, fire, roads, the shared `TestObjectCatalog`; owns the camera-following `InfiniteTerrainListener`. The biome trees are no longer part of this loader — `GlobalTrees` builds them lazily when a Main tab adopts the shared layers. |
| `OpenWorldTerrainConfig.hpp/.cpp` | Real-world Open World scale constants and the two independent parameter factories shared by the terrain SDF, water slab builder, scene-local forest heightmap and tests: `kTextureCycleMeters = 1.0f` / `kTextureUvScale = 1.0f` make Open World texture coordinates one metre per cycle/period (terrain, water and tree UVs, height displacement and 3D procedural tile coordinates); `terrainParameters()` returns the existing `OpenWorldSurface::Parameters` (8,192 m square map at 16 m tiles, 512 m nominal relief, 4,096 m base wavelength, 160 m ridged mountains, 0 m water, biome flat-field target 0.25 m and the aligned 8,192 m root cube); `fibonacciParameters()` returns the default `FibonacciTerrainParameters` tuned for the same map dimensions/tile/water/flattening settings. |
| `OpenWorldTerrainSettings.hpp/.cpp` | Per-Open-World-tab terrain selection and independent parameter ownership: `algorithm` (`OpenWorldTerrainAlgorithm::ClassicFbm` default or `FibonacciCurves`), `classicFbm` (`OpenWorldSurface::Parameters` initialized from `terrainParameters()`), `fibonacci` (`FibonacciTerrainParameters` initialized from `fibonacciParameters()`), and `sanitize()` which repairs/clamps both blocks without changing valid defaults or cross-writing the two algorithms. |
| `OpenWorldLoader.hpp` | Open World loader supporting both independently selectable terrain algorithms: `setTerrainSettings()` stores a sanitized per-tab snapshot; `loadScene()` constructs either the existing capped-cylinder `OpenWorldSurface` (Classic fBM, default) or `FibonacciTerrainSurface` over the same map box/column step and passes that single `HeightFunction`/`SignedDistanceFunction` object to terrain octree stamping and the scene-local nine-layer forest heightmap; `stampWater()` fills layer 1 with the sea slab (default two-tile inset and 64 m leaves, overridable through the document `water` block; top exactly at the selected config's water level; opaque terrain above the plane occludes water naturally and supplies the shoreline/refracted depth). `sceneDocument()` also drives `terrainBrush`, forest enabled/density and the `.vkscene` terrain configuration supplied by `SceneLoaderFactory`. The slab avoids the shallow Classic fBM ocean (< 16 m deep) collapsing a terrain-difference clip to an empty root on the 16 m lattice. Preserves the 8,192 m real-world square, water plane, root cube, materials and camera; fBM retains biome-gated flat fields and ridged erosion-mimic mountains; Fibonacci uses its Golden Angle/Fibonacci curve network plus shared optional open-field flattening. Constructs the terrain surface before clearing the octrees so invalid snapshot/build failures fail before live layers are mutated. Optional `setTerrainBrushIndex()` stamps with an explicit brush/material index. |
| `LandmarkLayer.hpp` | Header-only `{ Layer::Id id; const char* name; }` record for the five Lisbon landmark layers appended before the scene forest roots. |
| `LisbonLoader.hpp` | Real-world Lisbon scene: a 40 x 50 km UTM 29N crop built at runtime by opening the zipped EU-DEM tiles one by one through GDAL and warping the mosaic in memory, the Tagus/Atlantic water volume, OSM inland-water stamped into the transparent layer, a terrain paint and a scene-local nine-layer biome forest both driven by the OSM woodland mask (terrain: `LisbonBrush`, 32 m OSM cell scatter) and the five per-scene landmark layers (`Cristo Rei`, `Ponte 25 de Abril`, `Castelo de São Jorge`, `Aqueduto das Águas Livres`, `Padrão dos Descobrimentos`); forest and landmark layers use near-SDF/far-impostor hand-off. |
| `LisbonGeoreference.hpp` | UTM crop bounds, landmark coordinates/yaw and bridge bearing shared by the loader and `src/world/`. |
| `MadeiraLoader.hpp` | Madeira archipelago scene: three Copernicus GLO-30 DSM tiles under `assets/osm/heightmaps/madeira/`, opened one by one through GDAL and warped to UTM 28N at 200 m; terrain painted by `MadeiraBrush` from the OSM woodland mask, OSM inland water stamped into the transparent layer, Atlantic water and a scene-local nine-layer biome forest scattered one tree per 32 m cell of the same mapped woods, `docs/handbook/chapters/world/21-vegetation-trees-foliage.tex` covering why the stamp/node/card budgets cap that count. |
| `MadeiraGeoreference.hpp` | UTM 28N centre, 112 x 88 km crop, 200 m grid, elevation range and `utmToWorld`. |
| `DesertLoader.hpp/.cpp` | Procedural desert biome scene: 1.6 km dune heightfield painted with `Sand_007`, nine Fibonacci-disc canyon-rock outcrops (`SimpleBrush(15)`), and eight scene-local plant layers (ids 17..24) for the four Fibonacci-patterned plant families × two generations. The `.vkscene` document overrides `rocks.count` and `plants.enabled`/`plants.perLayer` (defaults nine outcrops and 10 instances per layer; two showcase rings in front of the camera plus a Fibonacci-disc scatter filtered by slope/rock exclusion/min spacing). Each spot stamps one whole-plant capsule union, each layer gets one shared leaf-card template and one baked `LayerImpostor` through `layerImpostors()`/`layerFoliage()`. `VULKAN_NO_PLANTS` and `VULKAN_PLANTS_PER_LAYER` control the population. |
| `TestSceneLoader.hpp`, `TestScene.hpp` | Test-object loader and its document: single-shape mode stamps the selected `TestShape` (the enum itself stays in `src/world/scenes/test/TestShape.hpp`) at the origin, with per-shape camera framing. The default/first shape is `Cube` (128 m box, triplanar mapping, default brush 7) framed from a three-quarter pose showing all three faces for loaded/procedural comparison. The `Text` entry carries `src/core/types/TestTextConfig.hpp` through the loader and uses the font dimensions for framing; `setMaterialBrushes()` forwards the per-role loaded/procedural overrides to the catalogue. |
| `TestShapeMaterials.hpp/.cpp` | Per-role Test-scene material catalogue: `kNoTestMaterialOverride` sentinel (`0x7fffffff`), `TestShapeMaterialRole { label, defaultBrush }`, role counts (0 for video shapes, 2 for Grass/Sand Sphere and Composite Blend, otherwise 1) and default role descriptors (`testShapeMaterialRoleCount()`, `testShapeMaterialRole()`). |
| `TestObjectCatalog.hpp` | Shared catalogue that stamps every test shape (including generated trees) into layer octrees; inherited by the Main and Test loaders, with the Test loader stamping the selected entry. `materialBrushes` / `materialBrush(role, default)` apply per-role loaded or procedural brush overrides to every `SimpleBrush`, tree-handler bark, `SvgBrush`, pattern and SDF material. `TestShape::Text` builds one `text::GlyphDistanceFunction` from `text::FontFace` and stamps it, with a requested-height-based octree tile and the exact glyph AABB. `TestShape::RevolveX` shapes the glyph `X` and revolves its `text::GlyphProfile2D` outline around local Y; the catalogue also stamps the analytic `RevolvedVesica`, `TriangularPrism`, `HexagonalPrism`, `Prism3`..`Prism10` (generic N-sided prisms using `PrismDistanceFunction`), `CappedTorus` and `ChainLink` fields and a twisted cube for `TestShape::Twist`. The three video-sphere and three video-cube entries stamp no geometry: they select dedicated Normal-blended slot 0/1/2 materials and `VideoRenderer`'s analytic-SDF raymarch pass (one triplanar colour repeat per 40 m radius/half extent); the original demo video cube keeps the octree path with a separate Screen-blended material. |
| `MusicSceneLoader.hpp`, `MusicScene.hpp` | Music-reactive scene: the seven horizontal capsules and nine secondary-SDF pattern slots are declared in `assets/scenes/music.vkscene` (`objects` + configuration), with the built-in descriptor/camera fallback in `MusicScene`. |
| `PatternTestLoader.hpp`, `BlendTestLoader.hpp`, `DisplacementTestLoader.hpp` | Focused deterministic test scenes for pattern displacement, smooth blending and true displacement without the full catalogue build. |
| `SdfMaterialTestLoader.hpp` | Dedicated `sdf-materials` test scene (display **SDF Materials**): nine world-space pads declared as `.vkscene` objects (brick wall/floor base 57, repeated pebble ground 49, rock slab/boulder 7, grass/soil 3, snow pad/drifts 9, wet mud/rocky mud/wet pebble 70/48/72, four-quadrant mixed composition, repetition stress wall/slab, chunk/LOD rock pad), 2048 m root cube (1024 m half-extent); document `rootHalfExtent`/`tileSize`/`gridSpacing`/`padCount`/`padCamera` override the framing/geometry defaults. `VULKAN_SDF_MATERIALS_TEST=0..8` or `VULKAN_SDF_MATERIAL_TEST=0..8` frames one pad, `VULKAN_SDF_MATERIAL_SCENE=1`/`VULKAN_GENERATE_SCENE=sdf-materials`. Live SDF displacement is enabled by default for this scene unless `VULKAN_DISPLACEMENT=0`; generation replaces SDF materials with live 3D CSG/shift geometry. |
| `ProceduralTextureLabLoader.hpp` | Dedicated `procedural-texture-lab` viewer loader (display **Procedural Texture Lab**): one viewer object at the origin stamped with the reserved lab brush (`makeLabBrush()`, base 253), curated existing TestShape catalogue shapes plus lab RoundedCube/Plane/Extend/Sphere CPU SDF shapes (the Plane is a 256 m x 8 m x 256 m slab from the shared `LabViewerSettings` constants), optional catalog object scale/Euler rotation, and a framing camera pose that fits the rotated Plane box for the default 16:9, 60-degree vertical FOV with a 0.82 margin. Material/parameter edits are GPU-only; shape/transform edits rebuild in place with `keepCamera=true`. |
| `WallDestructionLoader.hpp` | Dedicated `wall-destruction` scene (display **Wall Destruction**) for the SDF rigid-body destruction film: stamps a 30 x 3 x 30 m procedural brick floor slab (2 m leaf cells, top at y=0, `makeProceduralBrush(57)`) into the opaque octree while leaving the static octree untouched by physics/render-time fracture; three-quarter camera pose at (2.7, 2.15, 6.2), far plane 2000. The brick wall, dense projectile sphere, Voronoi fragments and dust/chips come from `SdfWallDestructionSimulation` via the renderer's dynamic SDF layer. `VULKAN_WALL_DESTRUCTION_SCENE=1` selects it; `SceneLightPresets` supplies `Wall Key`/`Wall Rim` (weather time-of-day may override the live sun). |
| `BrickTextCinematicLoader.hpp` | Dedicated `brick-text-cinematic` scene (display **Brick Text Cinematic**): 512 m alpine lake diorama for the "v0.5.0" brick-sign film. Stamps a grass island with a stone plinth (top y=6.1), sand shoreline spits/beach, shoreline boulders, ten alpine conifers (finely-leafed `Bark_Pine_003` trunks/limbs at 1.0–1.2 m leaves with four exposed limbs and five stacked tapering `Grass_001` crown tiers at 1.6 m leaves, so trees read as real trunks+crowns instead of ground blobs), rock/snow mountain range and foothills, six high snow-albedo cumulus ellipsoid clusters peeking above the mountain shoulders in the upper frame corners, and the transparent water slab (layer 1, top y=0, leaf 16 m); lakebed and mountains use coarser 16 m/8 m leaves so the raymarch table stays compact. Document `sceneConfiguration` overrides `rootHalfExtent`/`tileSize`/`waterTileSize`; the animated sign is emitted by `BrickTextRuntime` through the dynamic SDF layer, not the static octree. |
| `ProceduralBiomeTextLoader.hpp`, `ProceduralBiomeTextLayout.hpp` | Dedicated `procedural-biome-text` scene (display **Procedural Biome Text**): builds the multi-glyph word "procedural" through `text::TextObject`/`TextDistanceFunction` (Rajdhani SemiBold, 42 x 9.5 x 2 m, 0.5 m leaves on a ±64 m root) stamped with the reserved Lab brush, over a stone ground slab extended toward the camera (50 m half-width, z −38..50 so the foreground below the plinth is real ground) plus four natural rock outcrops. `ProceduralBiomeTextLayout.hpp` holds the shared constants (`kText`, `kWordWidth/Height/Depth`, `kGroundTopY`, `kWordCenterY/Z`, `kRootHalfExtent`, `kTileSize`, `kLabObjectScale`, `kLabMappingScale`, `kLabObjectRotationDeg`, `kLabEntryScale`, `kLabFlowTimeScale`, `kBiomeCount`) so the loader and `ProceduralBiomeTextRuntime` map the word width onto the Lab's normalized `[0,1]` biome bands; time-varying 8-biome composition/flow is applied by the app runtime. |
| `SceneInitialEnvironmentApplicator.hpp/.cpp` | Generic `.vkscene`/`.vkanim` `initialEnvironment` applicator: applies the authored weather preset/season/time first, then overlays sky, clouds (coverage, density/time scale, wind response, exposure, shadow strength, tint, `raymarchSteps`/`lightSteps`), atmosphere/fog, wind, sun, directional-light-by-id and snow blocks. Used by `MyApp::applyAuthoredSceneEnvironment()` for live scene tabs and by `AnimationAppSceneHost` for animation recipes. |
| `SurfaceEffectsLabLoader.hpp` | Dedicated `surface-effects-lab` scene (display **Surface Effects Lab**): stamps a static floor slab plus 30 comparison objects (5 columns metal/stone/granite/concrete/wood × 6 rows A original, B appearance, C multi-layer, D additional PBR material + Graph overlay, E geometric SDF, F secondary-ray showcase) and two flat comparison boards with dedicated material slots 254..286 reserved by `SceneMaterialTable` (`kSurfaceEffectLabMaterialBase = 254`, count 33). `configureLabMaterials()` copies the existing source layers through the brush map and disables legacy tessellation/displacement; `configureStacks()` applies built-in presets, MaterialLayer/Graph/Graph-mask examples and geometric stacks (26 active stacks, 64 layers, 7 geometry layers before overrides); `VULKAN_SURFACE_EFFECTS_LAB=1`/`VULKAN_SURFACE_EFFECT_SCENE`, `VULKAN_GENERATE_SCENE=surface-effects-lab`, and `VULKAN_SURFACE_EFFECT_DISABLE=1` (empty control) select/control it. `SceneLightPresets` supplies a neutral key/fill/rim rig. |
| `RealismTestLoader.hpp` | Dedicated `realism` visual-realism scene (display **Realism Test**): 1024 m root cube with a low basin bed, tilted beach and real water layer (`octrees[1]`, top y=0) for shoreline foam/depth tests; wet mud and wet shoreline rocks; stacked layered rock formation and boulders; soil/gravel/grass pad with embedded pebbles and surface roots; flat/tilted snow plus bare tilted rock; imperfect brick wall + plinth; distant pillars for haze/cloud shadows. The `.vkscene` `objects` drive shapes/materials/layers (including tapered capsule `radiusA`/`radiusB`) and `sceneConfiguration.views` supplies the named camera poses; loaded material brushes are the default and `VULKAN_REALISM_PROCEDURAL=1` selects the procedural MSB counterparts. `VULKAN_REALISM_TEST=1`/`VULKAN_GENERATE_SCENE=realism` selects the scene and `VULKAN_REALISM_VIEW=0..3` selects overview/shoreline/wall/snow-wet cameras. |
| `LightingTestLoader.hpp` | Dedicated ray-marched lighting scene driven by the object list in `assets/scenes/lighting-test.vkscene`: ground slab plus sphere, boxes, capsule, cylinder and torus, with per-object brush/tile/transform; lights come from the same document (one directional key and five coloured point lights) and all runtime control is the normal Light widget. |
| `InfiniteTerrainListener.hpp/.cpp` | Extends the Main height field around the camera: one smooth heightmap volume per update after an occupancy probe (coverage radius horizontally, map-ball radius vertically), using the initial map sphere for the probe height and plane, deferred until after submission. |
| `InlandWaterStamp.hpp/.cpp` | Stamps OSM lake/reservoir polygons and river/stream/canal ribbons into a scene's TRANSPARENT octree as water SDFs applied on 8 m stamp tiles with `SimpleBrush(1)`. Lakes fill to their highest shore sample; rivers are road-SDF ribbons over a 10 m resampled centreline, each section filled to the highest terrain across the ribbon (45°-clamped slope times half width) plus a ±30 m longitudinal max window, and stamped as a 16 m deep prism (top at the water level) so the march's distance LOD cannot sample over them. The opaque layer is not carved: subtracting the footprint makes the SDF raymarch drop the refined region. Lakes get a 28 m radius boost (4 m base + 24 m extra; override with `VULKAN_OSM_WATER_RADIUS`); rivers are stamped 48 m wide (a wider OSM `width` tag wins). |
| `DynamicMaterialsLoader.hpp` | Dynamic Materials scene loader (`dynamic-materials`, display **Dynamic Materials**): thin `OpenWorldLoader` subclass whose constructor seeds `terrainBrushIndex = makeProceduralBrush(LAND_BRUSH_INDEX)` (MSB | 255, base 255) and `defaultTerrainSettings()` (Classic fBM); reuses the Open World terrain/water/octree/camera and scene-local forest configuration with procedural LandBrush classification. `SceneLoaderFactory` applies the document's `terrainConfiguration` and `terrainBrush` (including Fibonacci or an explicit brush) over those defaults; only the live terrain panel remains Open World-only. |
| `SceneMaterialTable.hpp/.cpp`, `SceneTextureTriple.hpp`, `SceneMixerDesc.hpp` | Built-in 113 texture triples, 33 terrain-mix brush slots (the old generated mixer layers are now evaluated by `SceneMaterialGroups`), stable `kSceneLayerBark*` and ground-cover indices (the Forest Floor group members 67/68/69 that the OSM woodland brushes paint) and the default `MaterialProperties` table shared with the headless paths. Organic/natural source families (Ground, Grass, Rock, Sand, Mud, Gravel, Wood, Bark, Organic) and all terrain-mix layers default to per-material SDF Surface-Following; man-made families default to Triplanar. |
| `SceneMaterialGroups.hpp/.cpp` | Builds the built-in `MaterialMixLibrary` for the terrain palette: 15 Material Groups (Grass, Rock, Soil, Sand, Mud, Forest Floor, Moss, Gravel, Wet Gravel, Wet Rock, Leaves, Snow, Paving, Canyon Rock, Ground Grass) with up to four variations each (32 unique variation material indices, all fitting the generator's 41-layer procedural cache), one group mixer and an aggregate `{grass, bush, ground, tree}` vegetation-density vector plus a tint/canopy vector. It also registers the 33 Terrain Group Mixers on the legacy mixer slots (plus four reusable extra definitions: Grass + Soil, Soil + Mud, Rock + Soil, Grass + Forest Floor), so brush indices and LandBrush assignments do not change; those 33 legacy mixer texture layers are also reused as procedural cache storage. |
| `SceneVegetationRules.hpp/.cpp` | Authored material-to-vegetation rules for the built-in groups: a `VegetationRule` list per group id (Grass, Ground Grass, Forest Floor, Leaves, Soil, Rock, Moss, Sand, Mud, Gravel), forest configurations for the five tree-bearing groups (Forest Floor uses the dense archetype with the densest understory rules, because the OSM woodland brushes paint that group) and the four editable archetypes (`sparse`/`medium`/`dense`/`very dense`) returned by `sceneForestConfigurations()`. |
| `SceneManager.hpp/.cpp` | Tab list, deferred switch/close/new/load requests, background content build, content state/error and the main-thread `poll()`. `requestTestShape` snapshots tree inputs, single-glyph text inputs and the two-slot per-role material brushes; `setActiveTestTextConfig` keeps non-active edits on the tab; `setActiveOpenWorldTerrain` stores the per-Open-World-tab algorithm/parameters (ignored for other types), new Open World tabs initialize the tab snapshot from the `.vkscene` `terrainConfiguration` (`OpenWorldTerrainSettings::readConfiguration`), and `startLoad` uses the tab's snapshot for `kOpenWorldType` so menu/programmatic regeneration cannot reset user edits. The host boundary lives in `SceneHost.hpp`, the per-build snapshot in `LoadContext.hpp`. |
| `SceneHost.hpp` | Application-side hooks implemented by `MyApp`: quiesce/rebuild GPU state, fill load options, snapshot layer handlers and switch tabs. |
| `LoadContext.hpp` | Per-build snapshot of layer handlers, material slots and settings handed to the content build thread. |
| `SceneTab.hpp/.cpp` | One scene document: owned `World`, persisted `Camera`, type id, selected `TestShape`, tree parameters, single-glyph text inputs, per-role `testMaterialBrushes` (`{kNoTestMaterialOverride, kNoTestMaterialOverride}` default), per-tab `OpenWorldTerrainSettings` (`openWorldTerrain()`/`setOpenWorldTerrain()`), `.vkscene` document (`document()`/`setDocument()`), source path, ready flag and the loader kept alive for persistent listeners. Each tab owns an independent terrain algorithm/parameter snapshot for its lifetime. |
| `VisibilityTestLoader.hpp` | Deterministic validation scene for the ray visibility/opacity system (`VULKAN_VISIBILITY_TEST=1` or `visibility-test.vkscene`): objects/root/tile size come from the document (or built-in fallback), alpha plates paint with the `alphaMaterial` override or the conditional VisibilityTest triple. `optionalWater: true` or `VULKAN_VISIBILITY_TEST_WATER=1` adds a horizontal water-root slab behind the plates and the document `waterCamera`/fallback looks down through them, exercising the compact transparent-solid → water continuation. The alpha triple is appended by `SceneMaterialTable` when `VULKAN_VISIBILITY_TEST` is set or startup `VULKAN_SCENE` points at a `.vkscene` with `sceneType: "visibility-test"`; late runtime loads fall back to opaque material 7 with a warning. |
| `SceneType.hpp` | Built-in type ids (`empty`, `main`, `open-world`, `dynamic-materials`, `lisbon`, `madeira`, `desert`, `test`, `music`, `pattern-test`, `blend-test`, `displacement-test`, `visibility-test`, `lighting-test`, `sdf-materials`, `realism`, `procedural-texture-lab`, `surface-effects-lab`, `wall-destruction`, `brick-text-cinematic`, `procedural-biome-text`, `football-stadium`), factory/presentation metadata (`testShapePicker`, `musicReactive`, `editable`, `globalForest`, `sceneForest`, `category`) plus the authoritative `document` shared pointer. |
| `LoadOptions.hpp` | Loader parameters resolved on the main thread (selected test shape, material slots, per-role `testMaterialBrushes`, settings pointer, tree and text-glyph inputs, foliage snapshot, shared tree/plant caches, `openWorldTerrain` value snapshot, keep-camera flag and the shared `.vkscene` `document`). Copied by value across the build-thread boundary. |
| `SceneTypeRegistry.hpp/.cpp` | Registry of scene types; `builtins()` loads `assets/scenes/*.vkscene` through `SceneDocumentLibrary` and derives each `SceneType` (id, display name, category, flags, camera and builder factory) from its document. |
| `SceneMaterialController.hpp/.cpp` | Owns the fourteen secondary-SDF pattern material slots: authored catalogue defaults vs MusicScene axis/displacement setup (first nine slots), plus per-frame music modulation from `MusicAudioFrame`. |
| `MusicAudioFrame.hpp` | Compact per-frame music analysis (amplitude, bass/mid/high, beat, playing) consumed by the material layer. |
| `SceneDebugOverlayController.hpp/.cpp` | Keeps SDF-cube and mesh bounding-box debug overlays in sync with their settings; toggling on performs the one-shot chunk collection. |
| `SceneWindowLayout.hpp` | Header-only binary split-tree layout for tiled scene panes: open/close/focus/maximize, flattened pane rectangles and draggable splitter handles. |

## Notes

- `VULKAN_NO_INLAND_WATER=1` is a headless load-time escape hatch accepted by
  `LisbonLoader`/`MadeiraLoader`: it skips only the CPU-heavy OSM inland-water
  body stamping (several minutes on the reference host) while preserving the
  default scene for normal runs; controlled A/B benchmark matrices apply it
  identically to every configuration.
- `SceneLoaderCallback` is the loader contract: `SceneManager` looks a type up
  in its `SceneTypeRegistry`, the type's factory creates a loader, and the
  loader populates the tab's layer octrees and supplies optional impostor
  assets, foliage assets, a camera pose and a persistent event listener. If the
  document carries `sceneConfiguration.program`, `SceneLoaderFactory::create()`
  returns a generic `SceneProgramScene` before per-scene dispatch (this is how
  `football-stadium` executes with no dedicated C++ loader). The built-in scene
  definitions, presentation metadata, cameras, authored lights and extra layer
  declarations come from `assets/scenes/*.vkscene`; C++ loaders read their
  builder configuration/objects from `SceneLoaderCallback::sceneDocument()`.
  The application supplies GPU wiring through the `SceneHost` interface, so the
  documents and managers here stay CPU-only.
- Landmark geometry lives in [`src/world/`](../models/README.md)
  (`models/statues`, `models/buildings`, `models/infrastructure`); Lisbon
  appends five named per-scene Solid layers, `Cristo Rei`,
  `Ponte 25 de Abril`, `Castelo de São Jorge`, `Aqueduto das Águas Livres`
  and `Padrão dos Descobrimentos`, in `MyApp::prepareContentLoad` before the
  build. The loader receives their positional ids/names through
  `SceneLoaderCallback::setSceneLayers`, stamps them with no-op chunk
  collectors and returns near/far impostor bindings with
  the two independent gates; the raymarch table renders the real SDF and
  `TreeImpostorRenderer` the billboard.
- `GlobalTrees` is app-owned, not tab-owned: `MyApp` constructs it once, injects
  the same `Layer` objects into every terrain `LocalScene` that sets
  `SceneType::globalForest` (Main and an unknown/loaded file)
  through `SceneHost::tabCreated`/`installGlobalLayers`, and publishes the
  finished assets from `postSubmit`. Its build starts lazily on the first tab
  that adopts it, so Lisbon/Madeira/Test/Open World tabs do not pay for the
  shared Main forest; Open World and Dynamic Materials build scene-local
  forests from their selected real-world terrain heightmap (Classic fBM
  `OpenWorldSurface` or Fibonacci `FibonacciTerrainSurface` for Open World;
  Classic fBM for Dynamic Materials).
  `Scene::globalLayerCount/globalLayerAt` expose that subset to the Layers
  widget. Global layers are marked `Layer::isGlobal()` and are skipped by
  per-scene reset, save and shutdown.
- The forest builder is view-ordered and can publish per unit. `GlobalTrees`
  enables `BuildSettings::prioritizeView` from the Main framing point `(0,0,0)`
  (the app-global forest has no loader camera), Lisbon/Madeira/Open World from
  their `cameraPose().position`; the unit whose nearest trunk is closest starts
  first. At most `VULKAN_TREE_STAMP_UNITS` workers stay alive and
  `build()` reports each finished unit through `sceneforest::UnitCompleteCallback`
  on its own thread, so no per-unit callback runs concurrently. `GlobalTrees`
  uses that callback to attach impostor/leaf-card assets and enable the shared
  layer unit by unit. The active scene's existing per-frame
  `refreshTreeImpostorAssets()` / `refreshTreeFoliageAssets()` and the
  `impostor` bit in `raymarchLayerSignature()` see the new assets without any
  `MyApp` change, so the real SDF, cards and billboards of the near family
  appear while the far units still stamp. An attach can cost one raymarch
  revision and one leaf-card buffer rebuild, but the host debounces to one build
  in flight, so units that finish in the same stamp wave (the default six slots)
  coalesce into a single revision and time-to-first-forest is bought with a
  couple of revisions rather than one per family. The final `publish()`
  re-attaches every unit idempotently (same `LayerImpostor` pointer, so the GPU
  impostor renderer skips the upload), and the finished state is unchanged.
  `VULKAN_TREE_NO_PROGRESSIVE_PUBLISH` keeps the near-first order but restores
  the single post-completion publish, which is the switch for captures that
  compare frames across runs (`scripts/test_trees.sh` determinism).
  Lisbon/Madeira use the same ordering and the same per-unit reporting, but
  `sceneforest::build` no longer runs on the content thread: the loader calls
  `sceneforest::SceneForestBuild::launch` and returns, then
  `LocalScene::loadScene` takes the job through
  `sceneforest::SceneForestLateBinding` and drains it on a scene-owned thread.
  The drain attaches the first finished (nearest) unit's cards/impostors as
  soon as it lands and batches the remaining units when the build ends. The SDF
  table revision is deliberately coalesced to that batch (`sceneForestRevision()`
  bumps once): rebuilding while the nine stamp workers still run caused a
  measured 500 ms frame class, while the near family's cards and billboards are
  visible without the table. Units are resolved by octree identity, so a layer
  removed or a bundle reloaded after `loadScene()` drops the unit instead of
  attaching it to a foreign octree; the final `Assets` snapshot is reconciled
  idempotently, which makes the settled state identical to the synchronous path.
  `loadScene` therefore returns before the far families finish: `SceneManager`
  marks the tab ready and the first table revision is built from the terrain
  and landmarks. `LocalScene::sceneForestRevision()` reports when the far forest batch has
  attached, so the host knows a settled forest is ready for table rebuilds and
  the agent's content gate;  `VULKAN_TREE_SYNC_FOREST` restores the historical blocking build for a
  load-time A/B.
  `VULKAN_TREE_NO_VIEW_ORDER` disables just the ordering (same content,
  canonical order) for an A/B; `VULKAN_NO_TREES` remains the exact no-forest
  path.
- Lisbon, Madeira, Open World and Dynamic Materials set
  `SceneType::sceneForest`: `MyApp` adds their nine scene-local tree layers
  (ids 3..11) before the content build, and the loader starts a
  `sceneforest::SceneForestBuild` on its own height function (the shared DEM
  raster + OSM mask for Lisbon/Madeira, the shared real-world
  selected Open World terrain surface (`OpenWorldSurface` Classic fBM or
  `FibonacciTerrainSurface` Fibonacci Curves) heightmap and aligned 8,192 m
  root cube for Open World/Dynamic Materials; the job owns all inputs, never a
  loader local). The
  global forest stays off for those types. Test/Music/pattern types set both
  flags false, so a TestScene capture stays at 2 roots / ~900 nodes instead of
  11 roots / ~220k nodes and cannot trip the GPU watchdog.
  `BiomeTreeCache` generates and bakes the nine models once (default four
  `VULKAN_TREE_BAKE_UNITS`); every later scene forest only creates instance
  lists and stamps them (default six `VULKAN_TREE_STAMP_UNITS`), so a scene
  switch no longer pays the 9--12 s generation/atlas bake again. The cached
  `LayerImpostorAtlas` data is shared by Main, Lisbon and Madeira; each layer
  keeps only its own `LayerImpostorInstance` list and `LayerFoliage` cards.
  Lisbon and Madeira point `BuildSettings::forestMask` at the 100 m
  `ForestMask` built from their `assets/osm/forest/<scene>_forest.geojson`, so the
  forest follows the mapped woodland instead of the grass-material bands; the
  mask replaces the grass gate with a land/slope gate, and the mapped woodland
  is covered by a 32 m cell scatter whose three family passes split the cells by
  hash (authored defaults: Lisbon and Madeira 13,100 trees per family, 39,300
  total, clamped by `memorySafeTreesPerFamily()` to a host-memory-safe budget
  before the build starts). The forest's SDF
  stamp and node budget, not the placement, bound that budget; see
  `docs/handbook/chapters/world/21-vegetation-trees-foliage.tex`.
  The forest layers are appended after the Lisbon landmarks, so their roots
  form the trailing raymarch tail: `MyApp::updateTreeRealLayer` hides a root
  outside its hand-off, trims the trailing hidden root count and removes
  the matching leaf-card tail. At the default cameras Lisbon visits 6 of 16
  roots and Madeira 2 of 11, with the billboards covering the gap up to the
  1.10/1.30 hand-off hysteresis. `docs/specs/madeira.md` and
  `docs/specs/lisbon.md` publish the current node counts; Lisbon's scene has 16 roots
  of the 32-root table.
- The Desert biome does not use the tree-forest machinery: `MyApp` creates its
  eight scene-local plant layers (ids 17..24, names from `plantbiome::layerName`)
  before the load, `DesertLoader` fills them from the shared `PlantCache`
  models and returns one baked `LayerImpostor`/`LayerFoliage` binding per layer,
  and `VegetationSampler` skips those plant roots alongside the tree roots.
  Saved bundles that keep the plant layer names restore the reserved plant ids
  in `LocalScene::load`; regenerating a tab as another scene type removes the
  stale plant layers. See [`docs/specs/plants.md`](../docs/specs/plants.md).
- The scene-local forest drain is bounded by the scene's own lifetime.
  `LocalScene` stops it before anything that would invalidate the stamps:
  `loadScene` (a second load must not inherit a build), `load` (bundle layers
  replace the targets), `resetAllLayers` (it resets the octrees the worker
  writes), `stopPools` and the destructor. Stopping cancels the builder (it
  checks the flag between instances and between units) and joins both the
  drain and the builder, so nothing references a `Layer` or an `Octree` after
  the scene drops it. Removed layers are retired rather than destroyed, so the
  worker's target octrees stay alive even if the user deletes a forest layer
  mid-build; the drain then drops that unit by octree identity.
- The loader-side raymarch root budget is checked at the end of
  `LocalScene::loadScene`: it counts the layers the table pass would accept
  (`Solid`/`Water`, octree present, enabled or impostor-backed) and prints
  `[LocalScene] raymarch root budget: N/32`. Above
  `LocalScene::kSceneRootBudget` (32) or `kRendererRootLimit` (32, mirror of
  `OctreeRaymarchRenderer::SHADER_MAX_ROOTS` / shader `RM_MAX_ROOTS`) it is an
  error; at 80% or more it warns that there is no headroom for another root
  layer. The check runs before the tab is marked ready, and the late forest
  units only set impostors on already-counted layers, so a new landmark cannot
  grow the root count invisibly.
- Every `Scene` owns its own lighting and weather document. `Scene::lights()`
  and `Scene::environment()` return the tab's `LightCollection` and
  `SceneEnvironment`; `SceneManager` applies the tab document's lights when a
  tab is created, changes type or loads a `.vkscene`, while an in-place
  same-type regenerate keeps edited lights.
  `MyApp` mirrors the live sky/cloud/atmosphere/water/wind blocks into the
  outgoing scene and restores the incoming one on a tab switch, then rebinds the
  scene's own `weather::WeatherSystem` and the Light widget. Inactive tabs keep
  their independent light and weather configuration; no collection or weather
  system is shared between tabs.
- `.scene` V6 bundles store the scene-owned light collection, the complete
  scene weather document (sky/cloud/atmosphere/water/wind plus the scene's
  WeatherSystem state) after the layer list and before the raw `Settings` blob.
  V6 appends `ProceduralSdfSettings` after the Settings prefix (V1–V5 Settings tails remain readable); V9 appends the climate profile/simulation fields in environment format 9 / WeatherSystem format 6 (older environment versions 1–8 load with Mediterranean/24-minute defaults); V4 bundles store lights only; V3 bundles no longer store the nine tree layers;
  V2 bundles that do are still readable (their positions 3..11 are consumed and
  discarded because the forest is rebuilt at startup). V1-V3 light-less bundles
  receive the scene-type preset (or the neutral default for a loaded file) and
  remain readable. The lights and weather always belong to the loaded scene;
  saving one tab cannot overwrite another tab's configuration.
- `SceneTab` keeps its `SceneLoaderCallback` alive so a loader-owned event
  listener (for example the Main scene's infinite terrain) outlives the content
  build.
- `MainSceneLoader::loadScene` prints one `[load] <phase> <ms>` line per phase
  (`terrain`, `props`, `objects`, `water`, `fire+road`, `triangle strips`,
  `paint boxes`) plus `[load] loader total <ms>`. `GlobalTrees` runs on its own
  setup thread and prints `[load] global trees placement|bake|stamp|total
  <ms>`, one `[GlobalTrees] <layer> published at <ms> ms after build start` line
  per near-first unit and `[load] global trees published <ms>` when the main
  thread attaches the shared assets (its build prints
  `[GlobalTrees] near-first stamp order from ...` once). Lisbon/Madeira print
  `[<Name>Forest] scene forest build started`, one `[<Name>Forest] <layer>
  completed at <ms> ms` per finished unit and `[<Name>Forest] scene forest
  build finished|cancelled at <ms> ms`; the scene drain prints `[LocalScene]
  <Name>Forest unit <slot> ('<layer>') attached at <ms> ms` and `[LocalScene]
  scene forest late binding complete`, and `loadScene` reports whether the
  scene forest is still draining plus the raymarch root budget. `MyApp` adds
  `[load] impostor upload <ms>` for the synchronous GPU mirror that runs on the
  render thread before the first drawable frame. These lines are the attribution
  source for the loader budget
  in
  [docs/handbook/chapters/quality/25-performance-method-and-measurements.tex](../docs/handbook/chapters/quality/25-performance-method-and-measurements.tex).
- `SceneManager::stopPools()` is terminal because thread pools cannot restart;
  it is only for shutdown or the device-lost path.
- `SceneManager`, `SceneTab`, `SceneTypeRegistry`, `SceneMaterialController` and
  `SceneDebugOverlayController` are app-only: the Makefile's `SERVER_OBJS`
  filter excludes their `.o` files from `bin/server`. `Scene`, `LocalScene`,
  `RemoteScene` and `SceneMaterialTable` are Vulkan-free and are shared with
  the headless server and the offline Blender exporter.
- `SceneMaterialTable` must match the texture-array layer order; the CPU
  `GrassPlacement`/`LandBrush` shader twins and the layer/impostor assets remain
  in [src/core/io/README.md](../utils/README.md).
- The tiled workspace and its per-pane rendering are described in
  [docs/specs/scene-windows.md](../docs/specs/scene-windows.md).
- `wall-destruction` is registered in `SceneTypeRegistry::builtins()` with `WallDestructionLoader`, the `Wall Key`/`Wall Rim` light preset and `globalForest=false`/`sceneForest=false`; `WallDestructionLoader::loadScene` resets only layer 0 and stamps the procedural brick floor. `VULKAN_WALL_DESTRUCTION_SCENE=1` selects it at startup; the Animation Studio `wall_destruction` autotest requests the same registered type through `SceneManager`.
- `brick-text-cinematic` and `procedural-biome-text` are registered from their `.vkscene` documents with their header-only loaders and `globalForest=false`/`sceneForest=false` (the brick scene is editable; the biome text scene is a fixed cinematic hero). Both document cameras/lights feed `SceneLightPresets`; the Animation Studio `brick_text` and `procedural_biomes` autotests request these registered types through `SceneManager` and drive their time-evolving content via `MyApp::syncCinematicSceneRuntime()` (`BrickTextRuntime` dynamic brick/mortar SDF bodies and `ProceduralBiomeTextRuntime` Lab composition/flow state), with bladed grass billboard scale temporarily reduced to diorama scale for the active cinematic scene.
- Dynamic Materials is registered in `SceneTypeRegistry::builtins()` with display name **Dynamic Materials**; `DynamicMaterialsLoader` constructs with `terrainBrushIndex = makeProceduralBrush(LAND_BRUSH_INDEX)` (MSB set, base 255), reusing `OpenWorldLoader`'s entire real-world terrain/water/octree/camera and scene-local forest configuration. The constructor seeds Classic fBM (`defaultTerrainSettings()`) and `SceneLoaderFactory` applies the `.vkscene` `terrainConfiguration`/`terrainBrush` overrides, while the live terrain panel stays Open World-only; it shares the Open World sun preset. `OpenWorldLoader` accepts valid negative procedural brushes and stamps `SimpleBrush(MSB | 255)`; GPU `LandBrush` classification preserves the MSB on every classified material, and the generator resolves every Material Group variation through its cache (33 reused mixer layers + 8 reserve layers). `MyApp::prepareLoadOptions()` calls `ensureAllGroupMaterials(true)` before the build; loaded textures stay available at MSB-clear indices. See [`docs/specs/procedural_materials.md`](../docs/specs/procedural_materials.md).
- Open World terrain selection is per tab and scene-local: `OpenWorldTerrainSettings` holds one algorithm (`ClassicFbm` default or `FibonacciCurves`) plus two independent sanitized parameter blocks; `SceneTab` owns the value, `LoadOptions` carries a copy to the build thread, `SceneManager::setActiveOpenWorldTerrain` updates only `kOpenWorldType` tabs, and `OpenWorldLoader` selects `OpenWorldSurface` or `FibonacciTerrainSurface` before resetting layers. The **Open World Terrain** widget is available only while the active scene type is `open-world`; its apply snapshots the draft on the main thread, keeps the camera, and queues the existing deferred `requestGenerate` path. The built-in Dynamic Materials document uses Classic fBM; its `.vkscene` `terrainConfiguration`/`terrainBrush` can override the constructor defaults, but the live terrain panel remains Open World-only.
- Test scene materials use `TestShapeMaterials.hpp/.cpp`: video shapes expose no role, most shapes one and Grass/Sand Sphere plus Composite Blend two roles, each defaulting to a loaded brush unless overridden via `LoadOptions::testMaterialBrushes`. `SceneManager::requestTestShape` snapshots the two-slot brush array into the tab and options; `MyApp::prepareLoadOptions()` warms procedural picks and rewrites the shared Grass/Sand `TextureMaterialMixer` entries with per-entry MSB so a multi-material shape can blend loaded and procedural variants. `TestSceneWidget` lists loaded/procedural pairs sorted by base `brushIndex` (MSB ignored) with **Reset Material Picks**; headless runs use `VULKAN_TEST_MATERIAL_BASE`/`_PROC` and `VULKAN_TEST_MATERIAL2_BASE`/`_PROC`.
- Hierarchical material mixing and material-driven vegetation are built once in
  `MyApp::setupTexturesFinish`: `buildSceneMaterialMixLibrary` fills the
  `MaterialMixLibrary` uploaded through `MaterialMixManager`,
  `buildSceneVegetationRules` fills the app-owned `VegetationDistribution`, and
  `MaterialVegetationContext` binds that distribution to the CPU
  `MaterialMixEvaluator` (same two-level masks as the terrain shader). Brush
  indices stay stable: a plain terrain material keeps its own assignment as its
  group's pinned variation, and the 33 mixer slots resolve to Terrain Group
  Mixers instead of pre-generated textures. `GlobalTrees::setVegetationContext`
  forwards the context into `sceneforest::BuildSettings::vegetation` and then
  `treeimpostor::findBiomeForests`; `VULKAN_MATERIAL_MIX=0` collapses both
  mixing levels to the assigned material for the legacy A/B. The library and
  rule types live in [src/geometry/materials/](../materials/README.md) and
  [src/world/vegetation/](../vegetation/README.md); the design note is
  [docs/specs/material_mixing.md](../docs/specs/material_mixing.md).

## Football stadium scene notes

- `football-stadium` is declared by `assets/scenes/football-stadium.vkscene` and registered through `SceneTypeRegistry::builtins()` / `SceneLoaderFactory`; `globalForest=false`, `sceneForest=false`, `musicReactive=false`. It has no dedicated C++ loader or C++ composite brush catalog: the document's `sceneConfiguration.program` is executed by `SceneProgramScene` (routed generically when `configObject("program")` exists) and supplies all geometry, brushes, functions/math, hash parity and the impostor definition. The program contains 1,596 stamps (696 `Opaque`, 900 `Seats` repeat rows), 27 functions, 31 materials, 8 brush graphs (`stadium-seat`, `goal-frame`, `scoreboard`, `roof-support`, `advertising-board`, `handrail`, `floodlight`, `bench`) and 36 constants; the JSON is pretty-printed but compact because it uses functions, loops and repetition rather than enumerated object lists. `sceneConfiguration` also retains descriptive `pitch`/`stadium`/`seatLayout`/`compositeBrushes`/`proceduralMaterials`/`deterministicSeed`/`features` metadata. Its only dynamic layer is the named `Seats` layer (id 25, solid, role `seating`, positional index 3).
- `SceneInitialEnvironmentApplicator` applies the document's spring-day `initialEnvironment` (Partly Cloudy afternoon, sky gradient, three-tier soft clouds with 24 raymarch steps / 5 light steps, light atmosphere/wind, authored sun and lights, snow explicitly disabled) in weather-first then explicit-block order; `MyApp::applyAuthoredSceneEnvironment()` captures that as the tab's independent `SceneEnvironment`.
- The program's root cube is min `(-190,-160,-190)` with size 380 m so the below-ground foundation slabs fit without root expansion. Only the opaque layer and `Seats` root carry geometry; all other declared layers are reset/cleared before stamping.
- The generic CPU baker `bakeSdfModelImpostorAtlas` produces one shared 12x4 seat atlas (16 MiB premultiplied colour+mips + 3 MiB normal/AO, `atlasBytes=19922944`) reused by all 6,620 real SDF seat placements and 6,620 impostor instances; the program's impostor definition authors `handoffDistance: 15`, so `LayerImpostor::impostorDistance = 15 m` (near hand-off). The existing `TreeImpostorRenderer` and layer Render/Impostor gates are unchanged.
- The stadium uses the live procedural material cache by default (`proceduralMaterials=true`); `SceneProgram::proceduralMaterialBases()` lists 14 source bases `{3,6,12,13,16,19,29,41,57,63,64,93,94,99}` and `MyApp::prepareLoadOptions()` warms them generically for any program document before the content build. `VULKAN_SCENE_LOADED_MATERIALS` forces every program material to its loaded brush base for A/B diagnosis.
- `MyApp` applies the program's `graphicsPolicy` generically after the headless preset for any program document: for Football Stadium it disables droplets, wind particles, wind-raymarch debug, generic grass/vegetation (`vegetation=false`, `grassMode="none"`), true displacement and legacy tessellation (the tessellation disable fixed the Maximum concrete 32 m height-map displacement sky-hole artifact), while Maximum shadows/reflections/refractions/GI/clouds and live procedural shading stay on. Explicit env gates win: `VULKAN_DROPLETS`/`VULKAN_NO_DROPLETS`, `VULKAN_WIND_RAYMARCH`, `VULKAN_DISPLACEMENT`, `VULKAN_TESSELLATION`, `VULKAN_GRASS`/`VULKAN_NO_VEG`. `AnimationStudioController::applyRenderSettingsOverrides()` always clears `windRaymarchEnabled` for offline renders, and the flyby project clears its `overlayLayers` (no default branding overlay cloud) while authored sky/atmosphere/clouds remain.
- `scripts/test_football_stadium_sdf.sh` (168 checks, 0 failures) covers the stadium SDF fields, the eight brush definitions parsed out of `sceneConfiguration.program.brushes` via `BrushEntryJson` and the generic impostor baker; `scripts/test_scene_program.sh` (176 checks, 0 failures) covers the expression core and program runner; `scripts/test_football_stadium_scene.sh` (50 checks, 0 failures) covers the document/program contract, `SceneProgramScene` octree population/budget, 6,620 seats/atlas/binding at 15 m and deterministic regeneration; `scripts/test_scene_documents.sh` reports 299 checks. `VULKAN_ANIMATION_AUTOTEST=football_stadium` renders the 4 s flyby; `VULKAN_ANIMATION_PREVIEW_FRAME=<n>` renders a single PNG frame.


## Weather profile references

`SceneDocument` stores `weatherProfile` (external `.vkweather` path/profile ID,
enabled, autoAdvance) and `weatherSimulation` (scene day duration default 24
min, independent simulation speed, seed, optional start date/time). Built-in
and legacy scenes default to `../weather/mediterranean.vkweather` /
`mediterranean`. `SceneEnvironment` owns the per-scene `WeatherSystem` (climate
profile copy, simulation clock, events, day duration) and persists through
binary bundle V9/environment format 9 (nested WeatherSystem format 6);
`LocalScene` reads V1--V9 bundles, migrating legacy environments with
Mediterranean/24-minute defaults and preserved stored environment blocks.
