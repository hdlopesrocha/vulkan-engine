# `src/world/scenes/` API

All scene code: the Vulkan-free `Scene` documents and their loaders, the `SceneHost` boundary, procedural scene type registration, pattern-material ownership, debug overlays and the tiled window layout.


## `.vkscene` scene document format (`document/`)

The `.vkscene` v1 document is the scene counterpart of `.vkanim`: a deterministic, validated recipe. The built-in library lives in `assets/scenes/*.vkscene` and is loaded by `SceneDocumentLibrary`. It never stores octree/topology/SDF-array/GPU/cache state. Full format contract: [docs/specs/scene-document.md](../../docs/specs/scene-document.md).

### `SceneDocument` (`document/SceneDocument.hpp`)

- Constants: `kFormatVersion = 1`, `kFormatIdentifier = "vulkan-scene"`, `kCompatibilityFormatIdentifier = "vulkan-engine-scene"`.
- Public data: metadata (`name`, `description`, `engineVersion`, `createdUtc`, `formatVersion`), recipe identity (`sceneType`, `sceneName`, `worldSize`, `chunkSize`, `seed`), JSON object blocks (`sceneConfiguration`, `terrainConfiguration`, `initialEnvironment`, `proceduralSeeds`, `materials`, `dependencyVersions`), `objects` (`std::vector<geojson::Value>`), `dynamicLayers` (`std::vector<SceneDocumentLayer>`), presentation (`displayName`, `category`, `testShapePicker`, `musicReactive`, `editable`, `globalForest`, `sceneForest`), `camera` (`SceneDocumentCamera`), `lights` (`std::vector<SceneDocumentLight>`), `assets` (`AnimationAssetManifest`), `requiredFeatures` and preserved unknown top-level `extraFields`.
- `configMember(key)`, `configNumber(key,double&)`, `configFloat(key,fallback)`, `configInt(key,fallback)`, `configBool(key,fallback)`, `configString(key,fallback)`, `configObject(key)` — typed `sceneConfiguration` accessors for loaders.
- `validate(error,warnings)` — validates scene fields, object/recipe blocks, dynamic layer ids/renderers, lights, camera, forbidden generated-state keys and asset manifest entries.
- `validateAssetAvailability(baseDir,error,warnings)` — required missing assets fail, optional missing assets warn.
- `containsForbiddenState(foundKey)` — recursive case-insensitive rejection of octree/nodes/children/topology/SDF-array/GPU/cache keys and forbidden asset types.
- `serialize()` — deterministic pretty JSON (`format`, `compatibilityFormat`, `version`, `metadata`, recipe, presentation, camera, lights, blocks, dynamicLayers, objects, assets, requiredFeatures, dependencyVersions, extra fields). `deserialize(json,error)` accepts current/compatibility format, rejects newer versions/invalid documents and preserves unknown fields; `saveToFile(path,error)` writes temp+atomic rename; `loadFromFile(path,error)` validates assets relative to CWD or file parent.
- `exportReferenced(path,assetBaseDir,error)` — validate assets then save. `exportPortable(directory,assetBaseDir,documentFilePathOut,error)` — copies file-backed assets under `assets/<key>/<file>`, rewrites manifest paths and matching recipe/configuration/object path strings, and writes `directory/scene.vkscene`.
- `contentHash()` — FNV-1a over `sceneType`, `sceneName` and canonical serialization.

### `SceneDocumentCamera` (`document/SceneDocumentCamera.hpp`)

Fields `valid`, `position`, `yawDeg`, `pitchDeg`, `rollDeg`, `farPlane`; `glm::quat orientation() const` (makeSceneCameraPose yaw→pitch→roll order); `validate(error)`, `writeJson`, `readJson`.

### `SceneDocumentLight` (`document/SceneDocumentLight.hpp`)

`enum class Type { Directional, Point }`; fields `type`, `name`, `enabled`, `castShadows`, `color`, `intensity`, directional `direction` (light-to-scene), point `position`, `attenuation`, `range`; `validate(error)`, `writeJson`, `readJson` (accepts `azimuthDeg`/`elevationDeg` authoring alternative for directional).

### `SceneDocumentLayer` (`document/SceneDocumentLayer.hpp`)

Fields `name`, optional explicit `id` (-1 auto), `renderer` (`solid|water|video`), `role` (`scene-forest|landmark|plant|global|...`), `enabled`, `global`, preserved `extraFields`; `validate(error)`, `writeJson`, `readJson`.

### `SceneDocumentLibrary` (`document/SceneDocumentLibrary.hpp`)

- `loadDirectory(directory,error)` — loads sorted `*.vkscene` documents, rejects invalid documents/duplicate `sceneType` ids.
- `loadBuiltins(error)` — resolves the staged library (`VULKAN_SCENE_LIBRARY` override, else `assets/scenes`, `bin/assets/scenes`, `../assets/scenes`, `../../assets/scenes`) and loads it.
- `documents()`, `findByType(sceneType)`, `clear()`, `static findBuiltinDirectory()`.

### `SceneLoaderFactory` (`SceneLoaderFactory.hpp`)

- `static bool isKnownType(sceneType)` — builder id lookup.
- `static std::unique_ptr<SceneLoaderCallback> create(sceneType, const LoadOptions&)` — if `LoadOptions::document` has `sceneConfiguration.program`, returns a `SceneProgramScene` with the document attached (generic execution; no per-scene loader). Otherwise constructs the dedicated loader for a `.vkscene` builder and attaches `LoadOptions::document` to `SceneLoaderCallback`.
- `static bool hasDynamicCamera(sceneType)` — true for Test, Visibility Test, SDF Materials, Realism Test and Procedural Texture Lab whose framing depends on options/environment/viewer state. `football-stadium` is a known static-camera type whose document pose is consumed by `SceneProgramScene` (no dedicated loader).

## Classes

### `Scene` (`Scene.hpp`)

Abstract scene: a dynamic layer list, loader entry point, chunk-topology flattening, SDF region/raymarch tables and debug cube walks.
- `Scene()` / `virtual ~Scene()` — construction/polymorphic destruction.
- `SdfCompressionConfig& sdfCompression()`, `const SdfCompressionConfig& sdfCompression() const`, `void setSdfCompression(const SdfCompressionConfig&)` — per-scene adaptive SDF compression selection (sanitized on set and bumps `sdfCompressionRevision()`); inherited by local/remote scenes.
- `void markSdfCompressionChanged()` — sanitizes the config and bumps `sdfCompressionRevision()` after in-place mutation through the mutable reference (the UI widget edits it directly), so the host repacks/re-uploads the compressed GPU table.
- `uint64_t sdfCompressionRevision() const` — monotonic config change counter.
- `const SdfCompressionStats& sdfCompressionStats() const`, `void setSdfCompressionStats(const SdfCompressionStats&)` — latest measured compression statistics for the scene.
- `void setCompressedLayerDocuments(std::vector<Layer::Id> ids, std::vector<SdfCompressedOctree> docs)` — stores validated compressed layer documents keyed by `Layer::Id`; ignored when the vectors differ in size; bumps `compressedDocumentRevision()`.
- `void clearCompressedLayerDocuments()` — clears the live compressed layer documents and bumps `compressedDocumentRevision()` when non-empty.
- `const std::vector<SdfCompressedOctree>& compressedLayers() const`, `const std::vector<Layer::Id>& compressedLayerIds() const`, `uint64_t compressedDocumentRevision() const` — live documents, matching layer ids and change counter used by the host to detect repack needs without scanning documents each frame.
- `virtual Layer* layerAt(size_t index)` / `virtual const Layer* layerAt(size_t index) const` — positional access, null when out of range.
- `virtual Layer* findLayer(Layer::Id id)` / `virtual const Layer* findLayer(Layer::Id id) const` — stable-id access.
- `virtual size_t layerCount() const` — layer count.
- `virtual Layer* addLayer(const std::string& name, LayerRendererType renderer)` — appends a layer.
- `virtual bool removeLayer(Layer& layer)` — removes a layer.
- `virtual lighting::LightCollection& lights()` / `virtual const lighting::LightCollection& lights() const` — this scene's independent light collection (scene-owned; never shared).
- `virtual SceneEnvironment& environment()` / `virtual const SceneEnvironment& environment() const` — this scene's independent weather document (own `WeatherSystem` plus sky/cloud/atmosphere/water/wind blocks).
- `virtual size_t globalLayerCount() const` / `virtual Layer* globalLayerAt(size_t index)` / `virtual const Layer* globalLayerAt(size_t index) const` — app-owned shared layers (the biome trees); default 0/null.
- `bool validLayer(Layer::Id id) const` — `findLayer(id) != nullptr`.
|- `virtual void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers)` — loads content into the layer octrees.
- `virtual void setSceneLayers(const std::vector<SceneLayerInfo>& layers)` — positional layer id/name snapshot delivered immediately before `loadScene`; default ignored. Lisbon uses it to locate its five named landmark layers; Desert uses it to locate the eight named plant layers.
- `virtual void reemitLayer(Layer& layer, const Octree::OctreeNodeDataHandler& updateHandler)` — re-emits every chunk of one layer so freed GPU slots are rebuilt.
- `virtual void invalidateTessellationCache(Layer& layer)` — drops tessellation dedup state; default no-op.
- `virtual ChunkTopologyStatus buildChunkTopology(Layer& layer, OctreeNodeData& data, uint8_t chunkLod, uint32_t version, OctreeTopologyInput& out)` — flattens the neighborhood the GPU topology pass needs; default returns `Unavailable`.
- `virtual void commitChunkTopology(Layer& layer, uintptr_t emittingNodeId, uint32_t version)` — records that a chunk revision is live on the GPU.
- `virtual bool buildSdfRegionTable(Layer& layer, const glm::vec3& min, const glm::vec3& max, std::vector<OctreeGpuNode>& out, size_t maxNodes)` — flattens every node intersecting the region; false when the layer has no octree or the cap does not fit.
- `virtual bool buildRaymarchTable(OctreeRaymarchTable& out, size_t maxNodes)` — flattens enabled Solid/Water layers into the SDF raymarch table; false when there is no local octree or no renderable surface node. If the global cap would prune a layer, `LocalScene` retries once with an equal per-layer budget so detail degrades uniformly and tail layers are not silently omitted. `LocalScene` collects each layer's referenced procedural brush base indices (`layerProceduralBrushes`) and raw signed brush indices (`layerBrushIndices`) while walking stored nodes, and rebuilds the sorted `activeProceduralBrushes`/`activeBrushIndices` unions (also updated by incremental splices); no separate scan of the table is needed.
- `using SdfCubeCallback = std::function<void(const BoundingCube&, const std::array<float, 8>&, uint8_t, uint, uintptr_t, uint32_t)>` — per-node SDF debug-cube callback.
- `virtual void requestSDFCubes(Layer& layer, OctreeNodeData& data, const SdfCubeCallback& callback, ThreadPool* poolOverride = nullptr)` — emits one callback per node carrying a drawable SDF face.
- `using BBoxCallback = std::function<void(const BoundingCube& cube)>` — mesh bounding-box callback.
- `virtual void requestBoundingBoxes(Layer& layer, OctreeNodeData& data, const BBoxCallback& callback, ThreadPool* poolOverride = nullptr)` — emits one callback per surface node whose ladder level equals its chunk LoD.
- `virtual bool isNodeUpToDate(Layer& layer, OctreeNodeData& data, uint version)` — whether a node revision is already tessellated.
- `virtual int maxChunkLod(const Layer& layer, float minSize) const` — maximum LoD level a chunk can publish for the layer.
- `virtual glm::vec3 lodRootMin(const Layer& layer) const` — root-lattice origin for the GPU rung gate; default `(0,0,0)`.
- `virtual float lodRootSize(const Layer& layer) const` — edge length of the layer's octree root cube; default `0`.

### `LocalScene` (`LocalScene.hpp`)

Octree-backed `Scene` owning a `ThreadPool` and shared `Layer` objects; saves/loads `.scene` bundles and deduplicates chunk revisions already on the GPU. `loadScene` attaches the callback's `layerImpostors()` and `layerFoliage()` entries to the live layer list after the content build, then takes a still-running scene-local forest from a `sceneforest::SceneForestLateBinding` callback and drains it on a scene-owned thread (`sceneForestRevision()` bumps once after the far batch so the host rebuilds the SDF table). It also logs the loader-side raymarch root budget.
- `ThreadPool threadPool` — the scene's worker pool.
- `static constexpr size_t kSceneRootBudget = 32` — loader-side raymarch root ceiling (matches shader `RM_MAX_ROOTS`); `loadScene` reports the eligible layer count, errors above it and warns at 80%.
- `static constexpr size_t kRendererRootLimit = 32` — mirror of `OctreeRaymarchRenderer::SHADER_MAX_ROOTS`; `static_assert(kSceneRootBudget <= kRendererRootLimit)` keeps the loader budget from outgrowing the root table. Keep the constant in sync with the renderer/shader header (the Vulkan-free scene cannot include it).
- `LocalScene()` / `~LocalScene()` — construction/destruction; the destructor cancels and joins the scene-forest drain and builder before the layers it stamps are destroyed.
- All `Scene` overrides: `layerAt`, `findLayer`, `layerCount`, `addLayer`, `removeLayer`, `lights`, `environment`, `globalLayerCount`, `globalLayerAt`, `buildChunkTopology`, `commitChunkTopology`, `buildSdfRegionTable`, `buildRaymarchTable`, `requestSDFCubes`, `requestBoundingBoxes`, `isNodeUpToDate`, `maxChunkLod`, `lodRootMin`, `lodRootSize`, `loadScene`, `reemitLayer`, `invalidateTessellationCache`.
- `Layer* addLayerWithId(Layer::Id id, const std::string& name, LayerRendererType renderer)` — appends a layer with an explicit id; the scene-local forest uses the stable tree ids 3..11 and Desert uses the plant ids 17..24. Returns `nullptr` when the id already exists; `addLayer` delegates to the same lock-free builder with the next free id.
- `void addGlobalLayers(const std::vector<std::shared_ptr<Layer>>& layers)` — adopts MyApp-owned shared layers, keeping their reserved ids 3..11 at positions 3..11 and setting `nextLayerId_` to 12; idempotent. They are skipped by `resetAllLayers`, `stopPools`, `save` and `removeLayer`.
- `void removeGlobalLayers()` — drops the shared layers from this scene only and sets `nextLayerId_` to one past the highest remaining id (3 when only the base layers remain); the Layer objects stay alive in `GlobalTrees`, so other tabs keep their forest.
- `RaymarchBuildMode buildRaymarchTableIncremental(OctreeRaymarchTable& out, size_t maxNodes, const RaymarchDirtyRegion& dirty)` — rebuilds only `dirty.layer`'s contiguous BFS slice in `out` (which must already hold the current published table), splices it in place, patches every shifted absolute child base (`meta.y`) and later `layerRoots[].nodeIndex`, and returns `Incremental`. Returns `Full` after running the full `buildRaymarchTable` when the previous table used the capped/uniform path, the layer list/signature changed, the slice hits the node cap, or a structural precondition fails. `dirty.wholeLayer` rebuilds the whole layer slice; a layer with no surface root is a full-build fallback.
- `void stopPools()` — explicitly stops the `LocalScene` pool and every non-global layer octree's pool (global tree pools belong to `GlobalTrees`); must run before objects captured by enqueued tasks are destroyed. Cancels and joins the scene-forest drain first.
- `std::uint64_t sceneForestRevision() const` — monotonic counter bumped once after the late-bound far batch attaches. The host mixes it into `raymarchLayerSignature()` so the SDF table rebuilds after the background-stamped tree octrees are settled; the near unit's cards/impostors attach earlier without needing a table revision. Thread-safe (acquire load).
- `void loadScene(SceneLoaderCallback&, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers) override` — snapshots the layer octrees, runs the loader, attaches its `layerImpostors()`/`layerFoliage()` bindings, then hands the loader's pending `sceneforest::SceneForestBuild` (if any) to the late-binding drain, and finally calls the root-budget check. The content thread no longer waits for the scene-local forest: the drain attaches the first finished (near-first) unit's cards/impostors on its own thread, batches the remaining units when the build ends, and bumps `sceneForestRevision()` once for the host's SDF table rebuild. Layers are resolved by octree identity, so a unit whose layer was removed is dropped. Prints `LocalScene::loadScene Ok! <s>`, one `[LocalScene] SDF raymarch layer <id> '<name>': <nodes> nodes (slice)` diagnostic per built layer and `[LocalScene] raymarch root budget: N/32`.
- `void save(const std::string& filePath, const Settings* settings = nullptr)` — writes a V9 `.scene` bundle: layers, scene light collection, scene weather/environment document (environment format 9 with WeatherSystem format 6 climate profile/simulation state), optional raw `Settings` blob, then the per-scene `SdfCompressionConfig` block (`SCFG`), a compressed-layer count and, when compression is enabled, one serialized `SdfCompressedOctree` (`SDFCMP01`) per non-global layer, followed by the V8 length-prefixed JSON SurfaceEffectStore document (`setSurfaceEffectDocument()`). The computed documents are also stored on the live scene via `setCompressedLayerDocuments()` (or cleared when compression is off/empty). Global tree layers are omitted at layer-stream time and original octree streams always remain the exact fallback. Layers carrying an impostor are saved as enabled because the atlas is not serialized.
- `void load(const std::string& filePath, Settings* settings = nullptr)` — loads V1–V9 bundles, keeping live global layers and installing saved per-scene layers after the reserved tree-id range; plant layers keep ids 17..24. V7 reads the per-scene compression config and validates/imports optional compressed layer documents into the `Scene` base (`compressedLayers()`/`compressedLayerIds()`), mapping each saved `layerIndex` to the corresponding current non-global layer's `Layer::Id`; out-of-range references log a warning and fall back to the original octree, and malformed compressed blocks are rejected with warning/fallback without losing the original octrees. V1–V6 reset compression to disabled defaults. V4/V5/V6 behavior is unchanged (lights, thread-handoff environment, appended `ProceduralSdfSettings`). V1–V3 have no light block and keep `SceneManager` presets.
- `bool takeLoadedEnvironment(SceneEnvironment& out)` — main-thread handoff for a V5–V9 bundle's weather document. Returns false when the load carried no environment; moves the pending document out and clears it.
- `void setSurfaceEffectDocument(std::string document)` / `bool takeLoadedSurfaceEffectDocument(std::string& out)` — V8 surface-effect store JSON handoff: the host sets the current document before `save()` (UI save and agent `scene.save` callback), and `load()` parses the V8 tail into a pending document consumed on the main thread; malformed/truncated V8 tails log a warning and leave layers/compression intact while resolving to empty stacks. Legacy V1–V7 bundles resolve to empty surface effects.
- `void load(const std::string& filePath, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers, Settings* settings = nullptr)` — loads with change handlers installed.
- `void resetAllLayers()` — resets every non-global layer octree (the shared forest persists); cancels and joins a running scene-local forest drain first, because the reset clears the octrees it stamps.
- `void noteDeletedNode(uintptr_t nodeId)` — forgets a deleted node's tessellation record.

