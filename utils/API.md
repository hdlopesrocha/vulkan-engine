# `utils/` API

Vulkan-free scene/content layer: the `Scene` abstraction and its local/remote implementations, procedural loaders, layers/impostors, shared catalogues and the file/network helpers those paths need.

## Classes

### `Scene` (`Scene.hpp`)

Abstract scene: a dynamic layer list, loader entry point, chunk-topology flattening, SDF region/raymarch tables and debug cube walks.
- `Scene()` / `virtual ~Scene()` — construction/polymorphic destruction.
- `virtual Layer* layerAt(size_t index)` / `virtual const Layer* layerAt(size_t index) const` — positional access, null when out of range.
- `virtual Layer* findLayer(Layer::Id id)` / `virtual const Layer* findLayer(Layer::Id id) const` — stable-id access.
- `virtual size_t layerCount() const` — layer count.
- `virtual Layer* addLayer(const std::string& name, LayerRendererType renderer)` — appends a layer.
- `virtual bool removeLayer(Layer& layer)` — removes a layer.
- `bool validLayer(Layer::Id id) const` — `findLayer(id) != nullptr`.
- `virtual void loadScene(SceneLoaderCallback& callback, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers)` — loads content into the layer octrees.
- `virtual void reemitLayer(Layer& layer, const Octree::OctreeNodeDataHandler& updateHandler)` — re-emits every chunk of one layer so freed GPU slots are rebuilt.
- `virtual void invalidateTessellationCache(Layer& layer)` — drops tessellation dedup state; default no-op.
- `virtual ChunkTopologyStatus buildChunkTopology(Layer& layer, OctreeNodeData& data, uint8_t chunkLod, uint32_t version, OctreeTopologyInput& out)` — flattens the neighborhood the GPU topology pass needs; default returns `Unavailable`.
- `virtual void commitChunkTopology(Layer& layer, uintptr_t emittingNodeId, uint32_t version)` — records that a chunk revision is live on the GPU.
- `virtual bool buildSdfRegionTable(Layer& layer, const glm::vec3& min, const glm::vec3& max, std::vector<OctreeGpuNode>& out, size_t maxNodes)` — flattens every node intersecting the region; false when the layer has no octree or the cap does not fit.
- `virtual bool buildRaymarchTable(OctreeRaymarchTable& out, size_t maxNodes)` — flattens enabled Solid layers into the SDF raymarch table; false when there is no local octree or no renderable surface node. If the global cap would prune a layer, `LocalScene` retries once with an equal per-layer budget so detail degrades uniformly and tail layers are not silently omitted.
- `using SdfCubeCallback = std::function<void(const BoundingCube&, const std::array<float, 8>&, uint8_t, uint, uintptr_t, uint32_t)>` — per-node SDF debug-cube callback.
- `virtual void requestSDFCubes(Layer& layer, OctreeNodeData& data, const SdfCubeCallback& callback, ThreadPool* poolOverride = nullptr)` — emits one callback per node carrying a drawable SDF face.
- `using BBoxCallback = std::function<void(const BoundingCube& cube)>` — mesh bounding-box callback.
- `virtual void requestBoundingBoxes(Layer& layer, OctreeNodeData& data, const BBoxCallback& callback, ThreadPool* poolOverride = nullptr)` — emits one callback per surface node whose ladder level equals its chunk LoD.
- `virtual bool isNodeUpToDate(Layer& layer, OctreeNodeData& data, uint version)` — whether a node revision is already tessellated.
- `virtual int maxChunkLod(const Layer& layer, float minSize) const` — maximum LoD level a chunk can publish for the layer.
- `virtual glm::vec3 lodRootMin(const Layer& layer) const` — root-lattice origin for the GPU rung gate; default `(0,0,0)`.
- `virtual float lodRootSize(const Layer& layer) const` — edge length of the layer's octree root cube; default `0`.

### `LocalScene` (`LocalScene.hpp`)

Octree-backed `Scene` owning a `ThreadPool` and shared `Layer` objects; saves/loads `.scene` bundles and deduplicates chunk revisions already on the GPU. `loadScene` attaches the callback's `layerImpostors()` and `layerFoliage()` entries to the live layer list after the content build.
- `ThreadPool threadPool` — the scene's worker pool.
- `LocalScene()` / `~LocalScene()` — construction/destruction.
- All `Scene` overrides: `layerAt`, `findLayer`, `layerCount`, `addLayer`, `removeLayer`, `buildChunkTopology`, `commitChunkTopology`, `buildSdfRegionTable`, `buildRaymarchTable`, `requestSDFCubes`, `requestBoundingBoxes`, `isNodeUpToDate`, `maxChunkLod`, `lodRootMin`, `lodRootSize`, `loadScene`, `reemitLayer`, `invalidateTessellationCache`.
- `RaymarchBuildMode buildRaymarchTableIncremental(OctreeRaymarchTable& out, size_t maxNodes, const RaymarchDirtyRegion& dirty)` — rebuilds only `dirty.layer`'s contiguous BFS slice in `out` (which must already hold the current published table), splices it in place, patches every shifted absolute child base (`meta.y`) and later `layerRoots[].nodeIndex`, and returns `Incremental`. Returns `Full` after running the full `buildRaymarchTable` when the previous table used the capped/uniform path, the layer list/signature changed, the slice hits the node cap, or a structural precondition fails. `dirty.wholeLayer` rebuilds the whole layer slice; a layer with no surface root is a full-build fallback.
- `void stopPools()` — explicitly stops the `LocalScene` pool and every layer octree's pool; must run before objects captured by enqueued tasks are destroyed.
- `void save(const std::string& filePath, const Settings* settings = nullptr)` — writes a `.scene` bundle.
- `void load(const std::string& filePath, Settings* settings = nullptr)` — loads a `.scene` bundle.
- `void load(const std::string& filePath, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers, Settings* settings = nullptr)` — loads with change handlers installed.
- `void resetAllLayers()` — resets every layer octree.
- `void noteDeletedNode(uintptr_t nodeId)` — forgets a deleted node's tessellation record.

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

### `Layer` (`Layer.hpp`)

One scene layer: owns a shared octree and selects the renderer that publishes its chunks.
- `using Id = int` — stable key for the wire protocol, GPU per-layer arrays and settings/undo history; not the list position.
- `Layer(Id id, std::string name, LayerRendererType renderer, std::shared_ptr<Octree> octree)` — construction.
- `Id id() const` — stable layer id.
- `std::string name() const` / `void setName(const std::string& name)` — display name.
- `LayerRendererType renderer() const` / `void setRenderer(LayerRendererType renderer)` — target renderer.
- `bool enabled() const` / `void setEnabled(bool enabled)` — publication gate.
- `Octree* octree()` / `const Octree* octree() const` — owned tree.
- `std::shared_ptr<Octree> octreeRef() const` — worker-safe share; keeps the tree alive for an in-flight task.
- `bool hasOctree() const` — whether an octree is attached.
- `std::shared_ptr<const LayerImpostor> impostor() const` / `void setImpostor(std::shared_ptr<const LayerImpostor> impostor)` — far-distance billboard asset.
- `bool impostorEnabled() const` / `void setImpostorEnabled(bool enabled)` — per-layer impostor draw gate.
- `std::shared_ptr<const LayerFoliage> foliage() const` / `void setFoliage(std::shared_ptr<const LayerFoliage> foliage)` — instanced leaf-card asset; retains the source tree and world transforms so the editor can rebuild cards without restamping the SDF.

### `SceneLoaderCallback` (`SceneLoaderCallback.hpp`)

Loader contract implemented by every procedural/file scene loader; stored/destroyed polymorphically by `SceneTab`.
- `struct LayerImpostorBinding` — `size_t layerIndex`; `std::shared_ptr<const LayerImpostor> impostor`.
- `struct LayerFoliageBinding` — `size_t layerIndex`; `std::shared_ptr<const LayerFoliage> foliage`.
- `SceneLoaderCallback() = default` / `virtual ~SceneLoaderCallback() = default` — construction/polymorphic destruction.
- `virtual void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) = 0` — populates the layer octrees; implementations must tolerate any vector size >= 1.
- `virtual std::vector<LayerImpostorBinding> layerImpostors() const` — baked impostor assets to attach after `loadScene`; default empty.
- `virtual std::vector<LayerFoliageBinding> layerFoliage() const` — baked instanced leaf-card assets to attach after `loadScene`; default empty.
- `virtual SceneCameraPose cameraPose() const` — preferred framing pose; default invalid.
- `virtual IEventHandler* eventHandler()` — optional persistent listener owned by the loader; default `nullptr`.
- `virtual void rebindEventHandlers(const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers)` — refreshes collectors captured by a persistent listener; default no-op.
- `virtual Octree* eventLayerOctree() const` — octree the pending listener work targets; default `nullptr`.
- `virtual bool hasPendingEvents() const` — deferred listener work waiting; default `false`.
- `virtual std::vector<size_t> processPendingEvents()` — runs deferred work and returns changed layer indices; default empty.

### `MainSceneLoader` (`MainSceneLoader.hpp`)