### `SceneEnvironment` (`SceneEnvironment.hpp`)

Scene-owned weather document, one per `Scene`.
- Fields: `SkySettings sky`; `CloudSettings clouds`; `AtmosphereSettings atmosphere`; `std::vector<WaterSettings> water`; `weather::WindSettings wind`; `weather::WeatherSystem weather`; `bool initialized = false`.
- `void save(std::ostream& out) const` / `bool load(std::istream& in)` — versioned binary persistence for the complete document: each authored block is written with its byte size, the water vector with a count, then the scene's WeatherSystem state. The document format is version 9: version 2 added the nested `SkySettings::aurora` block, version 3 added the nested `AtmosphereSettings::atmosphericSdf` block, version 4 added its positioning fields (`positionMode`, `fbmFrequency`, `fbmOctaves`), version 5 added its `windDrivenPositions` and `organicRotation` motion toggles, version 6 added its `surfaceMode` and `brushIndex`, version 7 added its repetition mask settings, version 8 added `AuroraSettings::type` to the aurora blocks, and version 9 appends the climate profile reference/document, scene day duration/simulation speed/seed and deterministic climate clock/event state through the nested WeatherSystem block. Versions 1–8 remain readable with prefix-compatible block reads (missing climate fields default to Mediterranean/24 minutes); future versions are rejected. The nested weather system state is at its own version 6 (version 2 added season aurora blocks, version 3 added dust, version 4 added `AuroraSettings::type`, version 5 extends `State::moon` with Moon Illusion/refraction/halo/Moonlight, version 6 adds climate/simulation state; version 5 streams load with Mediterranean/24-minute defaults). A size/version mismatch or truncation returns false without modifying the current document.
- `void copyLiveToSceneEnvironment(SceneEnvironment&, const SkySettings&, const CloudSettings&, const AtmosphereSettings&, const std::vector<WaterSettings>&, const weather::WindSettings&)` — captures the live renderer/widget blocks on tab deactivation (or seeds a new tab) and sets `initialized`.
- `void copySceneEnvironmentToLive(const SceneEnvironment&, SkySettings&, CloudSettings&, AtmosphereSettings&, std::vector<WaterSettings>&, weather::WindSettings&)` — restores the document on activation. A not-yet-initialized document is left alone.
- The scene's `weather::WeatherSystem` is not copied: it is the scene's live orchestration state and is rebound to the live blocks via `WeatherSystem::rebindTargets()` on activation.

### `SurfaceEffectsLabLoader` (`SurfaceEffectsLabLoader.hpp`)

Header-only `SceneLoaderCallback` for `surface-effects-lab` (display **Surface Effects Lab**, `scene::kSurfaceEffectsLabType`). Constants: `kBase = kSurfaceEffectLabMaterialBase` (254), `kColumns = 5` (Metal/Stone/Granite/Concrete/Wood), `kRows = 6` (A Original, B Appearance, C Multi Layer, D Extra Material + Graph overlay, E Geometric SDF, F Secondary Rays), `kExtraSlots = 2` boards plus slot 32 floor, `kSourceByColumn = {5, 7, 25, 12, 33}`.

- `static void configureLabMaterials(std::vector<MaterialProperties>&, std::vector<BrushImage>&)` — copies each source material into the dedicated lab slots through the brush map (`textureIndex = -1`), disables legacy tessellation/texture displacement (`mappingMode = false`, zero displacement), sets reflection strengths and a floor/board setup. Called once at app startup too so loaded lab `.scene` bundles resolve the same texture layers.
- `static void configureStacks(SurfaceEffectStore&)` — resizes the store, keeps row A empty, applies built-in presets on rows B–F/board 31, adds MaterialLayer overlays (row D), a Graph layer over D/Granite, a Graph mask on C/Wood dirt, and geometric presets on row E (7 geometric layers); `VULKAN_SURFACE_EFFECT_DISABLE=1` clears stacks for the A/B control.
- `void loadScene(...)` — clears layer 0 root (±8 m), stamps the floor slab (`BoxDistanceFunction`, material 286), 30 grid objects (spheres for metal/stone/granite, boxes for concrete/wood) and two comparison boards, returning no impostors/listeners.
- `SceneCameraPose cameraPose() const` — three-quarter elevated framing at `(0, 4.7, 11.2)` yaw 0°, pitch −22°, far plane 500. `SceneLightPresets` applies the `surface-effects-lab.vkscene` lights (neutral key sun `220°/34°` plus warm fill and cool rim point lights); startup env hooks `VULKAN_SURFACE_EFFECTS_LAB=1` / `VULKAN_SURFACE_EFFECT_SCENE` and `VULKAN_GENERATE_SCENE=surface-effects-lab`.

### `WallDestructionLoader` (`WallDestructionLoader.hpp`)

Header-only `SceneLoaderCallback` for the dedicated `wall-destruction` scene (`scene::kWallDestructionType = "wall-destruction"`, display **Wall Destruction**): resets layer 0 and stamps a 30 x 3 x 30 m `BoxDistanceFunction` slab centered at `(0,-1.5,0)` with 2 m leaf cells (`tile=2`, `Simplifier(0.005)`, top face y=0) using `makeProceduralBrush(57)` into the opaque octree layer, leaving the static octree untouched by the dynamic simulation. `cameraPose()` returns `makeSceneCameraPose({2.7,2.15,6.2}, 23.5°, -6.8°)` with far plane 2000. `VULKAN_WALL_DESTRUCTION_SCENE=1` selects the scene at startup. `applySceneLightPreset(kWallDestructionType)` supplies `Wall Key` (238° azimuth, 27° elevation, warm 1.25 intensity) and `Wall Rim` cool point fill.

### `BrickTextCinematicLoader` (`BrickTextCinematicLoader.hpp`)

Header-only `SceneLoaderCallback` for the dedicated `brick-text-cinematic` scene (`scene::kBrickTextCinematicType = "brick-text-cinematic"`, display **Brick Text Cinematic**). Resets layer 0 to a ±`rootHalfExtent` root (document `rootHalfExtent` default 256 m, `tileSize` default 4 m, `waterTileSize` default 16 m), resets extra layers (layer 1 becomes the transparent water layer; layers ≥2 are marked empty so no stray roots enter the raymarch table), and stamps the alpine-lake diorama with `BoxDistanceFunction`, ellipsoid `SphereDistanceFunction` (radii) and `TaperedCapsuleDistanceFunction` trees: coarse lakebed (16 m leaves), grass island + turf pads, sand shoreline spits/beach, stone plinth (`top y=6.1`, base 14), shoreline boulders, ten layered conifers (Bark_Pine_003 base 31 trunks at 1.2 m leaves and four exposed limbs at 1.0 m leaves, five tapering Grass_001 base 3 crown tiers at 1.6 m leaves), layered rock mountains with snow caps (8 m mountain leaves, 4 m caps, bases 7/9), far ridges/foothills/rock spires, six high snow-albedo cumulus ellipsoid clusters (base 9, 6 m leaves) above the mountain shoulders, and the lake water slab (top `y=0`, leaf 16 m, `NormalBrush(0)`). `cameraPose()` returns `(5, 9.2, 58)` yaw 4.9°, pitch −1.6°, far plane 2000. The animated "v0.5.0" brick sign is emitted separately each frame by `BrickTextRuntime` through the dynamic SDF layer.

### `ProceduralBiomeTextLoader` (`ProceduralBiomeTextLoader.hpp`)

Header-only `SceneLoaderCallback` for the dedicated `procedural-biome-text` scene (`scene::kProceduralBiomeTextType = "procedural-biome-text"`, display **Procedural Biome Text**). Builds `text::TextObject` for the word `procedural` with `Rajdhani-SemiBold.ttf`, probes `naturalHeightEm` and rebuilds at the shared layout dimensions (42 m wide, 9.5 m high, 2 m deep, centred at `y = 6.15`, z = 0), stamps its `TextDistanceFunction` with `SimpleBrush(makeLabBrush())` at 0.5 m leaves on a ±64 m root, resets extra layers empty, and stamps a foreground stone ground slab (base 57, 1 m leaves, centre z=6, half 50×1.2×44 so the camera foreground is covered) plus four natural rock outcrops. `cameraPose()` returns `(0, 6.4, 48)` pitch −0.6°, far plane 800. The live 8-biome Lab composition and animation are owned by `ProceduralBiomeTextRuntime`.

### `ProceduralBiomeTextLayout` (`ProceduralBiomeTextLayout.hpp`)

Namespace `biome_text_layout` shared constants: `kText = "procedural"`, `kFont = "assets/fonts/Rajdhani-SemiBold.ttf"`, `kWordWidth = 42.0f`, `kWordHeight = 9.5f`, `kWordDepth = 2.0f`, `kGroundTopY = 1.4f`, `kWordCenterY = kGroundTopY + kWordHeight * 0.5f`, `kWordCenterZ = 0.0f`, `kRootHalfExtent = 64.0f`, `kTileSize = 0.5f`, `kGroundTileSize = 1.0f`, `kLabObjectScale = kWordWidth / 256.0f` (maps `planeHalfSpan = 128 * objectScale` onto half the word width), `kLabMappingScale = 14.0f`, `kLabObjectRotationDeg = glm::vec3(16, -12, 0)` (tilted Object-space mapping slicing diagonally through the 3D graphs), `kLabEntryScale = 0.30f` (≈0.256 q units/metre), `kLabFlowTimeScale = 6.0f` (pre-scales packed flow time for object-space distances), `kBiomeCount = 8u`.

### `SceneLightPresets` (`SceneLightPresets.hpp`)

```cpp
void applySceneLightPreset(lighting::LightCollection& lights,
                           const std::string& typeId);
void applySceneLightPreset(lighting::LightCollection& lights,
                           const SceneDocument& document);
```
Replaces the collection with the light entries authored in the scene's `.vkscene` document (or resolves the built-in document library from `typeId`). Unknown types and empty light lists fall back to the neutral sun. Lighting Test applies the optional `VULKAN_LIGHT_PROFILE` / `VULKAN_LIGHT_COUNT` benchmark overrides after the authored preset. Re-applying replaces, never appends.

### `GlobalTrees` (`GlobalTrees.hpp`)