Full Main scene loader: heightmap terrain clipped to a spherical map volume, trees, water, fire, roads and the shared `TestObjectCatalog`; derives from `SceneLoaderCallback` and `TestObjectCatalog`.
- `MainSceneLoader() = default` / `explicit MainSceneLoader(Settings* settings)` — construction, optionally with live settings.
- `void setSettings(Settings* settings)` — live settings used by the infinite-terrain listener.
- `IEventHandler* eventHandler() override` — the infinite-terrain camera listener.
- `void rebindEventHandlers(const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — rebinds the listener to the opaque layer's handlers.
- `Octree* eventLayerOctree() const override` — the listener's opaque-layer octree.
- `bool hasPendingEvents() const override` / `std::vector<size_t> processPendingEvents() override` — deferred infinite-terrain work; reports layer 0 when terrain was added.
- `std::vector<LayerImpostorBinding> layerImpostors() const override` — baked tree impostors for the nine hidden tree layers.
- `std::vector<LayerFoliageBinding> layerFoliage() const override` — the nine layers' leaf-card assets, built on the same parallel tree workers from the retained `TreeHandler` and spot transforms.
- `SceneCameraPose cameraPose() const override` — wide procedural-map view.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — builds terrain/water/trees/catalogue content; layer 0 is opaque, layer 1 transparent, and layer 2 provides the video handlers used by catalogue entries. The map radius is half the old square map's width; terrain is the heightmap intersected with that ball, and the sea is the ball's lower half (sphere minus opaque terrain, clipped at the `y = 0` water plane) so the shoreline is round and the water surface stays flat. The nine independent tree layers are generated and impostor-baked in a first worker phase, then stamped into the octrees and leaf-card assets in a second worker phase; each layer keeps its own handler and instance order, and the joins happen before `layerImpostors()`/`layerFoliage()` are consumed. Splitting the phases keeps the CPU-bound bake from competing with the per-octree thread pools during stamping.

### `OpenWorldLoader` (`OpenWorldLoader.hpp`)

Inigo Quilez-style open-world loader: a 30.7 km square island height field with ridged mountains and an exact shoreline water clip; derives from `SceneLoaderCallback`.
- `static constexpr float kTileSize = 120.0f`, `kHalfExtent = 0.5f * kTileSize * kTiles`, `kFeatureSize = 32.0f * kTileSize`, `kPeakHeight = 2048.0f`, `kSeaFloor = -300.0f`, `kMinY = -1024.0f`, `kMaxY = 4096.0f`, `kWaterLevel = 0.0f`; `static constexpr int kTiles = 256` — world-scale constants.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — stamps the island terrain and the water clip.
- `SceneCameraPose cameraPose() const override` — ocean view across the island with a 40,960 m far plane.

### `LisbonLoader` (`LisbonLoader.hpp`)

Real-world Lisbon scene loader: a downloaded satellite DEM sampled as an octree heightfield SDF; derives from `SceneLoaderCallback`.
- `static constexpr int kImageWidth = 500`, `kImageHeight = 500`; `static constexpr float kPixelSize = 30.0f`, `kHalfExtent = 0.5f * kPixelSize * kImageWidth`, `kMinElevation = -20.0f`, `kMaxElevation = 230.0f`, `kMinY = -100.0f`, `kMaxY = 800.0f`; `static constexpr const char *kImagePath = "heightmaps/lisbon/lisbon_30m.png"` — the downloaded crop and its vertical encoding.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — builds `SatelliteDistance` from the PNG, uses its `tileSize()` (30 m, the raster's ground sample) for the octree leaf, intersects it with the map box and the `HeightMap` normal step, and stamps the result into layer 0 with `LandBrush`/`TriplanarMappingPainter`. Layer 1 is the water volume: the map box from the prepared −5 m seabed up to `y = 0`, minus the opaque terrain through `OctreeDifferenceFunction`. A missing raster is logged and leaves both layers empty.
- `SceneCameraPose cameraPose() const override` — view from the Tagus looking north over the city, with a 40,960 m far plane.

### `TestSceneLoader` (`TestSceneLoader.hpp`)

Test-object loader; in single-shape mode it clears the target layers and stamps exactly one `TestShape` at the origin. Derives from `SceneLoaderCallback` and `TestObjectCatalog`.
- `void setSelectedShape(TestShape shape)` — selects the shape.
- `TestShape selectedShape() const` — selected shape.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — rebases the octree root and stamps the selected shape.
- `SceneCameraPose cameraPose() const override` — per-shape framing from `TestScene::cameraPose`.

### `TestScene` (`TestScene.hpp`)

One selected `TestShape` rendered at the world origin.
- `explicit TestScene(TestShape shape = TestShape::Octrahedron)` — construction.
- `TestShape shape() const` / `void setShape(TestShape shape)` — selected shape.
- `static SceneCameraPose cameraPose(TestShape shape)` — per-shape framing pose (swept octahedron, rock and trees have taller/wider frames).

### `TestObjectCatalog` (`TestObjectCatalog.hpp`)

Data/helper base (not a `SceneLoaderCallback`) that stamps catalogue shapes into octrees, shared by `MainSceneLoader` and `TestSceneLoader`.
- `static constexpr float kEffectBrightness = 0.0f`, `kEffectContrast = 1.0f`; `inline static const glm::vec3 kEffectOffset{0.0f}` — identity effect parameters.
- `Simplifier simplifier = Simplifier(0.05f)` — tessellation simplifier.
- `int videoBrushIndex = -1` / `void setVideoBrushIndex(int index)` — first `MaterialKind::Video` material; negative disables the demo video cube.
- `int sdfGivenBrushIndex = -1` / `void setSdfGivenBrushIndex(int index)` — material for the SdfGiven-coordinate cube.
- `tree::TreeParameters treeParams` / `void setTreeParams(const tree::TreeParameters& params)` — live tree inputs (test scene only).
- `TestObjectCatalog() = default` / `~TestObjectCatalog() = default` — construction/destruction.
- `inline static const glm::vec3 kObjectSize{128.0f, 128.0f, 128.0f}`, `kObjectMargin{32.0f, 32.0f, 32.0f}`, `kObjectGridOrigin{0.0f, 256.0f, 0.0f}`; `static constexpr int kTileSize = 8` — grid constants.
- `glm::vec3 getCenter(TestShape shape, const glm::vec3& testObjectOrigin, const glm::vec3& size, const glm::vec3& margin)` — grid placement (4 per row along X, rows along Z, a new Y layer every 16 entries).
- `void applyTestObjectAt(TestShape shape, const glm::vec3& center, Octree& opaqueLayer, Octree::OctreeNodeDataHandler& opaqueUpdateHandler, Octree::OctreeNodeDataHandler& opaqueDeleteHandler, Octree& videoLayer, Octree::OctreeNodeDataHandler& videoUpdateHandler, Octree::OctreeNodeDataHandler& videoDeleteHandler)` — stamps one catalogue entry at `center`.
- `void applyTestObject(TestShape shape, Octree& opaqueLayer, Octree::OctreeNodeDataHandler& opaqueUpdateHandler, Octree::OctreeNodeDataHandler& opaqueDeleteHandler, Octree& videoLayer, Octree::OctreeNodeDataHandler& videoUpdateHandler, Octree::OctreeNodeDataHandler& videoDeleteHandler)` — stamps one entry at its catalogue grid position.
- `void applySelectedShape(TestShape shape, Octree& opaqueLayer, Octree::OctreeNodeDataHandler& opaqueUpdateHandler, Octree::OctreeNodeDataHandler& opaqueDeleteHandler, Octree& videoLayer, Octree::OctreeNodeDataHandler& videoUpdateHandler, Octree::OctreeNodeDataHandler& videoDeleteHandler)` — clears the target layer(s) and stamps exactly one shape at the origin.

### `MusicScene` (`MusicScene.hpp`)

Layout of the music-reactive capsule scene.
- `static constexpr int kCapsuleCount = 7`, `kPatternCount = 9` — capsule and pattern-slot counts.
- `struct Capsule` — `glm::vec3 a`, `b`; `float radius = 24.0f`; `int pattern = 1`.
- `static const std::array<Capsule, kCapsuleCount>& capsules()` — fixed capsule layout.
- `static SceneCameraPose cameraPose()` — framing pose.

### `MusicSceneLoader` (`MusicSceneLoader.hpp`)

`SceneLoaderCallback` that stamps the `MusicScene` capsule layout; pattern materials are configured by `MyApp` before the build.
- `void setPatternMaterialBase(size_t base)` — first pattern material slot.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — rebases layer 0 and stamps the seven capsules.
- `SceneCameraPose cameraPose() const override` — `MusicScene::cameraPose()`.

### `PatternTestLoader` (`PatternTestLoader.hpp`)

Focused deterministic scene for secondary-SDF displacement: a neutral slab and thirteen swept directional spheres. Derives from `SceneLoaderCallback`.
- `void setPatternMaterialBase(size_t base)` — first pattern material slot.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — stamps the slab and swept spheres.
- `SceneCameraPose cameraPose() const override` — framing pose.

### `BlendTestLoader` (`BlendTestLoader.hpp`)

Focused acceptance scene for smooth secondary-SDF blending: five primary spheres on five adjacent pattern cells with blend 0/0.25/0.5/0.75/1 materials. Derives from `SceneLoaderCallback`.
- `void setPatternMaterialBase(size_t base)` — first pattern material slot; the loader uses slots 8..12.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — stamps the ground slab and five spheres.
- `SceneCameraPose cameraPose() const override` — framing pose.

### `DisplacementTestLoader` (`DisplacementTestLoader.hpp`)

Minimal deterministic scene for true-displacement tests: a flat slab plus a sphere on mapping-enabled material 7. Derives from `SceneLoaderCallback`.
- `void loadScene(std::vector<Octree*>& octrees, std::vector<Octree::OctreeNodeDataHandler>& updateHandlers, std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override` — stamps the slab and sphere.
- `SceneCameraPose cameraPose() const override` — close view from the -X side.

### `GltfWriter` (`GltfWriter.hpp`)

Minimal self-contained glTF 2.0 binary (`.glb`) writer with aligned buffer views, triangle/point primitives, embedded images and float custom attributes.
- `struct Material` — PBR material description.
- `struct Primitive` — positions/normals/UVs, application attributes, indices and mode.
- `int addImage(std::string name, std::string mimeType, std::vector<uint8_t> bytes)` — adds an embedded image; returns its index.
- `int addMaterial(const Material& material)` — adds a material; returns its index.
- `int addMesh(std::string name, std::vector<Primitive> primitives)` — adds a mesh; returns its mesh index.
- `int addNode(std::string name, int mesh)` — adds a scene root node referencing `mesh` (-1 = empty node); returns the node index.
- `bool write(const std::string& path, std::string& error) const` — writes the GLB; false with `error` on I/O or validation failure.

### `WsClient` (`WsClient.hpp`)

Minimal blocking WebSocket client (POSIX sockets) speaking the server's binary+gzip framing; not internally synchronized.
- `WsClient()` / `~WsClient()` — construction/destruction.
- `WsClient(const WsClient&) = delete` / `WsClient& operator=(const WsClient&) = delete` — no copying.
- `bool connect(const std::string& host, uint16_t port, const std::string& path = "/ws", int timeoutMs = 4000)` — TCP connect + handshake; false on any failure, reason in `lastError()`.
- `void close()` — closes the socket.
- `const std::string& lastError() const` — last failure reason.
- `bool sendBinary(const std::vector<uint8_t>& v)` — sends one binary frame (payload should already be gzipped); false when the socket is dead.
- `bool recvMessage(std::vector<uint8_t>& out, int timeoutMs = -1)` — reads one full message, reassembling continuations and answering pings; false on close/timeout/error.

### `Brush3dManager` (`Brush3dManager.hpp`)

Brush entry list, selection and the shared control/paint/drag modes used by the radial menu and brush panels.
- `std::vector<BrushEntry> entries` — owned brush entries.
- `int selectedIndex = 0` — selected entry; 0 when empty.
- `BrushControlMode controlMode = BrushControlMode::TRANSLATE` — active control mode.
- `BrushPaintMode paintMode = BrushPaintMode::ADD` — active paint mode.
- `BrushDragMode dragMode = BrushDragMode::DRAG` — active interaction mode.
- `void addEntry()` — appends a default entry and selects it.
- `void removeLast()` — removes the last entry and clamps the selection.
- `void removeAt(int idx)` — removes an entry by index and clamps the selection.
- `std::vector<BrushEntry>& getEntries()` — mutable entry list.
- `int getSelectedIndex() const` / `void setSelectedIndex(int idx)` — selection accessor with clamping.
- `BrushEntry* getSelectedEntry()` / `const BrushEntry* getSelectedEntry() const` — selected entry or `nullptr` when empty.
- `float getHue() const`, `float getSaturation() const`, `float getValue() const` — selected entry HSV helpers (saturation/value scaled to 0..100).
- `void next()` / `void prev()` — move the selection within bounds.

### `GraphicsSettingsCommand` (`GraphicsSettingsCommand.hpp`)

Applies a `GraphicsQuality` preset to global `Settings`; per-layer `WaterSettings` and `textureArraySize` are untouched.
- `explicit GraphicsSettingsCommand(GraphicsQuality quality)` — preset to apply.
- `void execute(Settings& settings) const` — applies the Maximum or Minimal preset.

### `InfiniteTerrainListener` (`InfiniteTerrainListener.hpp`)

Camera-following terrain for the procedural Main scene; derives from `IEventHandler`. Records a pending camera position in `onEvent()` and stamps one heightmap volume in `applyPending()` after submission (coverage radius horizontally, the map ball's radius vertically, so peaks are not clipped at the streaming frontier).
- `InfiniteTerrainListener(Octree& opaqueLayer, Octree::OctreeNodeDataHandler updateHandler, Octree::OctreeNodeDataHandler deleteHandler, Settings& settings, const BoundingSphere& mapBoundingVolume, float tileSize, float height)` — binds the opaque octree, handlers, settings and the initial spherical map volume (its top supplies the occupancy-probe ray origin, its radius the live volume's vertical extent, and its centre the plane the live volume is centred on).
- `void onEvent(const EventPtr& event) override` — records the camera-move request.
- `void setLayerHandlers(Octree::OctreeNodeDataHandler updateHandler, Octree::OctreeNodeDataHandler deleteHandler)` — rebinds the captured collectors after a tab switch.
- `bool hasPending() const` / `glm::vec3 pendingCenter() const` — pending request state.
- `Octree& opaqueLayer() const` — target octree.
- `bool applyPending()` — generates one heightmap volume around the pending camera position when the frontier is empty; true when octree content was applied.
- `HeightMapDistanceFunction& heightMapFunction()` / `const HeightMapDistanceFunction& heightMapFunction() const` — the exact height field shared with the initial Main map.

### `OctreeRaymarchTable` (`OctreeRaymarchTable.hpp`)

CPU-side owner of one raymarch table revision, handed to `OctreeRaymarchRenderer` for per-frame-slot upload.
- `static constexpr uint32_t FLAG_LEAF = 1u`, `FLAG_PAYLOAD = 1u << 1`, `FLAG_QEF = 1u << 2`, `PRUNED_CHILD_SHIFT = 8u`, `CHILD_TYPE_SHIFT = 16u` — `meta.w` packing flags shared with `RaymarchNodeRecord.glsl`.
- `void clear()` — clears the table and roots, including the host-only build provenance.
- `uint32_t append(const OctreeRaymarchNode& node)` — appends a record and returns its index; patch parent links afterwards because the vector may reallocate.
- `void setChild(uint32_t parent, int slot, int32_t child)` — sets a stored child index.
- `void setPrunedChild(uint32_t parent, int slot)` — marks a child pruned by the node cap.
- `void setChildType(uint32_t parent, int slot, uint32_t type)` — packs a non-surface child's SpaceType.
- `namespace octree_raymarch`: `setChild`, `setPrunedChild`, `setChildType` free functions on a plain `std::vector<OctreeRaymarchNode>` — the same absolute-child contract, used by the slice builder before the splice.
- `uint64_t octreeRaymarchTableHash(const OctreeRaymarchTable& table)` — FNV-1a over the uploaded node/root bytes; used by the build log and the incremental-vs-full verification.
- `std::vector<OctreeRaymarchNode> nodes` — stored surface nodes.
- `std::vector<OctreeRaymarchRoot> layerRoots` — one root per rendered layer.
- `uint64_t version = 0` — monotonic revision bumped on every rebuild.
- `bool incrementalSafe = false` — host-only: true only after a plain uncapped/global-budget build with no pruned surface child, i.e. every layer slice is independent of the global cap.
- `uint64_t layerSignature = 0` — host-only FNV-1a of the rendered layer list (ids, renderer kinds, enabled/impostor gates, octree pointers); the incremental builder requires an exact match.

### `FileReader` (`FileReader.hpp`)

Static whole-file loader.
- `static std::vector<char> readFile(const std::string& filename)` — reads the file; falls back to `bin/<filename>` and throws `std::runtime_error` when neither opens.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `Scene::ChunkTopologyStatus` | `Scene.hpp` | `Ready`, `UpToDate`, `Unavailable` | Whether the GPU topology pass should run, skip, or cannot flatten the scene. |
| `SceneCameraPose` | `SceneCameraPose.hpp` | `bool valid = false`; `glm::vec3 position{0.0f}`; `glm::quat orientation{1,0,0,0}`; `float farPlane = 0.0f` | Invalid keeps the current camera; `farPlane > 0` applies a scene-specific far plane. |
| `RaymarchDirtyRegion` | `RaymarchDirtyRegion.hpp` | `Layer::Id layer = -1`; `glm::vec3 min{0}`, `max{0}`; `bool valid = false`; `bool wholeLayer = false` | One pending paint/terrain edit: the layer whose slice is rebuilt and the world AABB used to scope the vegetation bucket merge. Two layers (or a layer-list change) set the full-rebuild flag instead. |
| `RaymarchBuildMode` | `RaymarchBuildMode.hpp` | `Full`, `Incremental` | Which table/vegetation build path produced the published revision. |
| `Layer::Id` | `Layer.hpp` | `using Id = int` | Stable key, not the list position. |
| `Scene` layer ids | `Scene.hpp` | `constexpr Layer::Id LAYER_OPAQUE = 0`, `LAYER_TRANSPARENT = 1`, `LAYER_VIDEO = 2`, `LAYER_TREES = 3`, `LAYER_CORK_YOUNG = 3`, `LAYER_CORK_MIDDLE_AGED = 4`, `LAYER_CORK_OLD = 5`, `LAYER_EUCALYPTUS_YOUNG = 6`, `LAYER_EUCALYPTUS_MATURE = 7`, `LAYER_EUCALYPTUS_OLD = 8`, `LAYER_PINE_YOUNG = 9`, `LAYER_PINE_MATURE = 10`, `LAYER_PINE_OLD = 11`, `LAYER_TREES_LAST = LAYER_PINE_OLD`; `constexpr size_t kTreeFamilyCount = 3`, `kTreeGenerations = 3` | Hidden tree layers are three families x three generations; `LAYER_TREES` aliases the first cork layer for saved-scene compatibility. |
| `LayerImpostorInstance` | `LayerImpostorInstance.hpp` | `glm::vec3 position{0.0f}`, `normal{0.0f, 1.0f, 0.0f}`, `tint{1.0f}`; `float yaw = 0.0f` (radians), `scale = 1.0f` | One billboard placement. |
| `LayerImpostor` | `LayerImpostor.hpp` | `static constexpr uint32_t kAtlasColumns = 12`, `kAtlasRows = 3`, `kViewCount = 36`, `kTileSize = 256`, `kAtlasWidth = 3072`, `kAtlasHeight = 768`; `static constexpr uint32_t kNormalTileSize = 128`, `kNormalAtlasWidth = 1536`, `kNormalAtlasHeight = 384`, `static constexpr uint64_t kNormalAtlasBytes`; `static constexpr float kRowPitchRadians[3]` = 6/22/42 degrees; `static constexpr uint32_t kMipLevels = 12`, `static constexpr uint64_t kMipChainBytes`; `std::vector<uint8_t> atlas` (premultiplied albedo base level), `std::vector<std::vector<uint8_t>> mips` (levels 1..11), `std::vector<uint8_t> normalAtlas` (octahedral normal RG + leaf mask B + AO A), `std::vector<LayerImpostorInstance> instances`; `float canonicalHeight = 1.0f`, `canonicalWidth = 1.0f`; `uint64_t revision = 0`; `bool valid() const`, `bool validNormalAtlas() const`, `bool hasMipChain() const`; `static constexpr uint32_t mipWidth(uint32_t)`, `mipHeight(uint32_t)` | RGBA8 atlases. Colour base level 3072x768 = 9.0 MiB, full premultiplied mip chain 12.0 MiB; shading atlas 1536x384 = 2.25 MiB, level 0 only. `valid()` checks the albedo base level, `validNormalAtlas()` the shading atlas, `hasMipChain()` verifies every colour mip level's exact size. |
| `LayerRendererType` | `LayerRendererType.hpp` | `Solid = 0`, `Water = 1`, `Video = 2` | Selects the GPU pipeline a layer's chunks are published into. |
| `SceneTextureTriple` | `SceneTextureTriple.hpp` | `std::string albedo`, `normal`, `height`, `rough`, `ao` | One source texture set in fixed layer order. |
| `SceneMixerDesc` | `SceneMixerDesc.hpp` | `uint32_t target = 0`, `primary = 0`, `secondary = 0`; `float perlinScale = 8.0f`, `perlinOctaves = 4.0f`, `perlinPersistence = 0.5f`, `perlinLacunarity = 2.0f`, `perlinBrightness = 0.0f`, `perlinContrast = 5.0f`; `uint32_t perlinSeed = 12345`; `float perlinTime = 0.0f` | One generated `TextureMixer` layer. |
| `kSceneLayerBark*` constants | `SceneMaterialTable.hpp` | `kSceneLayerBark005 = 28`, `kSceneLayerBark006 = 29`, `kSceneLayerBark006Grey = 30`, `kSceneLayerBarkPine003 = 31`; also `kSceneVideoMaterialCount = 4`, `kSceneExtraMaterialCount = 5` | Stable appended bark layers plus the app-only material slot counts. |
| `RemoteScene::Endpoint` | `RemoteScene.hpp` | `std::string host = "127.0.0.1"`; `uint16_t port = 8080` | Server address. |
| `BrushControlMode` | `BrushControlMode.hpp` | `TRANSLATE`, `AIM`, `SCALE`, `TEXTURE`, `ATTRIBUTE`, `COLOR`, `MODE_COUNT` | Shared brush control mode. |
| `BrushPaintMode` | `BrushPaintMode.hpp` | `ADD`, `REMOVE`, `PAINT`, `MODE_COUNT` | Shared brush paint mode. |
| `BrushDragMode` | `BrushDragMode.hpp` | `DRAG`, `CLICK`, `MODE_COUNT` | Brush interaction mode. |
| `TestShape` | `TestShape.hpp` | `Tetrahedron = 0`, `Octrahedron`, `Dodecahedron`, `Icosahedron`, `StarTetrahedron`, `StarOctahedron`, `StarDodecahedron`, `StarIcosahedron`, `StarHexahedron`, `Pyramid`, `Torus`, `Cone`, `Cylinder`, `TaperedCylinder`, `TaperedCapsule`, `Mirror`, `PerlinDistort`, `PerlinCarve`, `SineDistort`, `VoronoiDistort`, `VoronoiDistortInverse`, `SvgExtrusion`, `SdfGivenCube`, `VideoCube`, `SweptOctrahedron`, `DirectionalSphereTriangles`, `DirectionalSphereHexagons`, `DirectionalSpherePerlin`, `DirectionalSphereVoronoi`, `DirectionalSphereTetrahedron`, `DirectionalSphereCube`, `DirectionalSphereOctahedron`, `DirectionalSphereDodecahedron`, `DirectionalSphereIcosahedron`, `CubeProjectionX`, `CubeProjectionY`, `CubeProjectionZ`, `CubeAngular`, `Interpolation`, `ObjMesh`, `Twist`, `Bend`, `Extrude`, `Revolve`, `Rock`, `GeneratedTree`, `TreePaper3a`, `TreePaper3b`, `TreePaper3c`, `TreePaper3d`, `ShrubPaper4a`, `ShrubPaper4b`, `TreePaper5a`, `TreePaper5b`, `TreePaper6a`, `TreePaper6b`, `ShrubPaper7`, `TreePaper8`, `TreePaper9`, `TreePaper12`, `TreeCorkYoung`, `TreeCorkMiddleAged`, `TreeCorkOld`, `Count`; `inline constexpr const char* kTestShapeNames[]` | Procedural test shapes; adding a value also needs a display name and a `TestObjectCatalog::applyTestObjectAt` case. |
| `grass::Instance` | `GrassPlacement.hpp` | `glm::vec3 position{0.0f}`, `normal{0.0f, 1.0f, 0.0f}`; `int variant = 0`; `float rotation = 0.0f` | `rotation` is a 0..1 fraction of a full turn around +Y; `constexpr float kDensity = 0.01f` instances per world unit of triangle area. |
| `treebiome::Family` | `TreeBiomeCatalog.hpp` | `Cork = 0`, `Eucalyptus = 1`, `Pine = 2`, `Count = 3`; `constexpr size_t kFamilyCount = 3`, `kGenerations = 3` | Tree family and the catalogue dimensions. |
| `treebiome::PlacementProfile` | `TreeBiomeCatalog.hpp` | `std::array<int, 3> materials{{-1,-1,-1}}`; `glm::vec2 noiseOffset{0.0f}`; `float materialBias[3]{0,0,0}` | Biome gate and forest-potential offset; material list terminated by -1. |
| `treeimpostor::Spot` | `TreeImpostor.hpp` | `glm::vec3 position{0.0f}`, `normal{0.0f, 1.0f, 0.0f}`; `float yaw = 0.0f`, `scale = 1.0f`; `int material = -1`, `generation = 0` | One tree placement. |
| `treeimpostor::ForestPatch` | `TreeImpostor.hpp` | `glm::vec2 center{0.0f}`; `float centerHeight = 0.0f`, `radius = 0.0f`; `int material = -1`; `size_t cells = 0`, `trees = 0`; `float meanScore = 0.0f` | One cohesive forest patch. |
| `treeimpostor::FamilyForest` | `TreeImpostor.hpp` | `treebiome::Family family = Cork`; `std::vector<Spot> spots`; `std::vector<ForestPatch> patches` | Spots and patches for one family. |
| `treeimpostor::ForestLayout` | `TreeImpostor.hpp` | `using ForestLayout = std::array<FamilyForest, treebiome::kFamilyCount>` | Per-family deterministic layout. |
| `OctreeRaymarchNode` | `OctreeRaymarchNode.hpp` | `glm::vec4 sdf0`, `sdf1`, `cubeMinSize`; `glm::ivec4 meta`; `glm::vec4 hsv0`, `hsv1` | 96-byte shader-mirrored surface node (static_assert enforces the size). |
| `OctreeRaymarchRoot` | `OctreeRaymarchRoot.hpp` | `uint32_t nodeIndex = 0`; `int32_t layerId = -1`; `uint32_t kind = 0`, `pad = 0`; `glm::vec4 surfaceMin`, `surfaceMax` | 48-byte root entry; `kind` 0 = Solid, 1 = Water. |
| `OctreeRaymarchPayload` | `OctreeRaymarchPayload.hpp` | `glm::vec4 qef`; `glm::vec4 normal` | 32-byte device-only derived payload, never filled by the host. |
| `GltfWriter::Material` | `GltfWriter.hpp` | `std::string name`; `glm::vec4 baseColor{1.0f}`; `float metallic = 0.0f`, `roughness = 0.85f`; `glm::vec3 emissive{0.0f}`; `int baseColorImage = -1`, `normalImage = -1`; `bool doubleSided = true`, `alphaBlend = false`; `float alpha = 1.0f` | PBR material; image fields are `addImage()` indices. |
| `GltfWriter::Primitive` | `GltfWriter.hpp` | `std::string name`; `int mode = 4` (4 triangles, 0 points), `material = -1`; `std::vector<float> positions`, `normals`, `uvs`, `octreeMat`, `veg`; `std::vector<uint32_t> indices` | `_OCTREE_MAT` = (texture index, hsv.xyz), `_VEG` = (variant, rotation, height scale, 0). |
| `SceneLoaderCallback::LayerImpostorBinding` | `SceneLoaderCallback.hpp` | `size_t layerIndex = 0`; `std::shared_ptr<const LayerImpostor> impostor` | Attached to the live layer after the build. |
| `SceneLoaderCallback::LayerFoliageBinding` | `SceneLoaderCallback.hpp` | `size_t layerIndex = 0`; `std::shared_ptr<const LayerFoliage> foliage` | Attached to the live layer after the build. |
| `LayerFoliage` | `LayerFoliage.hpp` | `std::shared_ptr<const tree::TreeHandler> tree`; `std::vector<Transformation> transforms`; `foliage::TreeFamily family = foliage::TreeFamily::CorkOak`; `uint32_t seedBase = 0`; `std::vector<foliage::FoliageInstance> instances`; `uint64_t settingsHash = 0`; `uint64_t revision = 0` | CPU leaf-card asset attached to one tree layer. `transforms` are the exact model matrices used to stamp the SDF trees and bake the impostors, so cards, branches and billboards align. `settingsHash` is `foliage::hashSettings()` of the loader snapshot; 0 marks a transform-only asset (Test loader). |
| `MusicScene::Capsule` | `MusicScene.hpp` | `glm::vec3 a{0.0f}`, `b{0.0f}`; `float radius = 24.0f`; `int pattern = 1` | `pattern` is 1..9. |
| `wssha1::Sha1` | `WsSha1.hpp` | `uint32_t h[5]`; `uint64_t bitLen = 0`; `uint8_t buf[64]`; `size_t bufLen = 0`; `static uint32_t rol(uint32_t v, int n)`; `void block(const uint8_t* p)`; `void update(const uint8_t* data, size_t len)`; `void final(uint8_t out[20])` | Header-only SHA-1 used by the WebSocket handshake. |
| `landbrush` constants | `LandBrush.hpp` | `constexpr int kLandBrushIndex = 255`, `kNormalBrushIndex = 254`, `kUnderground = -1`, `kRock = 7`, `kSand = 8`, `kSnow = 9`, `kSoftSand = 10` | CPU twin of `LandBrush.glsl`. |

## Free functions

- `std::vector<SceneTextureTriple> sceneTextureTriples()` — the 35 hard-coded texture triples in layer order (new packs append; existing layer indices stay stable).
- `std::vector<SceneMixerDesc> sceneMixerDescs()` — the twelve generated blend layers; targets continue after the source triples.
- `size_t scenePatternMaterialBase()` — first secondary-SDF pattern material for the full app material list (source triples + mixers + paint margin + `kSceneExtraMaterialCount`); content that paints catalogue patterns must use it instead of a literal.
- `uint64_t sceneGrassBrushMask()` — bit `i` set means material `i` seeds grass-blade placement; material indices must stay below 64.
- `std::vector<MaterialProperties> sceneMaterialProperties(size_t materialCount, size_t patternMaterialBase = 0)` — default material properties for `materialCount` layers; `patternMaterialBase` configures the pattern block, and 0 skips it for export tables without the app-only extra materials.
- `SceneCameraPose makeSceneCameraPose(const glm::vec3& position, float yawDeg, float pitchDeg, float rollDeg = 0.0f)` — builds a valid pose with `R = yaw * pitch * roll`.
- `bool grass::isGrassMaterial(uint64_t mask, int brush)` — true when the brush material is in the grass mask.
- `uint32_t grass::xorshift32(uint32_t& state)` — deterministic PRNG step.
- `float grass::randFloat(uint32_t& state)` — uniform float in [0, 1).
- `uint32_t grass::posHash(const glm::vec3& p)` — position hash.
- `uint32_t grass::cellHash(glm::ivec2 c)` — cell hash.
- `float grass::biomeNoise(const glm::vec2& xz)` — biome noise.
- `float grass::perlin2(const glm::vec2& p)` — 2D Perlin, CPU twin of `Perlin2D.glsl`.
- `float grass::heightScaleAt(const glm::vec2& worldXZ)` — per-instance height scale in [0.6, 1.4].
- `void grass::collectSlots(const Geometry& geom, uintptr_t nodeId, uint64_t grassMask, std::vector<uint32_t>& out)` — expands triangles into area-weighted instance slots (3 indices per slot).
- `void grass::placeInstances(const std::vector<glm::vec3>& positions, const std::vector<glm::vec3>& normals, const std::vector<int>& brushes, const std::vector<uint32_t>& slots, uint32_t billboardCount, uint32_t seed, uint64_t grassMask, std::vector<Instance>& out)` — resolves slots into tufts (barycentric sample, dominant-vertex brush test, biome gate, variant/rotation).
- `void grass::placeInstances(const Geometry& geom, const std::vector<uint32_t>& slots, uintptr_t nodeId, uint32_t billboardCount, uint64_t grassMask, std::vector<Instance>& out)` — convenience overload building the parallel arrays and seed from the node pointer.
- `int landbrush::materialIndex(const glm::vec3& pos, const glm::vec3& normal)` — material for a `LAND_BRUSH_INDEX` vertex from world position and unnormalized normal.
- `int landbrush::resolveVertexMaterial(int brush, const glm::vec3& pos, const glm::vec3& normal)` — resolves a stored node brush to the GPU vertex value (underground -> rock; normal brush -> 0 or `DISCARD`; others unchanged).
- `const char* treebiome::familyName(Family family)` — display name.
- `const char* treebiome::generationName(Family family, size_t generation)` — generation display name (cork uses Young/Middle-Aged/Old; others Young/Mature/Old).
- `const char* treebiome::layerName(Family family, size_t generation)` — hidden layer name.
- `treebiome::PlacementProfile treebiome::placementProfile(Family family)` — biome gate for a family.
- `bool treebiome::allowsMaterial(const PlacementProfile& profile, int material)` — biome membership test.
- `float treebiome::materialBias(const PlacementProfile& profile, int material)` — placement bias for a material.
- `float treebiome::worldHeight(Family family, size_t generation)` — young/mature/old world height in metres.
- `int treebiome::trunkMaterial(Family family)` — scene texture-array layer painted on a family's branch capsules (`Bark_006_Grey`, `Bark_005` and `Bark_Pine_003` for cork, eucalyptus and pine; `Bark_006` for the fallback).
- `glm::vec3 treebiome::trunkBarkColor(Family family)` — average albedo of the assigned bark color map, used to tint baked billboard trunks.
- `tree::TreeParameters treebiome::parameters(Family family, size_t generation)` — forest-LOD parameters for one family/generation asset.
- `treeimpostor::ForestLayout treeimpostor::findBiomeForests(const HeightMap& heightMap, const BoundingSphere& mapVolume, size_t treesPerFamily)` — deterministic forest placement for all three families; grid cells and final trunk positions outside the map sphere are rejected.
- `std::shared_ptr<LayerImpostor> treeimpostor::bake(const tree::TreeHandler& handler, const std::vector<Spot>& spots, float worldHeight, uint32_t seed, const glm::vec3& barkColor = glm::vec3(0.30f, 0.21f, 0.13f), const glm::vec3& foliageTint = glm::vec3(1.0f), treebiome::Family family = treebiome::Family::Cork)` — rasterizes the generated tree into a 12x3 view albedo atlas plus a half-resolution 12x3 shading atlas and returns the premultiplied mip chain. Each cell is rendered into the 12x3 view layout; branch pixels use linearised `barkColor`, leaf cards sample the shared `textures/foliage/atlas/leaf_atlas_{color,normal,params}.png` sprites in the same family pair as the near cards (Cork→cells 0/1, Eucalyptus→2/3, Pine→4/5) and are tinted with the near cards' `foliageTint` and per-card shade. The shading atlas stores a view-independent canopy normal with the leaf-normal map detail, leaf/trunk mask and depth AO for runtime re-lighting. Deterministic; null when the handler produced no geometry.
- `std::string wssha1::base64Encode(const uint8_t* data, size_t len)` — Base64 encoder.
- `std::string wssha1::wsAcceptKey(const std::string& clientKey)` — RFC 6455 accept key for a client `Sec-WebSocket-Key`.
- `bool isTreeShape(TestShape shape)` — true for the `GeneratedTree`, paper and cork-oak shape entries.
- `tree::TreePreset treePresetForShape(TestShape shape)` — maps a test shape to its tree preset, or `tree::TreePreset::Count` when it is not a tree shape.
- `TestShape testShapeForTreePreset(tree::TreePreset preset)` — inverse mapping; defaults to `TestShape::GeneratedTree`.
- `using blender_export::ProgressFn = std::function<void(float fraction, const std::string& phase)>` — export progress callback type.
- `blender_export::Stats blender_export::exportSceneToBlender(Scene& scene, const Options& options, const Extras& extras, const ProgressFn& progress = {})` — offline `.glb`/`.blend` export with optional progress callback; declared through `BlenderExport.hpp`.
- `constexpr Layer::Id treeLayerId(size_t family, size_t generation)` — layer id for a tree family/generation.
- `constexpr bool isTreeLayer(Layer::Id id)` — true for the nine hidden tree layers.
- `constexpr size_t treeFamilyOfLayer(Layer::Id id)` — family index of a tree layer.
- `constexpr uint32_t kSceneMixerCount = 12`, `kScenePaintMargin = 2` — material-table layout constants.

## Contracts

- Layer ids are stable keys (wire protocol, GPU per-layer arrays, settings/undo), while layer positions are list order; use `Scene::findLayer()` for ids and `Scene::layerAt()` for positions.
- `LocalScene` keeps removed layers alive in a retired list until the next controlled reset because worker tasks may still hold a `Layer*`; call `stopPools()` before destroying objects captured by enqueued tasks.
- Chunk ids and revisions are deduplicated by `LocalScene`; `buildChunkTopology` returns `UpToDate` for a revision already resident on the GPU.
- Loaders implement `SceneLoaderCallback`; `scene::SceneTab` owns the loader for the tab's lifetime, which keeps persistent listeners valid. See [../scene/API.md](../scene/API.md).
- `GrassPlacement` and `LandBrush` must stay in sync with their GLSL twins (`VegetationPlacement.comp`, `LandBrush.glsl`); `SceneMaterialTable` must match the texture-array layer order.
- `WsClient` is not internally synchronized; `RemoteScene` gives it a single owner. The wire format is documented in [docs/agent-api.md](../docs/agent-api.md); export details live in [docs/blender_export.md](../docs/blender_export.md).
- The folder is deliberately Vulkan-free: the Blender exporter and `bin/server` reuse it without linking the renderer.