App-global procedural biome forest owned by `MyApp`; Vulkan-free.
- `explicit GlobalTrees(std::shared_ptr<BiomeTreeCache> treeCache = {})` — construction; the shared cache is created locally when omitted.
- `static constexpr size_t kLayerCount = 9` — three families × three generations.
- `const std::vector<std::shared_ptr<Layer>>& layers() const` — the shared layers in `treeLayerId()` order (ids 3..11), all `Layer::isGlobal()`, initially disabled.
- `void start(const Settings& settings)` — starts the one-shot background build with a copied `foliage::FoliageSettings`; non-blocking and idempotent. `MyApp` calls it lazily when the first Main tab (or an unknown/loaded file) with `SceneType::globalForest` adopts the shared layers, so Lisbon/Madeira/Open World/Test tabs never build it. The nine tree models come from the shared `BiomeTreeCache`; placement samples the same `GradientPerlinSurface(2048, 1/(256*16), -64)` and map sphere as `MainSceneLoader` so trunks sit on the rendered 16 m terrain; only placement and stamping run per scene. The build enables `BuildSettings::fullDensity` (unmasked 32 m candidate lattice) with a 5,000/family authored cap unless `VULKAN_TREES_PER_FAMILY` overrides it; the authored cap is itself passed through `memorySafeTreesPerFamily()` so a workstation under memory pressure gets fewer trees instead of exhausting RAM/swap. Main's procedural gates expose about 1,100 eligible cells across the three families, so the default fills 275 trees (the grove thresholds and spacing keep one per eligible 32 m cell), and `BuildSettings::prioritizeView` from the Main framing point `(0,0,0)` (the app-global forest has no loader camera of its own), so the family/generation units inside the default view stamp first, and publishes each finished unit through the build callback (`VULKAN_TREE_NO_PROGRESSIVE_PUBLISH` restores the single post-completion publish with the same content). `VULKAN_TREE_BAKE_UNITS` bounds the cache build and `VULKAN_TREE_STAMP_UNITS` the stamp phase.
- `void setVegetationContext(const MaterialVegetationContext* context)` — sets the material-driven vegetation context read by the next build (owned by `MyApp`, must outlive the build thread); `MyApp` calls it before `start()` on every tab that adopts the shared layers. The pointer is copied into `sceneforest::BuildSettings::vegetation`, which makes tree density, spacing, clearings/clustering and scale range follow the Material Group rules; `nullptr` keeps the legacy `landbrush::treeDensity`/spacing gate.
- `bool complete() const` / `bool building() const` / `bool published() const` — build and main-thread asset-publish state. `complete()` is true as soon as the worker joins; `published()` only after `publish()` attached the assets.
- `bool publish()` — main thread: attaches the baked `LayerImpostor`/`LayerFoliage` assets to the shared layers and enables every layer that has an impostor; true only on the first call after completion. Units the build callback already published are re-attached idempotently (same asset pointers, so the host's per-frame asset sync sees no new revision) and a unit whose callback never ran still gets attached here, so the final state matches the all-at-once path.
- `void stop()` — sets the cancel flag, joins the build thread and stops the nine octree pools; call once at app shutdown after the tabs are gone.
- Private `void publishUnit(size_t index, std::shared_ptr<LayerImpostor>, std::shared_ptr<LayerFoliage>)` — build-thread half of the progressive publish: stores one finished unit's assets and attaches them to its shared `Layer` (the `Layer` asset setters are mutex-protected). Prints `[GlobalTrees] <layer name> published at <ms> ms after build start` per unit. The unit's octree is quiescent when it runs, so `MyApp`'s per-frame `refreshTreeImpostorAssets()`/`refreshTreeFoliageAssets()` and the `enabled` bit in `raymarchLayerSignature()` pick the unit up without any host change: the near family's real SDF, cards and billboards appear while the far units still stamp. An attach can cost one raymarch revision and one leaf-card buffer rebuild, but the host's 0.4 s debounce and one-build-in-flight rule coalesce units finished in the same stamp wave, so the default six slots cost a couple of revisions, not one per family.

### `sceneforest` (`BiomeForestBuilder.hpp`)

Shared CPU forest build used by `GlobalTrees` (Main) and by the Lisbon/Madeira/Open World loaders (scene-local forest). Vulkan-free. Tree heights are realistic metres (cork oak 6/12/18 m, eucalyptus 9/20/34 m, pine 5/10/16 m young/mature/old) and their forest-LOD leaf size scales with height (`0.05 × height`, clamped 0.35–1.70 m).
- `struct sceneforest::BuildSettings` (`BiomeForestBuildSettings.hpp`) — `foliage::FoliageSettings foliage`; `size_t treesPerFamily = 36`; `bool fullDensity = false`; `float treeLeafSize`, `treeFoliageSize`; `glm::vec2 treeUvScale{0.01f, 0.01f}` (per-vertex triplanar scale stamped onto tree SDF nodes; default 0.01 keeps the historical 100 m cycle, Open World overrides it with `OpenWorldLoader::kTextureUvScale` = 1 m); `int treeNodeCap`, `treeClusterCap`; `glm::vec3 preferredCenter`; `bool prioritizeView = false`; `const ForestMask* forestMask = nullptr`; `const MaterialVegetationContext* vegetation = nullptr`; optional species selection `bool useSpeciesProfiles = false`, `std::array<tree::TreeSpeciesId, 3> familySpecies` (CorkOak, GenericBroadleaf, MaritimePine defaults), `std::array<std::array<tree::TreeAgeStage, 3>, 3> familyAges` (Young/Mature/Old per family) — when enabled, `BiomeTreeCache` generates each family/generation model from the selected species profile at the selected age with forest generation LOD (`Medium`, height-scaled leaf, node/cluster caps) instead of `treebiome::parameters`; disabled by default to keep the existing nine-layer forest unchanged. `makeBuildSettings()` applies shared environment overrides and leaves species/ordering fields at their defaults so loaders opt in. |
- `size_t memorySafeTreesPerFamily(size_t requested)` — host-memory guard for authored defaults. The 39,300-tree mapped-forest default is measured at about 20 GiB CPU RSS, so this caps the request to the smaller of a quarter of physical RAM and half of `MemAvailable`, using a conservative 768 KiB per tree, and to the measured 15,000-tree complete-render ceiling. It logs `[forest] memory guard: ...` only when it lowers the request. `VULKAN_TREE_MEMORY_BUDGET_MB` overrides the budget and `VULKAN_TREE_MEMORY_GUARD=0` disables it; an explicit `VULKAN_TREES_PER_FAMILY` still bypasses the guard because callers invoke it only for authored defaults.
- `using sceneforest::UnitCompleteCallback = std::function<void(size_t layerIndex, std::shared_ptr<LayerImpostor>, std::shared_ptr<LayerFoliage>)>` — per-unit completion report, called on the `build()` thread (never concurrently with itself) as soon as one family/generation unit has finished stamping; `layerIndex` is the canonical `treeLayerId()` slot (`family * kGenerations + generation`). Units without a baked model or without placements are never reported.
- `struct sceneforest::BiomeTreeModel` (`BiomeTreeModel.hpp`) — `std::shared_ptr<const tree::TreeHandler> tree`; `std::shared_ptr<const LayerImpostorAtlas> atlas`; `uint32_t seedBase`; `float worldHeight`.
- `class sceneforest::BiomeTreeCache` (`BiomeTreeCache.hpp`) — `using ModelSet = std::array<BiomeTreeModel, 9>`; `std::shared_ptr<const ModelSet> getOrBuild(const BuildSettings&, std::atomic<bool>* cancel, const char* logName)`; `std::shared_ptr<const BiomeTreeModel> getOrBuildModel(const tree::TreeParameters&, float worldHeight, treebiome::Family, const BuildSettings&, std::atomic<bool>* cancel, const char* logName)`; `bool ready() const`. Models are keyed by `treeGenerationConfig(params).hash` plus atlas family/foliage tint, so different species, ages, noise, growth strategies and generation LOD cannot collide; per-key builds are synchronized with cancellation and identical configurations share immutable handlers/atlases. `getOrBuild` keys the nine-model set by the full settings/species/age configuration and reuses cached unit models across scenes. `VULKAN_TREE_BAKE_UNITS` bounds the model build.
- `struct sceneforest::Assets` (`BiomeForestAssets.hpp`) — `std::array<std::shared_ptr<LayerImpostor>, 9> impostors`; `std::array<std::shared_ptr<LayerFoliage>, 9> foliage`; `size_t instances`; entries in `treeLayerId()` order. Each `LayerImpostor` shares the cached `LayerImpostorAtlas` and owns only its scene instances.
- `inline constexpr size_t sceneforest::kLayerCount = 9` — three families × three generations.
- `Assets sceneforest::build(const HeightFunction& heightFunction, const BoundingBox& heightBounds, float heightStep, const BoundingSphere& mapVolume, std::span<Octree* const> targetOctrees, const std::shared_ptr<BiomeTreeCache>& treeCache, const BuildSettings& settings, std::atomic<bool>* cancel, const char* logName, const char* phaseName, const glm::vec3& rootMin = {}, float rootSize = 0.0f, const UnitCompleteCallback& onUnitComplete = {})` — resolves the cached models, places groves with `treeimpostor::findBiomeForests`, creates per-scene impostor instances plus one shared local-space card set and per-tree transforms, stamps their SDF into the target octrees and returns the assets. `rootSize > 0` resets every target to `(rootMin, rootSize)` first (scene path); `rootSize == 0` lets the octree grow around the stamps (shared Main path). The per-scene work is placement + stamp; the expensive generation/atlas bake lives in `BiomeTreeCache`. `VULKAN_TREE_STAMP_UNITS` bounds the stamp workers. With `settings.prioritizeView` the units start nearest-first from `settings.preferredCenter` (nearest placement per unit, ties keep the canonical family order; `VULKAN_TREE_NO_VIEW_ORDER` disables just the ordering for an A/B), at most `stampUnits` workers stay alive, and `onUnitComplete` reports each finished unit while the far units still run. The ordering changes no placement, no per-layer instance order and no stamp work, and a null callback with view ordering off takes the historical all-at-once path, so the returned `Assets`, the instance count and the per-layer content are identical in every mode.
- `class sceneforest::SceneForestBuild` (`BiomeForestBuilder.hpp`) — one biome-forest build on its own thread, so a scene loader can return from `loadScene()` before the far families finish. The job owns its worker and joins it in `stop()`/the destructor; it captures no loader state (every input is a value or a `shared_ptr`, and the target octrees belong to the scene's shared layers).
  - `struct Request` — `std::shared_ptr<const HeightFunction> heightFunction`; `BoundingBox heightBounds`; `float heightStep`; `BoundingSphere mapVolume`; `std::array<Octree*, kLayerCount> targets` (treeLayerId order); `std::shared_ptr<BiomeTreeCache> treeCache`; `BuildSettings settings`; `std::shared_ptr<const void> settingsOwner` (keeps an object referenced by `settings` — the OSM `ForestMask`'s owner — alive for the build; never dereferenced); `const char* logName`; `const char* phaseName`; `glm::vec3 rootMin`; `float rootSize`.
  - `struct CompletedUnit` — `size_t index` (canonical slot); `std::shared_ptr<const LayerImpostor> impostor`; `std::shared_ptr<const LayerFoliage> foliage`; both non-null.
  - `static std::shared_ptr<SceneForestBuild> launch(Request request)` — resets every target root to `(rootMin, rootSize)` on the calling (content) thread when `rootSize > 0` and the build is enabled (`treesPerFamily != 0`, cache present), then starts the worker with `rootSize == 0`. The reset must stay on the content thread because `Octree::reset()` is not synchronized against the renderer's shared tree walk. Null when `heightFunction` is null.
  - `const std::array<Octree*, kLayerCount>& targets() const` / `const char* logName() const` / `std::chrono::steady_clock::time_point startedAt() const` — target identity (the drain resolves the `Layer` by octree) and attribution for the logs.
  - `bool complete() const`; `void waitForUnit()` (blocks until a unit is queued or the build ended); `std::vector<CompletedUnit> takeCompleted()`; `Assets finish()` (joins and returns the final snapshot; blocks until the build ends); `void stop()` (cancel + join, idempotent, called by the destructor).
  - The worker prints `[<logName>] scene forest build started|finished|cancelled`, one `[<logName>] <layer> completed at <ms> ms` per unit and the usual `build()` placement/instances/stamp/total lines.
- `class sceneforest::SceneForestLateBinding` (`BiomeForestBuilder.hpp`) — implemented by a scene loader that hands its running forest to the host: `virtual std::shared_ptr<SceneForestBuild> takePendingSceneForest() = 0`. `LocalScene::loadScene` dynamic-casts the callback once after `loadScene()` returns; the loader keeps no `Layer` access, the scene attaches the units. Implemented by `LisbonLoader`, `MadeiraLoader` and `OpenWorldLoader` (Open World and Dynamic Materials).

### `RemoteScene` (`RemoteScene.hpp`)

`Scene` backed by the chunk-streaming server; downloads the snapshot, replays records through stub nodes and receives live batches on a receiver thread; copy-disabled.
- `struct Endpoint` — host/port pair.
- `RemoteScene()` / `~RemoteScene()` — construction/destruction.
- `RemoteScene(const RemoteScene&) = delete` / `RemoteScene& operator=(const RemoteScene&) = delete` — no copying.
- `bool connect(const Endpoint& ep, int timeoutMs = 4000)` — TCP + WebSocket handshake only; false means keep `LocalScene`.
- `bool isConnected() const` — connection state.
- `void disconnect()` — idempotent; joins the receiver thread.
- `bool failed() const` — set when the socket dies mid-`loadScene`.
- `void loadScene(SceneLoaderCallback& callback, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers) override` — downloads and replays the snapshot, then starts live batches; the callback is ignored.
- `void reemitLayer(Layer& layer, const Octree::OctreeNodeDataHandler& updateHandler) override` — re-emits a layer's chunks.
- `void requestSDFCubes(Layer& layer, OctreeNodeData& data, const SdfCubeCallback& callback, ThreadPool* poolOverride = nullptr) override` — synthesizes one debug cube per chunk.
- `void requestBoundingBoxes(Layer& layer, OctreeNodeData& data, const BBoxCallback& callback, ThreadPool* poolOverride = nullptr) override` — synthesizes one bounding box per chunk.
- `bool isNodeUpToDate(Layer& layer, OctreeNodeData& data, uint version) override` — revision freshness.
- `int maxChunkLod(const Layer& layer, float minSize) const override` — maximum published LoD.
- `glm::vec3 lodRootMin(const Layer& layer) const override` — per-layer root origin.
- Dynamic layer list overrides: `layerCount`, `layerAt`, `findLayer`, `addLayer`, `removeLayer`.

### `SceneLoaderCallback` (`SceneLoaderCallback.hpp`)

Loader contract implemented by every procedural/file scene loader; stored/destroyed polymorphically by `SceneTab`.
- `struct LayerImpostorBinding` — `size_t layerIndex`; `std::shared_ptr<const LayerImpostor> impostor`.
- `struct LayerFoliageBinding` — `size_t layerIndex`; `std::shared_ptr<const LayerFoliage> foliage`.
- `SceneLoaderCallback() = default` / `virtual ~SceneLoaderCallback() = default` — construction/polymorphic destruction.
- `void setSceneDocument(std::shared_ptr<const SceneDocument> document)` / `const SceneDocument* sceneDocument() const` / `std::shared_ptr<const SceneDocument> sceneDocumentRef() const` — attaches the `.vkscene` document that configures this build (null for legacy binary/synthetic loads); loaders read `sceneConfiguration`/`objects` through it.
- `virtual void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) = 0` — populates the layer octrees; implementations must tolerate any vector size >= 1.
- `virtual std::vector<LayerImpostorBinding> layerImpostors() const` — baked impostor assets to attach after `loadScene`; default empty. The layer keeps its own Render/Impostor gates; both start on.
- `virtual std::vector<LayerFoliageBinding> layerFoliage() const` — baked instanced leaf-card assets to attach after `loadScene`; default empty.
- `virtual SceneCameraPose cameraPose() const` — preferred framing pose; default invalid.
- `virtual IEventHandler* eventHandler()` — optional persistent listener owned by the loader; default `nullptr`.
- `virtual void rebindEventHandlers(const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers)` — refreshes collectors captured by a persistent listener; default no-op.
- `virtual Octree* eventLayerOctree() const` — octree the pending listener work targets; default `nullptr`.
- `virtual bool hasPendingEvents() const` — deferred listener work waiting; default `false`.
- `virtual std::vector<size_t> processPendingEvents()` — runs deferred work and returns changed layer indices; default empty.

### `MainSceneLoader` (`MainSceneLoader.hpp`)

Full Main scene loader: heightmap terrain clipped to a spherical map volume, water, fire, roads and the shared `TestObjectCatalog`; derives from `SceneLoaderCallback` and `TestObjectCatalog`. The biome trees are app-global (`GlobalTrees`) and are not part of this loader.
- `MainSceneLoader() = default` / `explicit MainSceneLoader(Settings* settings)` — construction, optionally with live settings.
- `void setSettings(Settings* settings)` — live settings used by the infinite-terrain listener.
- `IEventHandler* eventHandler() override` — the infinite-terrain camera listener.
- `void rebindEventHandlers(const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — rebinds the listener to the opaque layer's handlers.
- `Octree* eventLayerOctree() const override` — the listener's opaque-layer octree.
- `bool hasPendingEvents() const override` / `std::vector<size_t> processPendingEvents() override` — deferred infinite-terrain work; reports layer 0 when terrain was added.
- `SceneCameraPose cameraPose() const override` — wide procedural-map view.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — builds terrain/water/catalogue content; layer 0 is opaque, layer 1 transparent, and layer 2 provides the video handlers used by catalogue entries. The map radius is half the old square map's width; terrain is the heightmap intersected with that ball, and the sea is the ball's lower half (sphere minus opaque terrain, clipped at the `y = 0` water plane) so the shoreline is round and the water surface stays flat. The loader no longer generates trees; `GlobalTrees` repeats the same height function, map sphere and 16 m terrain tile/gradient step independently so its instances line up with this terrain. Prints one `[load] <phase> <ms>` line per phase (`heightmap`, `terrain`, `objects`, `water`, `fire+road`, `triangle strips`, `paint boxes`) and `[load] loader total <ms>`.

### `OpenWorldTerrainConfig` (`OpenWorldTerrainConfig.hpp`)

Real-world Open World scale constants and the two independent parameter factories shared by the terrain SDF, water slab builder, scene-local forest heightmap and CPU tests.
- `static constexpr float kTileSize = 16.0f`, `kTiles = 512`, `kMapSize = 8192.0f`, `kHalfExtent = 4096.0f` — an 8.192 km square map in metres at a 16 m tessellation frontier.
- `static constexpr float kTextureCycleMeters = 1.0f`, `kTextureUvScale = 1.0f / kTextureCycleMeters` — real-world texture coordinate scale: one texture cycle spans one metre in X/Y/Z for Open World 2D textures, SDF surface-following mapping, height-map displacement and the live 3D procedural tile coordinate (`q = worldPos * uvScale`). Other scenes keep their historical 0.01 (100 m) painter scale.
- `static constexpr float kPeakHeight = 512.0f`, `kTerrainAmplitude = 512.0f`, `kTerrainFrequency = 1.0f / 4096.0f`, `kTerrainOffset = -16.0f`, `kTerrainOctaves = 16`, `kTerrainGain = 0.5f` — realistic coastal relief in metres (the actual surface reaches ~450 m peaks and ~−15 m ocean).
- `static constexpr float kRidgeAmplitude = 160.0f`, `kRidgeFrequency = 1.0f / 900.0f`, `kRidgeOctaves = 5` — ridged erosion-mimic mountain detail.
- `static constexpr float kMinY = -256.0f`, `kMaxY = 1024.0f`, `kWaterLevel = 0.0f`, `kFlattenTargetOffset = 0.25f`, `kFlattenBiomeScale = 1.0f / 1400.0f`, `kFlattenBiomeThreshold = 0.52f`, `kFlattenBiomeBlend = 0.12f`, `kMapRootSize = kMapSize` — vertical clip/map root cube and biome flat-field settings.
- `static OpenWorldSurface::Parameters terrainParameters()` — builds the complete capped-cylinder fBM parameter block (amplitude/offset/frequency/octaves/gain, open-field flattening to 0 m + 0.25 m lift, ridged mountains with matching biome thresholds) used by Classic fBM Open World and the scale test; unchanged.
- `static FibonacciTerrainParameters fibonacciParameters()` — returns the independent default Fibonacci Curves block tuned for the same 8,192 m map, 16 m column sampling, 0 m water and shared flattening settings.

### `OpenWorldTerrainSettings` (`OpenWorldTerrainSettings.hpp`)

Per-Open-World-scene terrain selection and independent parameter ownership. Default construction selects `OpenWorldTerrainAlgorithm::ClassicFbm`, initializes `classicFbm` from `OpenWorldTerrainConfig::terrainParameters()` and `fibonacci` from `OpenWorldTerrainConfig::fibonacciParameters()`.
- Fields: `OpenWorldTerrainAlgorithm algorithm`; `OpenWorldSurface::Parameters classicFbm`; `FibonacciTerrainParameters fibonacci`.
- `void sanitize()` — clamps/repairs non-finite or out-of-range values in both blocks without altering valid defaults or crossing between blocks; `fibonacci` delegates to `FibonacciTerrainParameters::validated()`.
- `void readConfiguration(const geojson::Value& node)` / `geojson::Value writeConfiguration() const` — `.vkscene` `terrainConfiguration` JSON codec for `algorithm`, `classicFbm` and `fibonacci` blocks; read applies present fields over the current defaults then sanitizes.
- Editing `fibonacci` never changes `classicFbm` and vice versa; `FibonacciTerrainParameters`, `FibonacciCurveNetwork`, `FibonacciTerrainSurface`, `TerrainColumnGrid` and `OpenWorldTerrainAlgorithm` are documented in [`../terrain/API.md`](../../world/terrain/API.md).

### `OpenWorldLoader` (`OpenWorldLoader.hpp`)

Open World scene loader supporting two independently selectable terrain algorithms: the preserved Inigo Quilez fBM SDF (`OpenWorldSurface`, default) and the independent Fibonacci Curves generator (`FibonacciTerrainSurface`). Both construct over the same 8,192 m map box and 16 m column grid; the selected single surface object feeds the opaque terrain octree, the scene-local nine-layer forest heightmap and all height/SDF queries. The water layer is a coarse sea slab whose top is the selected water level; opaque terrain above the plane occludes it naturally and the water shader traces the terrain SDF for the refracted bed/depth. Derives from `SceneLoaderCallback` and `sceneforest::SceneForestLateBinding`. Classic fBM keeps the existing 512 m amplitude / 1/4096 frequency / −16 m offset / 16 octaves / 0.5 gain, capped-cylinder columns, biome-masked open-field flattening and ridged erosion-mimic mountains; Fibonacci default parameters are documented in [`../terrain/API.md`](../../world/terrain/API.md). Terrain, water and forest layers share an aligned 8,192 m root cube and the map box clips the columns.
- `static constexpr float kTileSize = 16.0f`, `kTiles = 512`, `kMapSize = 8192.0f`, `kHalfExtent = 4096.0f`, `kPeakHeight = 512.0f`, `kMinY = -256.0f`, `kMaxY = 1024.0f`, `kWaterLevel = 0.0f`, `kMapRootSize = 8192.0f` — aliases of `OpenWorldTerrainConfig` used for framing and the map box.
- `static constexpr float kTextureCycleMeters = OpenWorldTerrainConfig::kTextureCycleMeters`, `kTextureUvScale = OpenWorldTerrainConfig::kTextureUvScale` — real-world 1 m texture cycle aliases. Terrain and water stamps use `TriplanarMappingPainter(glm::vec2(kTextureUvScale))`, and the scene-local forest build sets `sceneforest::BuildSettings::treeUvScale = glm::vec2(kTextureUvScale)` so terrain, water, tree branches, height displacement and 3D procedural materials all share the same 1 m coordinate period.
- `static void stampWater(Octree& transparentLayer, const BoundingBox& mapBox, float waterLevel, float tileSize, Octree::OctreeNodeDataHandler& updateHandler, Octree::OctreeNodeDataHandler& deleteHandler, float marginTiles = 2.0f, float tileMultiplier = 4.0f)` — fills an already aligned/reset transparent layer with the inset sea slab (default two-tile inset, four-tile leaves; configurable from `.vkscene` `water`): top exactly `waterLevel`, bottom `mapBox.getMinY() * 0.5`, and four-tile (`4 * tileSize`, 64 m for Open World) leaves. Flat-plane water needs no finer xz lattice because terrain occlusion supplies the shoreline; the slab also avoids the zero-bias terrain-difference collapse on the shallow Classic fBM ocean (all water corners were non-negative: zero on the `y = 0` plane and terrain-excluded positive on the `y = -16` plane).
- `explicit OpenWorldLoader(foliage::FoliageSettings foliage = {}, std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {})` — snapshots the leaf-card settings and keeps the shared baked-tree cache used by the scene-local forest; terrain settings default to Classic fBM.
- `void setTerrainSettings(const OpenWorldTerrainSettings& settings)` / `const OpenWorldTerrainSettings& terrainSettings() const` — stores a sanitized per-scene algorithm + parameter snapshot (copied from `LoadOptions::openWorldTerrain` on the build thread).
- `void setSceneLayers(const std::vector<SceneLayerInfo>& layers) override` — records the positional indices of the nine biome-forest layers (`Cork Oak - Young` … `Pine - Old`) created from the `.vkscene` `dynamicLayers` declarations by `MyApp::ensureDocumentLayers()` (legacy fallback `ensureSceneForestLayers`).
- `std::vector<LayerImpostorBinding> layerImpostors() const` / `layerFoliage() const` — synchronous forest bindings when `VULKAN_TREE_SYNC_FOREST` finishes inside `loadScene()`.
- `std::shared_ptr<sceneforest::SceneForestBuild> takePendingSceneForest() override` — hands the still-running scene-local OpenWorld forest to `LocalScene`'s drain; the loader's destructor warns/cancels if the build was never taken.
- `void loadScene(...) override` — reads a sanitized copy of `terrainSettings_`; constructs the selected bounded surface (`OpenWorldSurface` from `classicFbm` with `mapBox`/`kTileSize`, or `FibonacciTerrainSurface` from `fibonacci` with `mapBox`/`fibonacci.columnSamplingResolution`) **before** clearing layer 0/1 so construction failure cannot leave cleared octrees. Aligns layer 0 (and water layer 1) to the 8,192 m root cube, clips the surface with a `BoxDistanceFunction` map boundary through `IntersectedDistanceFunction` (its tight box containment keeps the root at 8,192 m), stamps terrain (explicit `SimpleBrush(terrainBrushIndex_)` when `isValidBrush()` accepts it, otherwise `LandBrush`), and stamps the water layer with `stampWater(...)` at the selected config's water level (default 0) unless the document `water.enabled` is false; document `water.marginTiles`/`tileMultiplier` override the two-tile/four-tile defaults. Finally starts the scene-local `OpenWorldForest` build on the same selected `HeightFunction` surface and map box (32 m lattice; document `forest.enabled`/`fullDensity`/`treesPerFamily` override, default `memorySafeTreesPerFamily(5000)`, near-first from `cameraPose().position`, layer targets 3..11, root cube `(-4096, -256, -4096)` size 8,192 m) so tree trunks and sizes follow the rendered terrain. Logs the selected algorithm and the procedural/explicit terrain brushIndex.
- `void setTerrainBrushIndex(int brushIndex)` — optional explicit terrain brush/material index (default -1). Any `isValidBrush()` index is accepted, including negative MSB procedural indices; when valid, `loadScene()` stamps the terrain with `SimpleBrush(brushIndex)` instead of `LandBrush`, leaving Open World's default behaviour unchanged; `DynamicMaterialsLoader` uses this to select the procedural LandBrush across the open-world terrain.
- `SceneCameraPose cameraPose() const override` — ocean view across the 8.192 km map framed from `1.2 × kPeakHeight` with a 40,960 m far plane.

### `DynamicMaterialsLoader` (`DynamicMaterialsLoader.hpp`)

Thin `OpenWorldLoader` subclass for the `dynamic-materials` scene type: its constructor forwards the `foliage::FoliageSettings` snapshot and shared `BiomeTreeCache` to `OpenWorldLoader`, seeds `terrainBrushIndex` to `makeProceduralBrush(LAND_BRUSH_INDEX)` (MSB | 255, value -2147483393, base 255), and exposes `static OpenWorldTerrainSettings defaultTerrainSettings()` (Classic fBM defaults). `SceneLoaderFactory::create` then applies the active `.vkscene` `terrainConfiguration` and `terrainBrush` (including Fibonacci or an explicit brush) over those defaults; the live terrain panel remains Open World-only. It reuses the complete Open World real-world terrain, water, octree, camera and scene-local forest configuration while GPU LandBrush classification keeps the procedural MSB on every classified material. Display name is exactly **Dynamic Materials**.

### `LisbonLoader` (`LisbonLoader.hpp`)

Real-world Lisbon scene loader: a 40 x 50 km UTM 29N EU-DEM raster read through libgdal, the Tagus/Atlantic water volume, a scene-local biome forest and five named landmark layers; derives from `SceneLoaderCallback`.
- `static constexpr const char *kCristoReiLayerName = "Cristo Rei"`, `kBridgeLayerName = "Ponte 25 de Abril"`, `kCasteloLayerName = "Castelo de São Jorge"`, `kAquedutoLayerName = "Aqueduto das Águas Livres"`, `kPadraoLayerName = "Padrão dos Descobrimentos"`; `kCristoReiImpostorDistance = 1400`, `kBridgeImpostorDistance = 7000`, `kCasteloImpostorDistance = 2500`, `kAquedutoImpostorDistance = 5000`, `kPadraoImpostorDistance = 2000` — layer names and per-landmark far-billboard hand-off radii.
- `explicit LisbonLoader(const foliage::FoliageSettings& foliage = {}, std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {})` — snapshots the leaf-card settings and keeps the shared baked-tree cache used by the scene forest.
- `void setSceneLayers(const std::vector<SceneLayerInfo>& layers) override` — records the positional indices of the five named landmark layers and the nine biome-forest layers (`Cork Oak - Young` … `Pine - Old`). `MyApp` appends the landmarks first (ids 12..16) and the forest last (ids 3..11), so the raymarch root list has a contiguous forest tail for visibility trimming.
- `void loadScene(...) override` — opens the 16 staged EU-DEM zips one by one through GDAL `/vsizip/`, mosaics them, warps the mosaic to UTM 29N at 125 m (320x400; the zips are the only source), builds `SatelliteDistance`, loads `assets/osm/forest/lisbon_forest.geojson` into a 100 m `ForestMask` and `assets/osm/water/lisbon_water.geojson` through `OsmWaterAreas` (lakes plus buffered rivers above 1 m DEM height), stamps layer 0 with `LisbonBrush` (mapped woodland as `Ground_Forest_003`, every other node falling back to the per-vertex LandBrush classifier), and stamps the extracted lakes/rivers into layer 1 on 8 m stamp tiles with `InlandWaterStamp`/`SimpleBrush(1)` (lakes to their highest shore sample, rivers to the highest terrain sample across the ribbon; layer 0 is left uncut); then cuts the Alcântara aqueduct trench through the terrain with the same brush; layer 1 is a solid map-box slab from the −200 m seabed to the y=0 water surface (the terrain occludes it over land). It then stamps the five landmark models at their documented UTM coordinates/bearings into the named layers, using no-op chunk collectors. Each landmark gets a `LayerImpostor` baked from the same canonical solids, one instance, `sway=0` and its own impostor distance. Finally it starts a `sceneforest::SceneForestBuild` (near-first from `cameraPose().position`) that requests up to 13,100 trees per family (39,300 total; the authored default is clamped by `memorySafeTreesPerFamily()`) on the 32 m mapped-woodland lattice inside the same OSM woodland mask into layers 3..11 and stamps them; the DEM raster and the OSM `ForestMask` are heap/shared-owned because the job outlives `loadScene()`. The near/far assets reach the scene in two ways: a build that already finished inside `loadScene()` is attached through `layerImpostors()`/`layerFoliage()`, and a still-running build is handed over by `takePendingSceneForest()` (derives from `sceneforest::SceneForestLateBinding`) so `LocalScene`'s drain attaches each unit. `VULKAN_TREE_SYNC_FOREST` restores the historical blocking build. The forest and landmark layers keep their Render and Impostor gates on, so the near/far hand-off engages. A scene switch reuses the cached models instead of re-baking them.
- `SceneCameraPose cameraPose() const override` — from north of the Cristo Rei cliff looking south-west over the Tagus, bridge and monuments; far plane 80 km.

- `assets/osm/forest/lisbon_forest.geojson` — OSM woodland extract produced by `scripts/fetch_osm_forest.py --site lisbon` (ODbL); loaded by `src/world/landmarks/infrastructure/OsmForestAreas` as the placement mask.
- `assets/osm/water/lisbon_water.geojson` — OSM lakes/reservoirs/riverbanks and river/stream/canal extract produced by `scripts/fetch_osm_water.py --site lisbon` (ODbL); loaded by `src/world/landmarks/infrastructure/OsmWaterAreas` and painted by `LisbonBrush`.
- Landmark model signatures (`CristoReiModel`, `Ponte25AbrilModel`, `CasteloSaoJorgeModel`, `AquedutoAguasLivresModel`, `PadraoDescobrimentosModel`) live in [src/world/API.md](../models/API.md).

### `MadeiraLoader` (`MadeiraLoader.hpp`)

Madeira archipelago scene: Madeira, the Desertas and Porto Santo, derived from `SceneLoaderCallback`.
- `explicit MadeiraLoader(const foliage::FoliageSettings& foliage = {}, std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {})` — snapshots the leaf-card settings and keeps the shared baked-tree cache used by the scene forest.
- `void setSceneLayers(const std::vector<SceneLayerInfo>& layers) override` — records the positional indices of the nine biome-forest layers.
- `void loadScene(...) override` — discovers `assets/osm/heightmaps/madeira/*.tif` (three Copernicus GLO-30 DSM tiles), passes them to `SatelliteDistance` with the UTM 28N target (`EPSG:32628`) at 200 m, loads `assets/osm/forest/madeira_forest.geojson` into a 100 m `ForestMask` and `assets/osm/water/madeira_water.geojson` through `OsmWaterAreas` (reservoirs plus buffered rivers/streams/levadas above 1 m DEM height), stamps layer 0 with the 112 x 88 km heightfield using `MadeiraBrush` (mapped woodland as `Forest_Floor_004`, every other node falling back to LandBrush), stamps layer 1 with the Atlantic slab from −300 m to y=0, then stamps the extracted lakes/rivers into layer 1 on 8 m stamp tiles with `InlandWaterStamp`/`SimpleBrush(1)` (layer 0 is left uncut). Then a `sceneforest::SceneForestBuild` places groves inside the same mapped woodland (up to 13,100 trees per family, 39,300 total before the `memorySafeTreesPerFamily()` host-memory clamp, one candidate per 32 m woodland cell, quota-weighted by the local OSM cover, unless `VULKAN_TREES_PER_FAMILY` overrides) into layers 3..11 and stamps them, near-first from `cameraPose().position`. The DEM raster and the mask are shared-owned because the job outlives `loadScene()`; a build that already finished is attached through `layerImpostors()`/`layerFoliage()`, and a still-running build is handed over by `takePendingSceneForest()` (derives from `sceneforest::SceneForestLateBinding`) to `LocalScene`'s drain. `VULKAN_TREE_SYNC_FOREST` restores the historical blocking build.
- `SceneCameraPose cameraPose() const override` — 52 km south of Funchal at 3.2 km altitude looking north; far plane 180 km.
- `static std::vector<std::string> heightmapSources()` (private) — resolves `assets/osm/heightmaps/madeira`, `bin/assets/osm/heightmaps/madeira` or `../assets/osm/heightmaps/madeira` and returns the sorted GeoTIFFs.
- `src/world/scenes/MadeiraGeoreference.hpp` — UTM 28N centre `(333000, 3626500)`, 112 x 88 km crop, 560 x 440 at 200 m, elevation −200…2000 m, map root 131,072 m and `utmToWorld`.
- Data: `assets/osm/heightmaps/madeira/N32W018.tif`, `N32W017.tif`, `N33W017.tif` (downloaded by `scripts/fetch_madeira_dem.sh`), `assets/osm/forest/madeira_forest.geojson` (downloaded by `scripts/fetch_osm_forest.py --site madeira`) and `assets/osm/water/madeira_water.geojson` (downloaded by `scripts/fetch_osm_water.py --site madeira`).

### `DesertLoader` (`DesertLoader.hpp`)

Procedural desert biome scene (`scene::kDesertType = "desert"`), deriving from `SceneLoaderCallback`.
- `static constexpr float kHalfExtent = 800.0f`, `kMinY = -64.0f`, `kMaxY = 192.0f`, `kTileSize = 16.0f`, `kRootSize = 2048.0f`, `kRootMinY = -512.0f`; `static constexpr int kDefaultPlantsPerLayer = 10`; `static constexpr size_t kPlantLayerCount = plantbiome::kPlantFamilyCount * plantbiome::kPlantGenerations` (8) — map/root framing and population defaults.
- `DesertLoader() = default`; `DesertLoader(foliage::FoliageSettings foliageSettings, std::shared_ptr<PlantCache> plantCache = {})` — snapshots the leaf-card settings and keeps the app-owned plant model cache.
- `void setSceneLayers(const std::vector<SceneLayerInfo>& layers) override` — records the positional indices of the eight named plant layers (`Saguaro Cactus - Young` … `Desert Sunflower - Mature`), created from the `.vkscene` `dynamicLayers` declarations with reserved ids 17..24 before the content load (legacy fallback `MyApp::ensureDesertPlantLayers`).
- `void loadScene(...) override` — rebases layer 0 and the plant octrees to the map root cube; stamps a `DesertDuneSurface` heightfield (Perlin dunes with a flattened central showcase basin) clipped to the map box with `SimpleBrush(8)`; stamps `rocks.count` (document override, default nine) `RockChopDistanceEffect` ellipsoid outcrops on a Fibonacci disc with `SimpleBrush(15)`; then, unless `VULKAN_NO_PLANTS` or document `plants.enabled: false` disables them, builds/fetches the eight `PlantCache` models and places `VULKAN_PLANTS_PER_LAYER` or document `plants.perLayer` (clamped 0..64, default 10) spots per layer: two golden-angle showcase rings south of the origin plus a Fibonacci-disc scatter filtered by map bounds, rock exclusion, slope (`normal.y >= 0.86`), height band and 13 m minimum spacing. Each spot stamps one whole-plant capsule union (`TreeHandler::applyToOctree`, material 82) with the uniform scale from `treeimpostor::makeInstances`; each layer gets one `LayerImpostor` (shared atlas, `impostorDistance = 65 m`) and one `LayerFoliage` (shared card template, layer tint, transforms). Returns the bindings through `layerImpostors()`/`layerFoliage()`.
- `SceneCameraPose cameraPose() const override` — eye `(0, 37, -180)` looking along -Z across the showcase ring, far plane 4096 m. The origin stays behind the camera so the editor's default brush preview box does not block the view.
- Logs `[DesertPlants] <layer>: <instances> instances, <nodes> nodes, <capsules> capsules, <clusters> clusters, <pattern>, height <m> m` per layer and `[DesertPlants] 80 instances across 4 families x 2 generations ...` for the default.

### `PlantCache` (`PlantCache.hpp`)

App-owned cache of the eight baked desert plant models, mirroring `BiomeTreeCache`.
- `static constexpr size_t kLayerCount = plantbiome::kPlantFamilyCount * plantbiome::kPlantGenerations` — 8 models (4 families × 2 generations).
- `using ModelSet = std::array<sceneforest::BiomeTreeModel, kLayerCount>` — `tree` (`TreeHandler`), `atlas` (`LayerImpostorAtlas`), `seedBase`, `worldHeight` from `plantbiome::plantInfo`.
- `std::shared_ptr<const ModelSet> getOrBuild(const char* logName = "PlantCache")` — thread-safe lazy build: `plantbiome::generatePlant`, then `treeimpostor::bakeAtlas(*handler, seed, info.stemColor, info.foliageTint * defaultFamilyTint(info.cardFamily), info.leafCellBase)`. Up to `VULKAN_PLANT_BAKE_UNITS` (default 4) workers bake concurrently; returns null if any model failed so a later call retries.
- `bool ready() const` — true once the model set is cached.
- Printed logs: `[PlantCache] plant model cache build (<units> units)`, one `[PlantCache] <layer>: <nodes> nodes, <capsules> capsules, <clusters> clusters, model+atlas <s> s` line per unit and `[PlantCache] 8 desert plant models cached in <s> s`.

### `LightingTestLoader` (`LightingTestLoader.hpp`)

Dedicated ray-marched lighting scene (`scene::kLightingTestType`).
- `void loadScene(...) override` — reads the document `sceneConfiguration.rootHalfExtent`/`tileSize`/`objects`: box (min/max or centre/halfExtents), sphere (`radius`), capsule (`a`/`b`/`radius`), cylinder (halfExtents) and torus (`radius`/`normalizedRadii`) entries with per-object brush (`kind: simple|procedural` + index/base), rotation and `tileSize`; stamps the authored ground slab, sphere, boxes, capsule, cylinder and torus. Synthetic loads without a document use the matching built-in fallback layout.
- `SceneCameraPose cameraPose() const override` — `(0, 320, 980)` looking at the origin with a 8000 m far plane.
- Lights are **not** created here: `MyApp`/`SceneManager` applies `applySceneLightPreset(lights, *document)` from the `.vkscene` (built-in: Key Sun + Red Key, Green Rim, Blue Top, Warm Low and Cyan Side point lights; `VULKAN_LIGHT_PROFILE`/`VULKAN_LIGHT_COUNT` benchmark overrides still apply). All runtime control is the normal Light widget; there is no test-only lighting path.

### `TestShapeMaterials` (`TestShapeMaterials.hpp`, `.cpp`)

Per-role Test-scene material catalogue shared by the widget, loader and app.
- `inline constexpr int kNoTestMaterialOverride = 0x7fffffff` — sentinel meaning "keep the shape's authored/default brush"; outside any material or negative procedural range.
- `struct TestShapeMaterialRole { const char* label; int defaultBrush; }` — one material role (e.g. `Material A (Grass blend)` default 3, `Material B (Sand blend)` default 8).
- `int testShapeMaterialRoleCount(TestShape shape)` — 0 for video shapes (`VideoCube`, `VideoSphere1..3`, `VideoCube1..3`), 2 for `GrassSandSphere`/`CompositeBlend`, otherwise 1.
- `TestShapeMaterialRole testShapeMaterialRole(TestShape shape, int role)` — role descriptor; out-of-range roles return `{"Main texture", 7}`.

### `TestSceneLoader` (`TestSceneLoader.hpp`)

Test-object loader; in single-shape mode it clears the target layers and stamps exactly one `TestShape` at the origin. Derives from `SceneLoaderCallback` and `TestObjectCatalog`.
- `void setSelectedShape(TestShape shape)` — selects the shape.
- `void setTextConfig(const TestTextConfig& config)` / `const TestTextConfig& textConfig() const` — single-glyph inputs for `TestShape::Text` (and the font path used by `TestShape::RevolveX`), forwarded to `TestObjectCatalog`.
- `void setMaterialBrushes(const std::array<int, 2>& brushes)` / `const std::array<int, 2>& materialBrushes() const` — per-role loaded or procedural material overrides forwarded to `TestObjectCatalog` during `loadScene()`.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — rebases the octree root and stamps the selected shape.
- `SceneCameraPose cameraPose() const override` — per-shape framing from `TestScene::cameraPose(shape, textConfig)`.

### `TestScene` (`TestScene.hpp`)

One selected `TestShape` rendered at the world origin.
- `explicit TestScene(TestShape shape = TestShape::Cube)` — construction (Cube is the default/first Test shape).
- `TestShape shape() const` / `void setShape(TestShape shape)` — selected shape.
- `static SceneCameraPose cameraPose(TestShape shape, const TestTextConfig& text = TestTextConfig{})` — per-shape framing pose (Cube uses a centred three-quarter view of all three faces; swept octahedron, rock and trees have taller/wider frames; Text frames the requested glyph dimensions).

### `TestObjectCatalog` (`TestObjectCatalog.hpp`)

Data/helper base (not a `SceneLoaderCallback`) that stamps catalogue shapes into octrees, inherited by `MainSceneLoader` and `TestSceneLoader` (the Test loader stamps the selected entry).
- `static constexpr float kEffectBrightness = 0.0f`, `kEffectContrast = 1.0f`; `inline static const glm::vec3 kEffectOffset{0.0f}` — identity effect parameters.
- `Simplifier simplifier = Simplifier(0.05f)` — tessellation simplifier.
- `int videoBrushIndex = -1` / `void setVideoBrushIndex(int index)` — first dedicated Normal-blended VideoSphere material (slot 0); negative skips the video sphere entries with an explicit error. `TestShape::VideoSphere1`/`VideoSphere2`/`VideoSphere3` and `VideoCube1`/`VideoCube2`/`VideoCube3` select `videoBrushIndex + 0/1/2`, one per reserved video slot; none stamp octree geometry. The original `TestShape::VideoCube` is also analytic now (128 m box, origin, Screen-blended material) and stamps no geometry. `VideoRenderer`'s displaced-SDF raymarch pass draws every video shape with one triplanar colour repeat per its material Spatial Scale and the Albedo-derived height field.
- `int sdfGivenBrushIndex = -1` / `void setSdfGivenBrushIndex(int index)` — material for the SdfGiven-coordinate cube.
- `int textureMixerBrushIndex = -1` / `void setTextureMixerBrushIndex(int index)` — brush index bound to the shared 50/50 Grass/Sand `TextureMaterialMixer`, used by `TestShape::GrassSandSphere` and `TestShape::CompositeBlend`.
- `std::array<int, 2> materialBrushes{kNoTestMaterialOverride, kNoTestMaterialOverride}` / `void setMaterialBrushes(const std::array<int, 2>& brushes)` / `int materialBrush(int role, int defaultBrush) const` — per-role loaded or procedural brush overrides; `materialBrush()` returns the override when set, else `defaultBrush`. Every `SimpleBrush`, tree-handler bark, `SvgBrush`, pattern and SDF material in the catalogue uses this helper.
- `tree::TreeParameters treeParams` / `void setTreeParams(const tree::TreeParameters& params)` — live tree inputs (test scene only).
- `TestTextConfig testText` / `void setTextConfig(const TestTextConfig& config)` — live single-glyph inputs (`TestShape::Text`); `RevolveX` also uses `testText.fontPath`.
- `void applyTextGlyph(const glm::vec3& center, Octree& opaqueLayer, Octree::OctreeNodeDataHandler& opaqueUpdateHandler, Octree::OctreeNodeDataHandler& opaqueDeleteHandler)` — shapes the configured character with HarfBuzz, extracts its outline through FreeType, builds one `text::GlyphDistanceFunction` with the requested world height/width/depth and stamps it into the octree.
- `void applyRevolveX(const glm::vec3& center, Octree& opaqueLayer, Octree::OctreeNodeDataHandler& opaqueUpdateHandler, Octree::OctreeNodeDataHandler& opaqueDeleteHandler)` — shapes the glyph `X`, wraps its finalized outline in `text::GlyphProfile2D`, maps the glyph box onto the 128 m catalogue cell and stamps a `RevolveDistanceFunction` around local Y.
- The analytic `TestShape` cases stamp `RevolvedVesicaDistanceFunction`, `TriangularPrismDistanceFunction`, `HexagonalPrismDistanceFunction`, `CappedTorusDistanceFunction` and `ChainLinkDistanceFunction`; `Prism3`..`Prism10` each stamp one `PrismDistanceFunction` with `sides = 3..10`, radius 1, halfDepth 1 on the 128 m catalogue cell (keeping the earlier triangular/hexagonal shapes unchanged). `TestShape::Twist` stamps a 96 m cube twisted 180° over its height.
- `TestObjectCatalog() = default` / `~TestObjectCatalog() = default` — construction/destruction.
- `inline static const glm::vec3 kObjectSize{128.0f, 128.0f, 128.0f}`, `kObjectMargin{32.0f, 32.0f, 32.0f}`, `kObjectGridOrigin{0.0f, 256.0f, 0.0f}`; `static constexpr int kTileSize = 8` — grid constants.
- `glm::vec3 getCenter(TestShape shape, const glm::vec3& testObjectOrigin, const glm::vec3& size, const glm::vec3& margin)` — grid placement (4 per row along X, rows along Z, a new Y layer every 16 entries).
- `void applyTestObjectAt(TestShape shape, const glm::vec3& center, Octree& opaqueLayer, Octree::OctreeNodeDataHandler& opaqueUpdateHandler, Octree::OctreeNodeDataHandler& opaqueDeleteHandler, Octree& videoLayer, Octree::OctreeNodeDataHandler& videoUpdateHandler, Octree::OctreeNodeDataHandler& videoDeleteHandler)` — stamps one catalogue entry at `center`, including the revolved text `X`, revolved vesica, triangular/hexagonal prisms, generic N-sided prisms `Prism3`..`Prism10`, capped torus, chain link and twisted-cube `Twist` entries.
- `void applyTestObject(TestShape shape, Octree& opaqueLayer, Octree::OctreeNodeDataHandler& opaqueUpdateHandler, Octree::OctreeNodeDataHandler& opaqueDeleteHandler, Octree& videoLayer, Octree::OctreeNodeDataHandler& videoUpdateHandler, Octree::OctreeNodeDataHandler& videoDeleteHandler)` — stamps one entry at its catalogue grid position.
- `void applySelectedShape(TestShape shape, Octree& opaqueLayer, Octree::OctreeNodeDataHandler& opaqueUpdateHandler, Octree::OctreeNodeDataHandler& opaqueDeleteHandler, Octree& videoLayer, Octree::OctreeNodeDataHandler& videoUpdateHandler, Octree::OctreeNodeDataHandler& videoDeleteHandler)` — clears the target layer(s) and stamps exactly one shape at the origin.

### `MusicScene` (`MusicScene.hpp`)

Layout of the music-reactive capsule scene.
- `static constexpr int kCapsuleCount = 7`, `kPatternCount = 9` — capsule and pattern-slot counts.
- `struct Capsule` — `glm::vec3 a`, `b`; `float radius = 24.0f`; `int pattern = 1`.
- `static const std::array<Capsule, kCapsuleCount>& capsules()` — fixed capsule layout.
- `static SceneCameraPose cameraPose()` — framing pose.

### `SdfMaterialTestLoader` (`SdfMaterialTestLoader.hpp`)

Dedicated universal procedural SDF material validation scene (`scene::kSdfMaterialTestType = "sdf-materials"`, display **SDF Materials**), deriving from `SceneLoaderCallback`. Builds nine world-space test pads in a 3x3 grid of 1024 m half-extent root cube (spacing 215 m): brick wall/floor (base 57), pebble ground (49), geological rock slab + boulder (7), grass/soil pad + mound (3), snow pad + drifts (9), wet mud/rocky mud/wet pebble (70/48/72), mixed four-quadrant composition (brick/pebbles/grass/mud), repetition stress slab/wall (57) and chunk/LOD rock pad (7). Each pad is stamped with `makeProceduralBrush(base)` through the standard octree operations/log labels (`sdf material test: <label> (base N)`). `VULKAN_SDF_MATERIALS_TEST=0..8` (or `VULKAN_SDF_MATERIAL_TEST=0..8`) selects/frames a pad; `VULKAN_SDF_MATERIAL_SCENE=1` selects the scene; `VULKAN_GENERATE_SCENE=sdf-materials|sdf` works in headless generation. `MyApp` enables `displacementEnabled` for the scene unless `VULKAN_DISPLACEMENT=0`. `SdfMaterialTestLoader::cameraPose()` returns the per-pad or overview pose with far plane 8000 m; the document supplies `rootHalfExtent`, `tileSize`, `gridSpacing`, `padCount`, `padCamera` (offset/yaw/pitch) and the top-level `objects` pads (shape, transforms, brush base/index, label).

### `RealismTestLoader` (`RealismTestLoader.hpp`)

Dedicated visual-realism comparison scene (`scene::kRealismTestType = "realism"`, display **Realism Test**), deriving from `SceneLoaderCallback`. Builds one 1024 m root cube with a loaded-material (default) or optional procedural (`VULKAN_REALISM_PROCEDURAL=1`) composition: basin bed and tilted sand beach crossing the water plane; a real water layer in `octrees[1]` with top at y=0 (for whitecap/shore contact foam and refracted water-column depth); wet mud bar and wet rocks/pebbles at the waterline; a three-layer rock formation plus boulders; a soil/gravel/grass pad with embedded pebbles and root capsules; flat snow, a tilted snow slab, a tilted bare rock slab and a snow drift; an imperfect brick wall on a stone plinth; and two distant rock pillars for atmospheric perspective. Log labels use `realism test: <label> (base N)`. `VULKAN_REALISM_TEST=1` selects the scene at startup, `VULKAN_GENERATE_SCENE=realism` generates it headlessly, and `VULKAN_REALISM_VIEW=0..3` selects the overview, shoreline, masonry or snow/wet camera pose (far plane 8000 m). `applySceneLightPreset(lights, *document)` supplies the neutral daylight key plus cool fill; the document `objects` drive the shapes/materials/layers (including tapered capsule `radiusA`/`radiusB`) and `sceneConfiguration.views` provides the named camera poses.

### `MusicSceneLoader` (`MusicSceneLoader.hpp`)

`SceneLoaderCallback` that stamps the `MusicScene` capsule layout; pattern materials are configured by `MyApp` before the build.
- `void setPatternMaterialBase(size_t base)` — first pattern material slot.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — rebases layer 0 and stamps the document `objects` capsules (`a`, `b`, `radius`, `pattern`; built-in fallback: seven `MusicScene` capsules) into the document pattern material base + `(pattern - 1) % MusicScene::kPatternCount` slots.
- `SceneCameraPose cameraPose() const override` — `MusicScene::cameraPose()`.

### `PatternTestLoader` (`PatternTestLoader.hpp`)

Focused deterministic scene for secondary-SDF displacement: a neutral slab and fourteen swept directional spheres. Derives from `SceneLoaderCallback`.
- `void setPatternMaterialBase(size_t base)` — first pattern material slot.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — reads `tileSize`, `slabBrush`, `gridColumns`, `gridSpacingX/Z`, `sweptSphereScale`, `patternCount` (clamped 1..14) and `sweptSphereBrushBase` (`"pattern"` or numeric base); stamps the slab and swept spheres in a centred grid from those values.
- `SceneCameraPose cameraPose() const override` — framing pose.

### `BlendTestLoader` (`BlendTestLoader.hpp`)

Focused acceptance scene for smooth secondary-SDF blending: five primary spheres on five adjacent pattern cells with blend 0/0.25/0.5/0.75/1 materials. Derives from `SceneLoaderCallback`.
- `void setPatternMaterialBase(size_t base)` — first pattern material slot; the loader uses slots 8..12.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — reads `tileSize`, `slabBrush`, `repeat`, `primaryRadius` and `patternMaterialBaseSlot`; stamps the ground slab and five spheres. `blendValues` records the five blend factors used by `SceneMaterialOverrides::applyBlendTest()` (enabled with `VULKAN_BLEND_TEST=1`, env overrides supported).
- `SceneCameraPose cameraPose() const override` — framing pose.

### `DisplacementTestLoader` (`DisplacementTestLoader.hpp`)

Minimal deterministic scene for true-displacement tests: a flat slab plus a sphere on mapping-enabled material 7. Derives from `SceneLoaderCallback`.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — stamps the slab and sphere.
- `SceneCameraPose cameraPose() const override` — close view from the -X side.

### `VisibilityTestLoader` (`VisibilityTestLoader.hpp`)

Deterministic ray-visibility/opacity validation scene selected by `VULKAN_VISIBILITY_TEST=1` or by loading `visibility-test.vkscene`. Derives from `SceneLoaderCallback`.
- `static int alphaMaterialIndex()` — last source triple index when the conditional VisibilityTest triple is present, otherwise `-1` (never an unrelated last texture).
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — resets the solid/water roots to the document `rootHalfExtent` cube (default 1024 m half-extent) and stamps the document top-level `objects` (shape `box`, min/max, `alpha` or numeric `index` brush, label) or built-in fallback backdrop/three alpha plates/posts at the document/fallback `tileSize`. `alphaMaterial` numeric override or `alphaMaterialIndex()` selects the alpha material (with a warning and opaque material 7 fallback when unavailable). `optionalWater: true` or `VULKAN_VISIBILITY_TEST_WATER=1` adds a horizontal water-root slab (top at y=0) behind the plates, using the transparent layer's handlers.
- `SceneCameraPose cameraPose() const override` — `(0,0,520)` looking along -Z at the stacked plates; with optional water, the document `waterCamera` pose or `(0,300,520)` pitched -25° looks down through the alpha plates onto the water top face.
- `sceneTextureTriples()` appends `assets/textures/VisibilityTest/COLOR.png` plus neutral Sand_007 N/H/R/AO maps as the last source triple when `VULKAN_VISIBILITY_TEST` is set or `VULKAN_SCENE` points at a `.vkscene` document whose `sceneType` is `visibility-test`; existing source indices `[0,113)` stay stable. `kVisibilityTestType = "visibility-test"` is registered in `SceneTypeRegistry::builtins()`.

### `InfiniteTerrainListener` (`InfiniteTerrainListener.hpp`)

Camera-following terrain for the procedural Main scene; derives from `IEventHandler`. Records a pending camera position in `onEvent()` and stamps one heightmap volume in `applyPending()` after submission (coverage radius horizontally, the map ball's radius vertically, so peaks are not clipped at the streaming frontier).
- `InfiniteTerrainListener(Octree& opaqueLayer, Octree::OctreeNodeDataHandler updateHandler, Octree::OctreeNodeDataHandler deleteHandler, Settings& settings, const BoundingSphere& mapBoundingVolume, float tileSize, float height)` — binds the opaque octree, handlers, settings and the initial spherical map volume (its top supplies the occupancy-probe ray origin, its radius the live volume's vertical extent, and its centre the plane the live volume is centred on).
- `void onEvent(const EventPtr& event) override` — records the camera-move request.
- `void setLayerHandlers(Octree::OctreeNodeDataHandler updateHandler, Octree::OctreeNodeDataHandler deleteHandler)` — rebinds the captured collectors after a tab switch.
- `bool hasPending() const` — pending request state.
- `Octree& opaqueLayer() const` — target octree.
- `bool applyPending()` — generates one heightmap volume around the pending camera position when the frontier is empty; true when octree content was applied.
- `HeightMapDistanceFunction& heightMapFunction()` / `const HeightMapDistanceFunction& heightMapFunction() const` — the exact height field shared with the initial Main map.

### `SceneManager` (`SceneManager.hpp`)

Owns the dynamic scene documents and their cameras, the deferred tab/content request queue and the background content build; it contains no Vulkan calls.
- `SceneManager(SceneTypeRegistry& registry, Camera& liveCamera, World*& liveWorld)` / `~SceneManager()` — binds the registry and the live camera/world references; the destructor joins the builder.
- `SceneManager(const SceneManager&) = delete` / `SceneManager& operator=(const SceneManager&) = delete` — no copying.
- `void setHost(SceneHost* host)` / `SceneHost* host() const` — application-side hook owner.
- `void createInitialTab()` — starts the default empty tab and binds it to the live camera/world.
- `void stopPools()` — joins the content builder and stops every tab's CPU pools; terminal (thread pools cannot restart), only for shutdown or the device-lost path.
- `size_t tabCount() const` — number of open scene tabs.
- `SceneTab* tabAt(size_t index)` / `const SceneTab* tabAt(size_t index) const` — tab by position.
- `size_t activeIndex() const` — active tab position.
- `SceneTab& activeTab()` / `const SceneTab& activeTab() const` — active scene document.
- `World& activeWorld()` / `Camera& activeCamera()` — live references mirrored from the active tab.
- `const SceneType* typeFor(const SceneTab& tab) const` — registered type that produced a tab.
- `const SceneType* activeType() const` — registered type of the active tab.
- `void requestSwitch(size_t index)` — defer a tab switch.
- `void requestClose(size_t index)` — defer closing a tab.
- `void requestNewTab(const std::string& typeId, const LoadOptions& options, bool generate)` — defer creating a tab.
- `void requestGenerate(const std::string& typeId, const LoadOptions& options)` — defer (re)generating a tab's content.
- `void requestLoadFile(std::string path)` — defer loading a `.vkscene` scene document (parsed/validated and built through its `sceneType` builder, applying document camera/lights/layer declarations/configuration/weather profile) or a legacy binary `.scene` V1–V9 bundle through `LocalScene::load()`.
- `void requestTestShape(TestShape shape)` — rebuilds the active Test tab with the selected shape, forwarding the tab's tree, text and material-brush inputs; ignored for other types and deferred while content is busy.
- `void requestTestShape(TestShape shape, const tree::TreeParameters& treeParams)` — same, snapshotting the tree inputs for the rebuild.
- `void requestTestShape(TestShape shape, const tree::TreeParameters& treeParams, const TestTextConfig& testText)` — same, also snapshotting the single-glyph text inputs.
- `void requestTestShape(TestShape shape, const tree::TreeParameters& treeParams, const TestTextConfig& testText, const std::array<int, 2>& materialBrushes)` — same, also snapshotting the per-role loaded/procedural material picks; the values are copied into the tab and `LoadOptions::testMaterialBrushes`.
- `void setActiveTreeParams(const tree::TreeParameters& treeParams)` — stores live tree inputs on the active Test tab without rebuilding.
- `void setActiveTestTextConfig(const TestTextConfig& testText)` — stores live text-glyph inputs on the active Test tab without rebuilding.
- `void setActiveOpenWorldTerrain(const OpenWorldTerrainSettings& settings)` — stores a sanitized Open World terrain algorithm/parameter snapshot on the active tab; ignored unless the active type is exactly `kOpenWorldType`. `startLoad()` overrides `options.openWorldTerrain` from the tab snapshot for Open World builds, so per-tab settings survive menu/programmatic regeneration and tab switches.
- `void setCameraPoseOverride(bool enabled)` — an explicit `VULKAN_CAMERA` pose wins over loader-provided poses.
- `void resetActiveCameraToInitial()` — restores the active tab's `initialCamera()` position/orientation in both the live camera and the tab copy; projection, far plane and speed settings stay.
- `bool contentLoading() const` — content build thread active.
- `bool contentReady() const` — active tab content is ready.
- `bool contentBusy() const` — loading or another blocking application-side job is in progress.
- `const std::string& contentError() const` — last content error.
- `bool contentIsFile() const` — active content came from a file.
- `const std::string& contentPath() const` — file path of file-backed content.
- `float contentElapsedSeconds() const` — elapsed content-build time.
- `bool takeLoadedSettings(Settings& out)` — transfers the `Settings` block written by a file load to the host.
- `void poll()` — main-thread pump: consumes finished builds and deferred requests after present, never during a frame.

### `SceneHost` (`SceneHost.hpp`)

Application-side hooks implemented by `MyApp`; the host owns Vulkan/GPU state and renderer wiring.
- `virtual ~SceneHost() = default` — polymorphic destruction.
- `virtual void prepareContentLoad(SceneTab& tab) = 0` — main thread, before a build: quiesce/evict GPU state and prepare layer handlers for the tab being rebuilt.
- `virtual void prepareLoadOptions(LoadOptions& options) = 0` — main thread: fill material indices/options for the loader factory.
- `virtual LoadContext makeLoadContext(SceneTab& tab) = 0` — main thread: snapshot per-layer handlers and current settings.
- `virtual void contentLoadFinished(SceneTab& tab, bool ok) = 0` — main thread, after the build joined: finalize GPU/CPU wiring.
- `virtual void prepareTabSwitch(SceneTab& from, SceneTab& to) = 0` — main thread: evict the outgoing tab's GPU state.
- `virtual void finishTabSwitch(SceneTab& to) = 0` — main thread: rebind and re-emit the incoming tab.
- `virtual bool gpuBusy() const` — extra application-side work that must block tab/content requests; default `false`.
- `virtual void tabCreated(SceneTab&)` — notification hook; default empty. `MyApp` installs the app-global tree layers into the new tab here (and again after `finishTabSwitch`/file loads) only when the tab's effective `globalForest` flag is true (the loaded `.vkscene` document overrides the registry `SceneType` flags); document-declared non-global layers are installed in `prepareContentLoad()` by `ensureDocumentLayers()`.
- `virtual void tabAboutToClose(SceneTab&)` — notification hook; default empty.

### `SceneTab` (`SceneTab.hpp`)

One independently owned scene document: CPU octrees/chunk state, persisted camera, source loader and the procedural type that produced it; copy-disabled.
- `SceneTab(std::string typeId, std::string name, std::unique_ptr<World> world, const Camera& camera)` / `~SceneTab()` — takes ownership of the world and copies the camera.
- `SceneTab(const SceneTab&) = delete` / `SceneTab& operator=(const SceneTab&) = delete` — no copying.
- `World& world()` / `const World& world() const` — owned world.
- `Camera& camera()` / `const Camera& camera() const` — persisted camera.
- `const Camera& initialCamera() const` / `void setInitialCamera(const Camera& camera)` — pose captured when the tab's scene was first framed; `SceneManager` refreshes it when a loader camera pose is applied and the camera widget's Reset Camera restores it.
- `const std::string& typeId() const` / `void setTypeId(std::string typeId)` — registered scene type id.
- `const std::string& name() const` / `void setName(std::string name)` — tab display name.
- `TestShape testShape() const` / `void setTestShape(TestShape shape)` — selected test shape.
- `const tree::TreeParameters& treeParams() const` / `void setTreeParams(const tree::TreeParameters& params)` — tree-generation inputs.
- `const TestTextConfig& testTextConfig() const` / `void setTestTextConfig(const TestTextConfig& config)` — single-glyph inputs for TestShape::Text.
- `const std::array<int, 2>& testMaterialBrushes() const` / `void setTestMaterialBrushes(const std::array<int, 2>& brushes)` — per-role Test-scene material overrides, default `{kNoTestMaterialOverride, kNoTestMaterialOverride}`.
- `const OpenWorldTerrainSettings& openWorldTerrain() const` / `void setOpenWorldTerrain(const OpenWorldTerrainSettings& settings)` — per-tab Open World terrain algorithm and independent fBM/Fibonacci parameter blocks (defaults to Classic fBM; new Open World tabs initialize this from the `.vkscene` `terrainConfiguration`, each tab owns its own mutable snapshot).
- `const std::shared_ptr<const SceneDocument>& document() const` / `void setDocument(std::shared_ptr<const SceneDocument> document)` — `.vkscene` document that defines this tab (built-in type document or loaded file document; null for legacy binary `.scene` loads).
- `const std::shared_ptr<const SceneDocument>& previousDocument() const` — outgoing document snapshot consumed by `MyApp::ensureDocumentLayers()` during an in-place rebuild so layers that are no longer declared can be removed while same-type custom document overrides are preserved.
- `bool contentReady() const` / `void setContentReady(bool ready)` — atomic content-ready flag.
- `const std::string& sourcePath() const` / `void setSourcePath(std::string path)` — file this tab was loaded from, empty for procedural tabs.
- `SceneLoaderCallback* loader() const` / `void setLoader(std::unique_ptr<SceneLoaderCallback> loader)` — loader kept alive so a persistent event listener stays valid; file/empty tabs have no loader.

### `SceneMaterialController` (`SceneMaterialController.hpp`)

Owns the application-global fourteen secondary-SDF pattern material slots; `MusicScene` uses the first nine and the catalogue scenes use all fourteen.
- `using UploadFn = std::function<void(size_t, const MaterialProperties&)>` — uploads one material index to the GPU.
- `SceneMaterialController(std::vector<MaterialProperties>& materials, UploadFn upload)` — binds the material array and upload callback.
- `void setPatternBase(size_t base)` / `size_t patternBase() const` — first of the fourteen pattern slots.
- `void configurePatterns(bool musicScene)` — `true` points the patterns along the `MusicScene` capsule axes and enables displacement; `false` restores the authored catalogue defaults.
- `void updateMusic(const MusicAudioFrame& frame)` — modulates the nine music-reactive pattern materials; no-op while the frame is not playing.

### `SceneDebugOverlayController` (`SceneDebugOverlayController.hpp`)

Keeps the SDF-cube and mesh bounding-box debug overlays in sync with their settings; toggling on performs the one-shot chunk collection.
- `void update(World& world, SceneRenderer& renderer, Settings& settings, bool contentLoading)` — `contentLoading` suppresses the octree walk while the content worker owns the trees.

### `SceneWindowLayout` (`SceneWindowLayout.hpp`)

Header-only binary split-tree layout for tiled scene panes: open/close/focus/maximize, flattened pane rectangles and draggable splitter handles.
- `bool empty() const` — no root pane.
- `bool contains(const SceneTab* tab) const` — pane for `tab` is open.
- `const SceneTab* focused() const` / `const SceneTab* maximized() const` — focused and maximized panes.
- `bool isMaximized(const SceneTab* tab) const` — whether `tab` is the maximized pane.
- `std::vector<const SceneTab*> tabs() const` — open panes in pre-order.
- `void open(const SceneTab* tab, bool vertical = true)` — adds a pane, splitting the focused leaf (or first leaf); an already-open tab is only focused.
- `void openAll(const std::vector<const SceneTab*>& tabs)` — replaces the layout with a balanced tiling.
- `void close(const SceneTab* tab)` — removes the pane; the tab stays alive.
- `void focus(const SceneTab* tab)` — focuses an open pane.
- `void maximize(const SceneTab* tab)` — maximizes a pane; `nullptr` restores the tiled layout.
- `void prune(const std::function<bool(const SceneTab*)>& valid)` — drops panes whose tab no longer exists.
- `void layout(const Rect& area, std::vector<std::pair<const SceneTab*, Rect>>& leaves, std::vector<SplitHandle>& handles)` — flattens the tree in pre-order; handles keep stable ids across frames.
- `bool dragHandle(int handleId, float x, float y)` — updates the ratio of the split owning `handleId` from a pointer position.

### `SceneTypeRegistry` (`SceneTypeRegistry.hpp`)

Registry of procedural scene factories and presentation metadata; new scenes are added by registering a `SceneType`.
- `void add(SceneType type)` — registers a type; throws `std::invalid_argument` for an empty or duplicate id.
- `const SceneType* find(const std::string& id) const` — registered type or `nullptr`.
- `const std::vector<SceneType>& all() const` / `bool empty() const` — iteration helpers.
- `static SceneTypeRegistry builtins()` — loads `assets/scenes/*.vkscene` through `SceneDocumentLibrary` and derives all twenty-three `SceneType` records from their documents (id, display name, category, presentation flags, camera, builder factory, shared document). It uses `SceneLoaderFactory` to map each document `sceneType` to its loader (or to the generic `SceneProgramScene` when the document carries `sceneConfiguration.program`, as `football-stadium` does); static scenes take their framing camera from the document and dynamic-camera scenes (Test, Visibility Test, SDF Materials, Realism, Procedural Texture Lab) compute variants in their loaders. The built-in library is authoritative for `main`, `open-world`, `dynamic-materials`, `lisbon`, `madeira`, `desert`, `test`, `music`, `pattern-test`, `blend-test`, `displacement-test`, `visibility-test`, `lighting-test`, `surface-mapping`, `sdf-materials`, `realism`, `wall-destruction`, `surface-effects-lab`, `procedural-texture-lab`, `brick-text-cinematic`, `procedural-biome-text` and `football-stadium`; see [docs/specs/scene-document.md](../../docs/specs/scene-document.md).

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `LandmarkLayer` | `LandmarkLayer.hpp` | `Layer::Id id`; `const char* name` | One Lisbon landmark layer entry; the constexpr table lives in `src/app/MyApp.cpp`. |
| `Scene::ChunkTopologyStatus` | `Scene.hpp` | `Ready`, `UpToDate`, `Unavailable` | Whether the GPU topology pass should run, skip, or cannot flatten the scene. |
| `SceneCameraPose` | `SceneCameraPose.hpp` | `bool valid = false`; `glm::vec3 position{0.0f}`; `glm::quat orientation{1,0,0,0}`; `float farPlane = 0.0f` | Invalid keeps the current camera; `farPlane > 0` applies a scene-specific far plane. |
| `Scene` layer ids | `Scene.hpp` | `constexpr Layer::Id LAYER_OPAQUE = 0`, `LAYER_TRANSPARENT = 1`, `LAYER_VIDEO = 2`, `LAYER_TREES = 3`, `LAYER_CORK_YOUNG = 3`, `LAYER_CORK_MIDDLE_AGED = 4`, `LAYER_CORK_OLD = 5`, `LAYER_EUCALYPTUS_YOUNG = 6`, `LAYER_EUCALYPTUS_MATURE = 7`, `LAYER_EUCALYPTUS_OLD = 8`, `LAYER_PINE_YOUNG = 9`, `LAYER_PINE_MATURE = 10`, `LAYER_PINE_OLD = 11`, `LAYER_TREES_LAST = LAYER_PINE_OLD`, `LAYER_PLANTS = 17`, `LAYER_PLANTS_LAST = 24`; `constexpr size_t kTreeFamilyCount = 3`, `kTreeGenerations = 3`, `kPlantFamilyCount = 4`, `kPlantGenerations = 2` | Tree layers are three families x three generations (ids 3..11). Main/loaded files share the app-global `GlobalTrees` layers; Lisbon/Madeira/Open World/Dynamic Materials build scene-local layers with the same ids and names on their own DEM or real-world OpenWorld heightmap; `LAYER_TREES` aliases the first cork layer for saved-scene compatibility. Desert plant layers are four Fibonacci-patterned families x two generations (ids 17..24, after the Lisbon landmark ids 12..16), scene-local and declared in `desert.vkscene` / installed by `MyApp::ensureDocumentLayers()`. |
| `SceneTextureTriple` | `SceneTextureTriple.hpp` | `std::string albedo`, `normal`, `height`, `rough`, `ao` | One source texture set in fixed layer order. |
| `SceneMixerDesc` | `SceneMixerDesc.hpp` | `uint32_t target = 0`, `primary = 0`, `secondary = 0`; `float perlinScale = 8.0f`, `perlinOctaves = 4.0f`, `perlinPersistence = 0.5f`, `perlinLacunarity = 2.0f`, `perlinBrightness = 0.0f`, `perlinContrast = 5.0f`; `uint32_t perlinSeed = 12345`; `float perlinTime = 0.0f` | One legacy mixer-slot description. The slot is still a brush/material index, but `SceneMaterialGroups` resolves it to a Terrain Group Mixer; the perlin parameters now only feed the mixer editor widget. |
| `kSceneLayerBark*` constants | `SceneMaterialTable.hpp` | `kSceneLayerBark005 = 28`, `kSceneLayerBark006 = 29`, `kSceneLayerBark006Grey = 30`, `kSceneLayerBarkPine003 = 31`; `kSceneLayerMetalPattern008 = 5`, `kSceneLayerConcreteBlocks013 = 12`, `kSceneLayerAsphalt001 = 13`, `kSceneLayerStoneFloor002 = 14`; also `kSceneVideoMaterialCount = 4`, `kSceneExtraMaterialCount = 5` | Stable appended bark layers, the Lisbon landmark material slots and the app-only counts. |
| `RemoteScene::Endpoint` | `RemoteScene.hpp` | `std::string host = "127.0.0.1"`; `uint16_t port = 8080` | Server address. |
| `SceneLoaderCallback::LayerImpostorBinding` | `SceneLoaderCallback.hpp` | `size_t layerIndex = 0`; `std::shared_ptr<const LayerImpostor> impostor`; — | Attached to the live layer after the build; the layer Render/Impostor gates stay independent and default on. |
| `SceneLoaderCallback::LayerFoliageBinding` | `SceneLoaderCallback.hpp` | `size_t layerIndex = 0`; `std::shared_ptr<const LayerFoliage> foliage` | Attached to the live layer after the build. |
| `SceneLoaderCallback::SceneLayerInfo` | `SceneLoaderCallback.hpp` | `Layer::Id id = -1`; `std::string name` | Positional layer identity delivered before `loadScene` so a loader can find named layers. |
| `MusicAudioFrame` | `MusicAudioFrame.hpp` | `float amplitude`, `bass`, `mid`, `high`, `beat`; `bool playing` | Compact per-frame music analysis consumed by the material layer. |
| `LoadOptions` | `LoadOptions.hpp` | `TestShape testShape`; `int videoBrushIndex`; `int sdfGivenBrushIndex`; `int textureMixerBrushIndex`; `size_t patternMaterialBase`; `Settings* settings`; `tree::TreeParameters treeParams`; `TestTextConfig testText`; `std::array<int, 2> testMaterialBrushes{kNoTestMaterialOverride, kNoTestMaterialOverride}`; `foliage::FoliageSettings foliage`; `std::shared_ptr<sceneforest::BiomeTreeCache> treeCache`; `std::shared_ptr<PlantCache> plantCache`; `OpenWorldTerrainSettings openWorldTerrain`; `bool keepCamera`; `std::shared_ptr<const SceneDocument> document` | Parameters a loader may need from the app; `openWorldTerrain` is the copied Open World algorithm/parameters snapshot consumed only by `OpenWorldLoader`, `foliage` is the main-thread snapshot used by scene forests and desert plants, `treeCache` shares the baked nine tree models, `plantCache` shares the baked eight desert plant models, `testText` carries the single-glyph TestShape::Text inputs, `testMaterialBrushes` carries per-role Test-scene loaded/procedural picks filled by `MyApp::prepareLoadOptions()`, and `keepCamera` keeps the live camera instead of applying the loader pose. |

| `SceneType` | `SceneType.hpp` | `std::string id`, `displayName`, `category`; `std::function<std::unique_ptr<SceneLoaderCallback>(const LoadOptions&)> makeLoader`; `std::function<SceneCameraPose(const LoadOptions&)> cameraPose`; `bool testShapePicker`, `musicReactive`, `editable`, `globalForest`, `sceneForest`; `std::shared_ptr<const SceneDocument> document` | A type is a factory + presentation metadata, not a class hierarchy. `globalForest` adopts the shared Main biome layers; `sceneForest` builds nine local layers on the scene's own DEM or real-world OpenWorld heightmap (Lisbon, Madeira, Open World, Dynamic Materials). Test/Music/pattern/Desert types set both false (Desert owns eight local plant layers). |
| `LoadContext` | `LoadContext.hpp` | `std::vector<Octree::OctreeNodeDataHandler> updateHandlers`, `deleteHandlers`; `int videoBrushIndex`, `sdfGivenBrushIndex`; `size_t patternMaterialBase`; `Settings* settings` | Everything the manager needs for one content build; snapshot on the main thread. |
| `MusicScene::Capsule` | `MusicScene.hpp` | `glm::vec3 a{0.0f}`, `b{0.0f}`; `float radius = 24.0f`; `int pattern = 1` | `pattern` is 1..9. |
| `SceneWindowLayout::Rect` | `SceneWindowLayout.hpp` | `float x`, `y`, `w`, `h` | Pane/handle rectangle. |
| `SceneWindowLayout::SplitHandle` | `SceneWindowLayout.hpp` | `int id`; `Rect rect`, `parent`; `bool vertical`; `float ratio` | `rect` is the grab area centred on the divider; `vertical` means children side by side. |

## Free functions

- `size_t stampInlandWater(const OsmWaterAreas& water, const HeightFieldSurface& height, Octree& transparentLayer, Octree::OctreeNodeDataHandler& transparentUpdateHandler, Octree::OctreeNodeDataHandler& transparentDeleteHandler, float radiusBoost, float terrainTileSize, const Simplifier& simplifier)` — stamps each extracted lake/river as an Add into the transparent layer using `SimpleBrush(1)` on 8 m stamp tiles (or `terrainTileSize` when the scene's terrain lattice is finer), so a river is a real 8 m ribbon instead of one averaged 125/200 m leaf. Lakes fill to the highest sampled shore so a sloping DEM cannot hide them. Rivers are `RoadDistanceFunction` ribbons without sphere end caps over a centreline resampled every 10 m; each cross-section fills to `height + halfWidth * slope` (slope from the DEM normal, clamped to 45°) and to the highest section within ±3 samples (±30 m), so the coarse terrain leaves cannot poke through the water or break the run into dots. River prisms are 16 m deep (lakes keep one 8 m stamp tile) with the top still at the water level, so the raymarch distance LOD cannot sample over the thin ribbon. The opaque layer is not modified: subtracting the footprint makes the octree SDF raymarch drop the whole refined region and show the sea slab underneath. `radiusBoost` expands every lake edge in metres; rivers are stamped at a fixed 48 m width (a wider OSM `width` tag wins) and the return value is the number of stamped features.
- `float osmWaterRadiusBoost()` — runtime lake-edge boost in metres (default 28 = 4 m base + 24 m extra, clamped 0..1000); `VULKAN_OSM_WATER_RADIUS=<metres>` overrides it for headless captures. `stampInlandWater` clamps it to 4 m per river bank.

- `std::vector<SceneTextureTriple> sceneTextureTriples()` — the 113 hard-coded texture triples in layer order (new packs append; existing layer indices stay stable).
- `std::vector<SceneMixerDesc> sceneMixerDescs()` — the thirty-three legacy mixer-slot descriptions (source pair + perlin parameters); `buildSceneMaterialMixLibrary` registers one Terrain Group Mixer per slot in this order, so the targets still continue after the source triples.
- `size_t scenePatternMaterialBase()` — first secondary-SDF pattern material for the full app material list (source triples + mixers + paint margin + `kSceneExtraMaterialCount` + the shared `kSceneTextureMixerBrushCount` slots); content that paints catalogue patterns must use it instead of a literal.
- `std::array<uint64_t, 2> sceneGrassBrushMask()` — bit `i` set means material `i` seeds grass-blade placement; two words cover material indices 0-127.
- `std::vector<MaterialProperties> sceneMaterialProperties(size_t materialCount, size_t patternMaterialBase = 0)` — default material properties for `materialCount` layers; `patternMaterialBase` configures the pattern block, and 0 skips it for export tables without the app-only extra materials. Organic/natural source families (Ground, Grass, Rock, Sand, Mud, Gravel, Wood, Bark, Organic) and the terrain-mix targets default to `SurfaceMappingMode::SdfSurfaceFollowing`; man-made families and app-only slots default to `Triplanar`. Classification uses `src/geometry/procedural/ProceduralTextureCatalog` families, so the headless server links the CPU-only catalogue objects too.
- `MaterialMixLibrary buildSceneMaterialMixLibrary(uint32_t materialCount, uint32_t firstMixerLayer, uint32_t mixerCount)` — builds the built-in 15-group / 33-terrain-mixer library (`SceneMaterialGroups.hpp`). Groups keep the authored names (Grass, Rock, Soil, Sand, Mud, Forest Floor, Moss, Gravel, Wet Gravel, Wet Rock, Leaves, Snow, Paving, Canyon Rock, Ground Grass), up to four `MaterialVariation`s, one `GroupMixerSettings` mixer and aggregate `vegetationDensity = {grass, bush, ground, tree}` / `vegetationTint = {rgb, canopy}`. The 32 unique variation material indices all fit the generator's 41-layer procedural cache simultaneously. Plain terrain materials are registered as level-1 brushes pinned to their assigned variation, so LandBrush and scene brush indices are unchanged; mixer slot `firstMixerLayer + i` resolves to the Terrain Group Mixer authored for `sceneMixerDescs()[i]`. `materialCount` bounds the material indices, and `mixerCount` caps the registered definitions.
- `constexpr uint32_t kSceneNoiseSliceCount = 8` — noise slices the built-in library references; `NoiseTextureLibrary` must allocate at least this many.
- `std::vector<MaterialVegetationRules> buildSceneVegetationRules(const MaterialMixLibrary& library)` — authored per-group vegetation rules (`SceneVegetationRules.hpp`), looked up by group name and stored by group id. Rules exist for Grass, Ground Grass, Forest Floor, Leaves, Soil, Rock, Moss, Sand, Mud and Gravel; Grass and Ground Grass start from the sparse configuration, Soil from medium, Forest Floor from dense (the OSM woodland brushes paint that group, so it carries the densest authored understory: fern 0.80, bush 0.85, ground plant 1.00, moss 0.45) and Leaves from dense. Nothing in the distribution logic hardcodes a material or group name.
- `std::vector<ForestConfiguration> sceneForestConfigurations()` — the four editable starting archetypes (`sparseForestConfiguration()`, `mediumForestConfiguration()`, `denseForestConfiguration()`, `veryDenseForestConfiguration()`); they are presets, not fixed data.
- `SceneCameraPose makeSceneCameraPose(const glm::vec3& position, float yawDeg, float pitchDeg, float rollDeg = 0.0f)` — builds a valid pose with `R = yaw * pitch * roll`.
- `constexpr Layer::Id treeLayerId(size_t family, size_t generation)` — layer id for a tree family/generation.
- `constexpr bool isTreeLayer(Layer::Id id)` — true for the nine global tree layers.
- `constexpr size_t treeFamilyOfLayer(Layer::Id id)` — family index of a tree layer.
- `constexpr Layer::Id plantLayerId(size_t family, size_t generation)` — layer id for a desert plant family/generation (17..24).
- `constexpr bool isPlantLayer(Layer::Id id)` — true for the eight reserved desert plant layers.
- `constexpr size_t plantFamilyOfLayer(Layer::Id id)` / `constexpr size_t plantGenerationOfLayer(Layer::Id id)` — decode a plant layer id.
- `constexpr uint32_t kSceneMixerCount = 33`, `kScenePaintMargin = 2`, `kSceneTextureMixerBrushCount = 32` — material-table layout constants (texture-mixer brush slots sit before the secondary-SDF pattern block).

## Contracts

- Layer ids are stable keys (wire protocol, GPU per-layer arrays, settings/undo), while layer positions are list order; use `Scene::findLayer()` for ids and `Scene::layerAt()` for positions. Live compressed layer documents are keyed by `Layer::Id`; the host maps them to the current raymarch root order when packing the GPU scene table, and the original octrees remain the exact fallback.
- `LocalScene` keeps removed layers alive in a retired list until the next controlled reset because worker tasks may still hold a `Layer*`; call `stopPools()` before destroying objects captured by enqueued tasks.
- Chunk ids and revisions are deduplicated by `LocalScene`; `buildChunkTopology` returns `UpToDate` for a revision already resident on the GPU.
- Built-in type ids are the string constants `scene::kEmptyType` (`"empty"`), `kMainType` (`"main"`), `kOpenWorldType` (`"open-world"`), `kDynamicMaterialsType` (`"dynamic-materials"`), `kLisbonType` (`"lisbon"`), `kMadeiraType` (`"madeira"`), `kDesertType` (`"desert"`), `kTestType` (`"test"`), `kMusicType` (`"music"`), `kPatternTestType` (`"pattern-test"`), `kBlendTestType` (`"blend-test"`), `kDisplacementTestType` (`"displacement-test"`), `kLightingTestType` (`"lighting-test"`), `kSdfMaterialTestType` (`"sdf-materials"`), `kRealismTestType` (`"realism"`), `kProceduralTextureLabType` (`"procedural-texture-lab"`), `kVisibilityTestType` (`"visibility-test"`), `kSurfaceMappingTestType` (`"surface-mapping"`), `kSurfaceEffectsLabType` (`"surface-effects-lab"`), `kWallDestructionType` (`"wall-destruction"`), `kBrickTextCinematicType` (`"brick-text-cinematic"`), `kProceduralBiomeTextType` (`"procedural-biome-text"`) and `kFootballStadiumType` (`"football-stadium"`).
- `SceneHost` is implemented by `MyApp`: it quiesces GPU state before a build, snapshots layer handlers and material slots, and finalizes or switches tabs on the main thread. `SceneManager` itself stays CPU-only and testable.
- `SceneTab` keeps its `SceneLoaderCallback` alive so a loader-owned event listener (for example the Main scene's infinite terrain) outlives the content build.
- `SceneManager::stopPools()` is terminal because thread pools cannot restart; it is only for shutdown or the device-lost path.
- `SceneMaterialTable` must match the texture-array layer order; the CPU `GrassPlacement`/`LandBrush` shader twins live in [src/core/io/API.md](../utils/API.md).
- `SceneMaterialGroups` keeps the brush contract: the source triples keep their own group assignment and the 33 mixer slots keep their legacy indices, so a saved scene or LandBrush assignment resolves to a Terrain Group Mixer instead of a pre-generated texture. Terrain Group Mixers never bypass a group mixer, and groups/mixers are shared by brush indices rather than duplicated per vertex.
- Material Group ids are stable only within one library build: `buildSceneVegetationRules` deliberately looks groups up by name and stores ids, so a runtime edit that removes or renames a group drops its rules instead of pointing at a different material. `sceneForestConfigurations()` values are starting points; the active densities live in `VegetationDistribution`.
- `Scene`, `LocalScene`, `RemoteScene`, `SceneMaterialTable`, `SceneLoaderFactory` and the `document/` scene document format are Vulkan-free and shared with the headless server and offline Blender exporter (the server resolves `.vkscene` scene files through `SceneLoaderFactory`); `SceneManager`, `SceneTab`, `SceneTypeRegistry`, `SceneMaterialController` and `SceneDebugOverlayController` are app-only and excluded from `bin/server`.
- The tiled workspace and its per-pane rendering are described in [docs/specs/scene-windows.md](../docs/specs/scene-windows.md); layer/impostor types and the shared catalogues are in [src/core/io/API.md](../utils/API.md).

### `SurfaceMappingTestLoader` (`SurfaceMappingTestLoader.hpp`)

*Default material 7 (`Rough_rock_021`) is organic/natural and therefore uses its per-material SDF Surface-Following default; the benchmark harness sets `VULKAN_SURFACE_MAPPING_MODE` to assign the selected algorithm to every material.*
Dedicated surface mapping test scene loader (also available as scene type
`kSurfaceMappingTestType = "surface-mapping"`). Implements the
`SceneLoaderCallback` contract.
- `void setMaterialBrushes(const std::array<int, 2>& brushes)` — per-role material override; role 0 material is applied to all five test objects (`VULKAN_TEST_MATERIAL_BASE=6` selects checkerboard `Linoleum_Floor_001`).
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — builds A sphere, B torus, C rock/perlin terrain, D recursive composite CSG and E wide wavy terrain slab (8 m tiles on objects, 16 m on the slab) inside one ±512 m root cube with `TextureType::Triplanar`.
- `SceneCameraPose cameraPose() const override` — overview pose at `(0, 175, 480)` facing the scene.



### `ProceduralTextureLabLoader` (`ProceduralTextureLabLoader.hpp`)

- `explicit ProceduralTextureLabLoader(const LabViewerSettings& viewer = {})` — copies the lab viewer shape/object scale/rotation for background stamping.
- `void loadScene(std::vector<Octree*>&, std::vector<Octree::OctreeNodeDataHandler>&, std::vector<Octree::OctreeNodeDataHandler>&) override` — rebases layer 0 (and resets the unused Transparent/Video layers to ±512 m marked `SpaceType::Empty` with `DISCARD_BRUSH_INDEX`, so no all-INFINITY root enters the raymarch table), stamps one viewer object at the origin with `makeLabBrush()`; existing TestShape shapes delegate to `TestObjectCatalog::applySelectedShape()` (with `setCatalogObjectTransform`), lab RoundedCube/Plane/Extend/Sphere construct CPU SDF fields directly (`RoundedBoxDistanceFunction`/`SphereDistanceFunction`). The Plane uses `kLabPlaneHalfExtentXZ = 128`, `kLabPlaneHalfThickness = 4` and `kLabPlaneCornerRadius = 2` (256 m x 8 m x 256 m slab before object scale).
- `SceneCameraPose cameraPose() const override` — Plane: front-on (-32.5 degrees pitch) pose with distance fitted to all eight rotated plane corners for the default 16:9 aspect, 60-degree vertical FOV and 0.82 framing margin (world X = screen right); other shapes keep the scaled three-quarter pose; far plane 8000.
- `const LabViewerSettings& viewer() const`.
- `LoadOptions::labViewer` (`LabViewerSettings`) carries the viewer state; `SceneTab` name/type stays `procedural-texture-lab` / **Procedural Texture Lab** (`testShapePicker=false`).

### Scene program (`program/SceneProgram.hpp`, `program/SceneProgramScene.hpp`)

Data-driven scene execution; full signatures and schema are in [program/API.md](program/API.md) and [program/README.md](program/README.md). There is no dedicated Football Stadium loader and no C++ composite brush catalog: `football-stadium.vkscene` embeds its 8 brush graphs, 27 functions, 31 materials, 36 constants, 1,596 stamps, impostor definition (`handoffDistance: 15` => `impostorDistance = 15 m`, 6,620 real SDF seats + 6,620 impostor instances sharing one 19,922,944-byte atlas on `Seats` id 25/index 3) and `graphicsPolicy` under `sceneConfiguration.program`.
- `SceneProgram::parse(program, error)` / `parseJson(json, error)` — validates structure/static references, `BrushEntryJson` brushes, expression syntax, buckets/limits and numeric fields; exposes `graphicsPolicy()`, `graphicsPolicyValue()`, `proceduralMaterialBases()` and `materialBaseHsv()`.
- `SceneProgramScene` — `SceneLoaderCallback` that runs the program into layers, returns `layerImpostors()` sorted by positional layer index, exposes `error()`/`succeeded()`, and honors `VULKAN_SCENE_LOADED_MATERIALS` (forces loaded material bases).
- Tests: `scripts/test_scene_program.sh` (176 checks), `scripts/test_football_stadium_scene.sh` (50 checks), `scripts/test_football_stadium_sdf.sh` (168 checks), `scripts/test_scene_documents.sh` (299 checks).

### `SceneInitialEnvironmentApplicator` (`SceneInitialEnvironmentApplicator.hpp`)

- `static void apply(const geojson::Value& block, SkySettings& sky, CloudSettings& clouds, AtmosphereSettings& atmosphere, weather::WindSettings& wind, lighting::LightCollection& lights, weather::WeatherSystem& weatherSystem)` — applies an authored `initialEnvironment` block: weather preset/season/time enabled and applied first, then explicit `sky`, `clouds` (coverage/densityScale/timeScale/windResponse/exposure/shadowStrength/cloudTint, per-tier lowBaseHeight/lowThickness/midBaseHeight/midThickness/highBaseHeight/highThickness, raymarchSteps/lightSteps), `atmosphere`/`fog`, `wind`, `sun`, `lights` (directional entries by string id, `default` fallback) and `snow` overrides. Absent keys leave live values untouched; values are clamped to their settings ranges.


### Scene weather references

`SceneDocument` fields `WeatherProfileReference weatherProfile` and
`WeatherSimulationConfig weatherSimulation` reference external `.vkweather`
documents (`../weather/mediterranean.vkweather`/`mediterranean` default) and the
scene-level simulation clock (`dayDurationMinutes=24.0f` default, independent
`simulationSpeed`, seed/start date). `validateWeatherProfileAvailability(sceneDirectory,error,warnings)`
resolves and validates the referenced profile. Missing fields in legacy
documents default to Mediterranean/24-minute settings; portable export copies
the `.vkweather` under `assets/weather/` and rewrites the path. `LocalScene`
bundle format V9 adds the climate state through SceneEnvironment format 9 /
WeatherSystem format 6; V1--V8 bundles remain loadable.
