# `utils/` API

Vulkan-free support layer: scene layers/impostors and foliage assets, renderer-independent tree catalogues, Blender export, brush/grass helpers, raymarch tables and the file/network helpers. The scene documents, loaders and application-side scene lifecycle live in [scenes/](../scenes/API.md).

## Classes

### `Layer` (`Layer.hpp`)

One scene layer: owns a shared octree and selects the renderer that publishes its chunks.
- `using Id = int` — stable key for the wire protocol, GPU per-layer arrays and settings/undo history; not the list position.
- `Layer(Id id, std::string name, LayerRendererType renderer, std::shared_ptr<Octree> octree)` — construction.
- `Id id() const` — stable layer id.
- `std::string name() const` / `void setName(const std::string& name)` — display name.
- `LayerRendererType renderer() const` / `void setRenderer(LayerRendererType renderer)` — target renderer.
- `bool enabled() const` / `void setEnabled(bool enabled)` — Render gate. For a chunk-meshed layer it publishes/frees its GPU meshes; for an impostor-backed layer it gates the real SDF root and combines with `impostorEnabled()`: Render on + Impostor off draws real geometry at every distance, Render off + Impostor on draws billboards at every distance, both on use the automatic near/far hand-off, and both off draw neither.
- `bool isGlobal() const` / `void setGlobal(bool global)` — true for MyApp-owned layers shared by the scenes that adopt them (the nine biome tree layers; Madeira opts out); per-scene reset/save/pool shutdown skip them.
- `Octree* octree()` / `const Octree* octree() const` — owned tree.
- `std::shared_ptr<Octree> octreeRef() const` — worker-safe share; keeps the tree alive for an in-flight task.
- `bool hasOctree() const` — whether an octree is attached.
- `std::shared_ptr<const LayerImpostor> impostor() const` / `void setImpostor(std::shared_ptr<const LayerImpostor> impostor)` — far-distance billboard asset.
- `bool impostorEnabled() const` / `void setImpostorEnabled(bool enabled)` — Impostor gate, independent of the Render gate; see the four combinations above.
- `std::shared_ptr<const LayerFoliage> foliage() const` / `void setFoliage(std::shared_ptr<const LayerFoliage> foliage)` — leaf-card asset with one shared per-model card set; retains the source tree and world transforms so the editor can rebuild the template without restamping the SDF.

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
- `void execute(Settings& settings) const` — Minimal (the default) keeps only the primary octree Solid/Water march as a flat base surface (`tessellationEnabled = false`, `displacementEnabled = false`, so no material height displacement or live 3D procedural SDF CSG geometry), disables every secondary ray-march technique (shadows, reflections, refractions, diffuse GI, clouds, generic SDF, wind isosurface, droplets), clears wind trails and sets grass to `GrassMode::None` without touching the tree families; Maximum enables all of those techniques and restores tessellation, true raymarched displacement / 3D procedural SDF CSG, the reference march tiers and bladed grass. The renderer-owned masters for atmospheric rays and wind are applied by `MyApp::applyGraphicsPreset` instead, which also supports the headless `VULKAN_GRAPHICS_QUALITY=maximum|minimal` boot preset and re-applies explicit headless gate overrides (including `VULKAN_DISPLACEMENT=0|1`) after the preset and after scene loads.

### `OctreeRaymarchTable` (`OctreeRaymarchTable.hpp`)

CPU-side owner of one raymarch table revision, handed to `OctreeRaymarchRenderer` for per-frame-slot upload.
- `static constexpr uint32_t FLAG_LEAF = 1u`, `FLAG_PAYLOAD = 1u << 1`, `PRUNED_CHILD_SHIFT = 8u`, `CHILD_TYPE_SHIFT = 16u` — `meta.w` packing flags shared with `RaymarchNodeRecord.glsl`.
- `void clear()` — clears the table, roots, per-layer/active procedural brush lists and the host-only build provenance.
- `uint32_t append(const OctreeRaymarchNode& node)` — appends a record and returns its index; patch parent links afterwards because the vector may reallocate.
- `void setChild(uint32_t parent, int slot, int32_t child)` — sets a stored child index.
- `void setPrunedChild(uint32_t parent, int slot)` — marks a child pruned by the node cap.
- `void setChildType(uint32_t parent, int slot, uint32_t type)` — packs a non-surface child's SpaceType.
- `rebuildActiveProceduralBrushes()` — rebuilds `activeProceduralBrushes` and `activeBrushIndices` as the sorted unique unions of `layerProceduralBrushes` and `layerBrushIndices` (called at the end of full/incremental table builds).
- `namespace octree_raymarch`: `setChild`, `setPrunedChild`, `setChildType` free functions on a plain `std::vector<OctreeRaymarchNode>` — the same absolute-child contract, used by the slice builder before the splice.
- `uint64_t octreeRaymarchTableHash(const OctreeRaymarchTable& table)` — FNV-1a over the uploaded node/root bytes; used by the build log and the incremental-vs-full verification.
- `std::vector<OctreeRaymarchNode> nodes` — stored surface nodes.
- `std::vector<OctreeRaymarchRoot> layerRoots` — one root per rendered layer.
- `std::vector<std::vector<uint32_t>> layerProceduralBrushes` — host-only sorted procedural brush base indices (MSB stripped) referenced by each layer slice, aligned with `layerRoots`; populated while walking stored nodes in `LocalScene::buildRaymarchLayerSlice()` / spliced incrementally.
- `std::vector<uint32_t> activeProceduralBrushes` — host-only sorted union of the per-layer procedural brush bases.
- `std::vector<std::vector<int32_t>> layerBrushIndices` — host-only raw signed brush indices (MSB preserved, including loaded brushes; DISCARD excluded) referenced by each layer slice, aligned with `layerRoots`.
- `std::vector<int32_t> activeBrushIndices` — host-only sorted unique union of raw referenced brush indices; used by `MyApp::preRenderPass()` to sync `ProceduralMaterialGenerator::setActiveSceneBrushes()` so explicit Texture Mixer entries with per-entry MSB are also detected, and to choose the octree shader variant without scanning all catalogue profiles.
- `uint64_t version = 0` — monotonic revision bumped on every rebuild.
- `bool incrementalSafe = false` — host-only: true only after a plain uncapped/global-budget build with no pruned surface child, i.e. every layer slice is independent of the global cap.
- `uint64_t layerSignature = 0` — host-only FNV-1a of the rendered layer list (ids, renderer kinds, enabled/impostor gates, octree pointers); the incremental builder requires an exact match.

### `ForestMask` (`ForestMask.hpp`)
- `ForestMask(glm::vec2 minXZ, glm::vec2 maxXZ, float cellSize)`; `void addRing(std::span<const glm::vec2>)`; `void build()`; `bool contains(float x, float z) const`; `float coverage(float x, float z, float radius) const` / `float coverage(const glm::vec2&, float) const` (local woodland fraction from a summed-area table); `bool empty() const`; `size_t ringCount() const`, `size_t cellCount() const`, `float coverage() const`, `float cellSize() const`, `const glm::vec2& minXZ() const`, `maxXZ() const`, `int width() const`, `height() const` — georeferenced woodland mask; rings are filled with the even-odd rule (holes work by adding the inner ring), rasterized at `cellSize` and queried in constant time.

### `WaterMask` (`WaterMask.hpp`)
- `WaterMask(glm::vec2 minXZ, glm::vec2 maxXZ, float cellSize)`; `void addPolygon(std::span<const glm::vec2>)`; `void addCorridor(std::span<const glm::vec2>, float width)`; `void build()`; `bool empty() const`; `size_t cellCount() const`; `float coverage() const`; `float cellSize() const`; `const glm::vec2& minXZ() const`, `maxXZ() const`; `int width() const`, `height() const` — georeferenced inland-water mask. Polygons and buffered polylines are union-filled (overlaps stay set), rasterized at `cellSize` and queried in constant time; lake holes are not modelled.

### `geojson::Value` (`GeoJsonValue.hpp`)
- `enum class Value::Type { Null, Bool, Number, String, Array, Object }`; `Type type`, `bool boolean`, `double number`, `std::string string`, `std::vector<Value> array`, `std::vector<std::pair<std::string, Value>> object`.
- `const Value* find(std::string_view key) const`, `const std::string* asString() const`, `bool isArray() const`, `bool isObject() const`.
- `bool geojson::parse(const std::string& text, Value& value, std::string& error)`; `bool geojson::parseFile(const std::string& path, Value& value, std::string& error)` — full JSON grammar, no exceptions, malformed input reported through `error`.

### `utm` (`UtmProjection.hpp`)
- `glm::dvec2 utm::forward(double latitude, double longitude, int zone)` — forward Transverse Mercator on WGS 84 for a northern UTM zone.

### `FileReader` (`FileReader.hpp`)

Static whole-file loader.
- `static std::vector<char> readFile(const std::string& filename)` — reads the file; falls back to `bin/<filename>` and throws `std::runtime_error` when neither opens.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `RaymarchDirtyRegion` | `RaymarchDirtyRegion.hpp` | `Layer::Id layer = -1`; `glm::vec3 min{0}`, `max{0}`; `bool valid = false`; `bool wholeLayer = false` | One pending paint/terrain edit: the layer whose slice is rebuilt and the world AABB used to scope the vegetation bucket merge. Two layers (or a layer-list change) set the full-rebuild flag instead. |
| `RaymarchBuildMode` | `RaymarchBuildMode.hpp` | `Full`, `Incremental` | Which table/vegetation build path produced the published revision. |
| `Layer::Id` | `Layer.hpp` | `using Id = int` | Stable key, not the list position. |
| `LayerImpostorInstance` | `LayerImpostorInstance.hpp` | `glm::vec3 position{0.0f}`, `normal{0.0f, 1.0f, 0.0f}`, `tint{1.0f}`; `float yaw = 0.0f` (radians), `scale = 1.0f`, `sway = 1.0f` | One billboard placement; `sway = 0` makes a static landmark rigid. |
| `treeimpostor::Solid` | `TreeImpostorSolid.hpp` | `Shape shape` (`Box`, `Capsule`, `Ellipsoid`); `glm::vec3 center`, `halfExtents`, `a`, `b`; `float r1`, `r2`; `glm::vec3 color` | Canonical solid rendered into a static-object impostor atlas; `Shape` stays nested. |
| `LayerImpostorAtlas` | `LayerImpostorAtlas.hpp` | `std::vector<uint8_t> atlas` (premultiplied albedo base level), `std::vector<std::vector<uint8_t>> mips` (levels 1..11), `std::vector<uint8_t> normalAtlas` (octahedral normal RG + leaf mask B + AO A); `float canonicalHeight = 1.0f`, `canonicalWidth = 1.0f`; `uint64_t revision = 0` | Immutable CPU atlas shared by every placement/sample using one baked tree or landmark model. Colour base 3072x1024 = 12.0 MiB, full mip chain 16.0 MiB; shading atlas 1536x512 = 3.0 MiB. The cache owns these across Main/Lisbon/Madeira. |
| `LayerImpostor` | `LayerImpostor.hpp` | `static constexpr uint32_t kAtlasColumns = 12`, `kAtlasRows = 4`, `kViewCount = 48`, `kTileSize = 256`, `kAtlasWidth = 3072`, `kAtlasHeight = 1024`; `static constexpr uint32_t kNormalTileSize = 128`, `kNormalAtlasWidth = 1536`, `kNormalAtlasHeight = 512`, `static constexpr uint64_t kNormalAtlasBytes`; `static constexpr float kRowPitchRadians[4]` = 6/22/42/90 degrees; `static constexpr float kWidthMargin = 1.30f`, `kCellFill = 0.78f`; `static constexpr uint32_t kMipLevels = 12`, `static constexpr uint64_t kMipChainBytes`; `std::shared_ptr<const LayerImpostorAtlas> atlasData`; `std::vector<LayerImpostorInstance> instances`; `float impostorDistance = 0.0f` (0 = Settings default); `uint64_t revision = 0`; `const LayerImpostorAtlas* atlas() const`; `float canonicalHeight() const`, `canonicalWidth() const`; `bool valid() const`, `bool validNormalAtlas() const`, `bool hasMipChain() const`; `static constexpr uint32_t mipWidth(uint32_t)`, `mipHeight(uint32_t)` | Per-layer placements over a shared atlas. `valid()` checks the shared albedo base level, `validNormalAtlas()` the shading atlas, `hasMipChain()` verifies every colour mip level's exact size. A scene forest creates one `LayerImpostor` per tree layer with its own `instances` but the same `atlasData`. |
| `LayerRendererType` | `LayerRendererType.hpp` | `Solid = 0`, `Water = 1`, `Video = 2` | Selects the GPU pipeline a layer's chunks are published into. |
| `BrushControlMode` | `BrushControlMode.hpp` | `TRANSLATE`, `AIM`, `SCALE`, `TEXTURE`, `ATTRIBUTE`, `COLOR`, `MODE_COUNT` | Shared brush control mode. |
| `BrushPaintMode` | `BrushPaintMode.hpp` | `ADD`, `REMOVE`, `PAINT`, `MODE_COUNT` | Shared brush paint mode. |
| `BrushDragMode` | `BrushDragMode.hpp` | `DRAG`, `CLICK`, `MODE_COUNT` | Brush interaction mode. |
| `TestShape` | `TestShape.hpp` | `Cube = 0`, `Tetrahedron`, `Octrahedron`, `Dodecahedron`, `Icosahedron`, `StarTetrahedron`, `StarOctahedron`, `StarDodecahedron`, `StarIcosahedron`, `StarHexahedron`, `Pyramid`, `Torus`, `Cone`, `Cylinder`, `TaperedCylinder`, `TaperedCapsule`, `Mirror`, `PerlinDistort`, `PerlinCarve`, `RidgedNoiseDistort`, `RidgedNoiseCarve`, `SineDistort`, `VoronoiDistort`, `VoronoiDistortInverse`, `SvgExtrusion`, `SdfGivenCube`, `VideoCube`, `SweptOctrahedron`, `DirectionalSphereTriangles`, `DirectionalSphereHexagons`, `DirectionalSpherePerlin`, `DirectionalSphereVoronoi`, `DirectionalSphereTetrahedron`, `DirectionalSphereCube`, `DirectionalSphereOctahedron`, `DirectionalSphereDodecahedron`, `DirectionalSphereIcosahedron`, `DirectionalSphereRidged`, `CubeProjectionX`, `CubeProjectionY`, `CubeProjectionZ`, `CubeAngular`, `Interpolation`, `ObjMesh`, `Twist`, `Bend`, `Extrude`, `Revolve`, `Rock`, `GeneratedTree`, `TreePaper3a`, `TreePaper3b`, `TreePaper3c`, `TreePaper3d`, `ShrubPaper4a`, `ShrubPaper4b`, `TreePaper5a`, `TreePaper5b`, `TreePaper6a`, `TreePaper6b`, `ShrubPaper7`, `TreePaper8`, `TreePaper9`, `TreePaper12`, `TreeCorkYoung`, `TreeCorkMiddleAged`, `TreeCorkOld`, `CompositeBrush`, `GrassSandSphere`, `CompositeBlend`, `VideoSphere1`, `VideoSphere2`, `VideoSphere3`, `VideoCube1`, `VideoCube2`, `VideoCube3`, `Text`, `RevolveX`, `RevolvedVesica`, `TriangularPrism`, `HexagonalPrism`, `CappedTorus`, `ChainLink`, `Prism3`, `Prism4`, `Prism5`, `Prism6`, `Prism7`, `Prism8`, `Prism9`, `Prism10`, `Count` (Cube inserted first; all pre-existing entries shift by one); `inline constexpr const char* kTestShapeNames[]` | Procedural test shapes; adding a value also needs a display name and a `TestObjectCatalog::applyTestObjectAt` case. `Text` uses `types/TestTextConfig.hpp` and the existing `text/FontFace` + `text/GlyphDistanceFunction` path; `RevolveX` revolves the font glyph `X` via `text::GlyphProfile2D` + `RevolveDistanceFunction`, `RevolvedVesica` uses `RevolvedVesicaDistanceFunction`, and the prism/torus/chain-link entries use their matching analytic SDF primitives. `TriangularPrism`/`HexagonalPrism` keep their original definitions, while `Prism3`..`Prism10` stamp the generic `PrismDistanceFunction` for each side count N=3..10. `Twist` is the twisted-cube test shape. |
| `grass::Instance` | `GrassInstance.hpp` | `glm::vec3 position{0.0f}`, `normal{0.0f, 1.0f, 0.0f}`; `int variant = 0`; `float rotation = 0.0f`; `int material = 0` | `rotation` is a 0..1 fraction of a full turn around +Y. `material` is the dominant terrain material under the tuft (dominant-barycentric-vertex brush test), carried in the instance normal's `.w` by the renderer for the texture-driven blade tint; the 32-byte instance stride is unchanged. `constexpr float grass::kDensity = 0.01f` (instances per world unit of triangle area) stays in `GrassPlacement.hpp`. |
| `treebiome::Family` | `TreeBiomeFamily.hpp` | `Cork = 0`, `Eucalyptus = 1`, `Pine = 2`, `Count = 3`; `constexpr size_t kFamilyCount = 3`, `kGenerations = 3` | Tree family and the catalogue dimensions. |
| `treebiome::PlacementProfile` | `TreeBiomePlacementProfile.hpp` | `std::array<int, 3> materials{{-1,-1,-1}}`; `glm::vec2 noiseOffset{0.0f}`; `float materialBias[3]{0,0,0}` | Biome gate and forest-potential offset; material list terminated by -1; built by `placementProfile()`. |
| `treeimpostor::Spot` | `TreeImpostorSpot.hpp` | `glm::vec3 position{0.0f}`, `normal{0.0f, 1.0f, 0.0f}`; `float yaw = 0.0f`, `scale = 1.0f`; `int material = -1`, `generation = 0` | One tree placement. |
| `treeimpostor::ForestPatch` | `TreeImpostorForestPatch.hpp` | `glm::vec2 center{0.0f}`; `float centerHeight = 0.0f`, `radius = 0.0f`; `int material = -1`; `size_t cells = 0`, `trees = 0`; `float meanScore = 0.0f` | One cohesive forest patch. |
| `treeimpostor::FamilyForest` | `TreeImpostorFamilyForest.hpp` | `treebiome::Family family = Cork`; `std::vector<Spot> spots`; `std::vector<ForestPatch> patches` | Spots and patches for one family. |
| `treeimpostor::ForestLayout` | `TreeImpostorFamilyForest.hpp` | `using ForestLayout = std::array<FamilyForest, treebiome::kFamilyCount>` | Per-family deterministic layout. |
| `OctreeRaymarchNode` | `OctreeRaymarchNode.hpp` | `glm::vec4 sdf0`, `sdf1`, `cubeMinSize`; `glm::ivec4 meta`; `glm::vec4 hsv0`, `hsv1` | 96-byte shader-mirrored surface node (static_assert enforces the size). |
| `OctreeRaymarchRoot` | `OctreeRaymarchRoot.hpp` | `uint32_t nodeIndex = 0`; `int32_t layerId = -1`; `uint32_t kind = 0`, `pad = 0`; `glm::vec4 surfaceMin`, `surfaceMax` | 48-byte root entry; `kind` 0 = Solid, 1 = Water. |
| `GltfWriter::Material` | `GltfWriter.hpp` | `std::string name`; `glm::vec4 baseColor{1.0f}`; `float metallic = 0.0f`, `roughness = 0.85f`; `glm::vec3 emissive{0.0f}`; `int baseColorImage = -1`, `normalImage = -1`; `bool doubleSided = true`, `alphaBlend = false`; `float alpha = 1.0f` | PBR material; image fields are `addImage()` indices. |
| `GltfWriter::Primitive` | `GltfWriter.hpp` | `std::string name`; `int mode = 4` (4 triangles, 0 points), `material = -1`; `std::vector<float> positions`, `normals`, `uvs`, `octreeMat`, `veg`; `std::vector<uint32_t> indices` | `_OCTREE_MAT` = (texture index, hsv.xyz), `_VEG` = (variant, rotation, height scale, 0). |
| `LayerFoliage` | `LayerFoliage.hpp` | `std::shared_ptr<const tree::TreeHandler> tree`; `std::vector<Transformation> transforms`; `foliage::TreeFamily family = foliage::TreeFamily::CorkOak`; `glm::vec3 tint{1.0f}`; `uint32_t seedBase = 0`; `std::shared_ptr<const std::vector<foliage::FoliageInstance>> cards`; `uint64_t settingsHash = 0`; `uint64_t revision = 0` | CPU leaf-card asset attached to one tree/plant layer. `cards` is ONE shared local-space card set for this model; every transform in `transforms` reuses it. `transforms` are the exact model matrices used to stamp the SDF geometry and bake the impostors, so cards, branches and billboards align. `tint` multiplies the card atlas colour per layer (desert plant blooms/succulents); white keeps the authored tree-foliage look. `settingsHash` is `foliage::hashSettings()` of the loader snapshot; empty `cards` marks a transform-only asset (Test loader). |
| `wssha1::Sha1` | `WsSha1.hpp` | `uint32_t h[5]`; `uint64_t bitLen = 0`; `uint8_t buf[64]`; `size_t bufLen = 0`; `static uint32_t rol(uint32_t v, int n)`; `void block(const uint8_t* p)`; `void update(const uint8_t* data, size_t len)`; `void final(uint8_t out[20])` | Header-only SHA-1 used by the WebSocket handshake. |
| `landbrush` constants | `LandBrush.hpp` | `constexpr int kLandBrushIndex = 255`, `kNormalBrushIndex = 254`, `kUnderground = -1`, `kRock = 7`, `kSand = 8`, `kSoftSand = 10` | CPU twin of `LandBrush.glsl`. |

## Free functions

- `float vegetation::clumpAt(float x, float y, float z)` / `float vegetation::clumpAt(const glm::vec3& p)` — deterministic world-space grass clump density in [0.55,1] (0.55 = clearing, 1 = dense clump) from a four-term rotated sinusoid field; `float vegetation::clumpSmoothstep(float e0, float e1, float x)` is its smoothstep helper. Mirrors `shaders/includes/vegetation/VegetationClump.glsl`; consumed by `app::buildVegetationSamples()` for per-candidate rejection and by the `VegetationClump` debug view.

- `bool grass::isGrassMaterial(const std::array<uint64_t, 2>& mask, int brush)` — true when the brush is valid and its base material index (`brushBaseIndex`, MSB ignored) is 0-127 and set in the grass mask; procedural grass brushes use the same mask.
- `uint32_t grass::xorshift32(uint32_t& state)` — deterministic PRNG step.
- `float grass::randFloat(uint32_t& state)` — uniform float in [0, 1).
- `uint32_t grass::posHash(const glm::vec3& p)` — position hash.
- `uint32_t grass::cellHash(glm::ivec2 c)` — cell hash.
- `float grass::biomeNoise(const glm::vec2& xz)` — biome noise.
- `float grass::perlin2(const glm::vec2& p)` — 2D Perlin, CPU twin of `Perlin2D.glsl`.
- `float grass::heightScaleAt(const glm::vec2& worldXZ)` — per-instance height scale in [0.6, 1.4].
- `void grass::collectSlots(const Geometry& geom, uintptr_t nodeId, const std::array<uint64_t, 2>& grassMask, std::vector<uint32_t>& out)` — expands triangles into area-weighted instance slots (3 indices per slot).
- `void grass::placeInstances(const std::vector<glm::vec3>& positions, const std::vector<glm::vec3>& normals, const std::vector<int>& brushes, const std::vector<uint32_t>& slots, uint32_t billboardCount, uint32_t seed, const std::array<uint64_t, 2>& grassMask, std::vector<Instance>& out)` — resolves slots into tufts (barycentric sample, dominant-vertex brush test, biome gate, variant/rotation) and stores the dominant brush in `Instance::material` for the blade tint.
- `void grass::placeInstances(const Geometry& geom, const std::vector<uint32_t>& slots, uintptr_t nodeId, uint32_t billboardCount, const std::array<uint64_t, 2>& grassMask, std::vector<Instance>& out)` — convenience overload building the parallel arrays and seed from the node pointer.
- `int landbrush::materialIndex(const glm::vec3& pos, const glm::vec3& normal)` — material for a `LAND_BRUSH_INDEX` vertex from world position and unnormalized normal. Flat ground uses the 15-entry dry highland palette (grass 001/003/004/005, ground grass, forest ground 002/003, forest floor, leaves, dirt 007/008, dirt 006, pebbles 005/006, canyon rock) above the sand band; an 8-entry shore palette (mud 001, wet ground 002/003, mud rocks, wet pebbles, pebbles 005, sand 007/002) is selected only at or below 6 m above the water line. Stone paths are not classified by the Land Brush. Steep faces use the seven-entry rock palette (Rough_rock_021/006/018/001, rock moss, wet rocks, canyon rock), with wet rock resolved to dry rock above the water line. The fields run at ~600 m and ~830 m dominant wavelengths, with one generated seam per consecutive palette pair.
- `float landbrush::treeDensity(int material)` — normalized tree-cover potential: 1.0 on leaf litter, 0.9 on forest floor, 0.72 on forest ground, 0.55 on grass, 0.45-0.5 on dirt/pebbles, 0.4 on mud/wet ground, 0.35 on wet pebbles, 0.2 on sand (stone paths are no longer classified, but the table value remains for manually painted materials), 0.0 on rock; seam mixers average their two sources. The forest placement uses it to make leaf biomes dense and every other soft biome sparse.
- `int landbrush::resolveVertexMaterial(int brush, const glm::vec3& pos, const glm::vec3& normal)` — resolves a stored node brush to the GPU vertex value (underground -> rock; normal brush -> 0 or `DISCARD`; others unchanged). The LandBrush/NormalBrush sentinel checks use the low 31-bit base and preserve a procedural MSB on the resolved material; a `makeProceduralBrush(LAND_BRUSH_INDEX)` terrain brush therefore classifies normally and keeps the procedural flag.
- `const char* treebiome::familyName(Family family)` — display name.
- `const char* treebiome::generationName(Family family, size_t generation)` — generation display name (cork uses Young/Middle-Aged/Old; others Young/Mature/Old).
- `const char* treebiome::layerName(Family family, size_t generation)` — hidden layer name.
- `treebiome::PlacementProfile treebiome::placementProfile(Family family)` — biome gate for a family.
- `float treebiome::materialBias(const PlacementProfile& profile, int material)` — placement bias for a material.
- `float treebiome::worldHeight(Family family, size_t generation)` — young/mature/old world height in realistic metres: Cork 6/12/18 m, Eucalyptus 9/20/34 m, Pine 5/10/16 m.
- `float treebiome::forestMeshMinSize(Family family, size_t generation)` — forest-LOD octree leaf size derived from the metre tree height (`clamp(height × 0.05, 0.35, 1.70)` m); used by `treebiome::parameters()` and the species-profile forest path so realistic trees keep the historical detail ratio.
- `int treebiome::trunkMaterial(Family family)` — scene texture-array layer painted on a family's branch capsules (`Bark_006_Grey`, `Bark_005` and `Bark_Pine_003` for cork, eucalyptus and pine; `Bark_006` for the fallback).
- `glm::vec3 treebiome::trunkBarkColor(Family family)` — average albedo of the assigned bark color map, used to tint baked billboard trunks.
- `tree::TreeParameters treebiome::parameters(Family family, size_t generation)` — forest-LOD parameters for one family/generation asset, with `meshMinSize` set to `forestMeshMinSize(family, generation)`.
- `treeimpostor::ForestLayout treeimpostor::findBiomeForests(const HeightMap& heightMap, const BoundingSphere& mapVolume, size_t treesPerFamily, const ForestMask* forestMask = nullptr, const MaterialVegetationContext* vegetation = nullptr, bool fullDensity = false)` — deterministic forest placement for all three families; grid cells and final trunk positions outside the map sphere are rejected. With a mask the placement is a **full-density 32 m scatter**: eligible woodland cells are visited in hash order and assigned to one of the three family passes, and each family emits up to `treesPerFamily` jittered candidates, so a capped budget spreads over the whole region instead of filling the grid row by row; cells and trunks outside the mapped woodland are rejected too, and the grass-material gate becomes a land/slope gate. The grove search, grove potential and per-grove quota are bypassed in mask mode; `fullDensity` applies the same 32 m lattice to the unmasked Main/Open World map using the material/slope/forest-potential gates (they still drive the historical unmasked grove path when it is false). When `vegetation` is non-null, each candidate samples the same two-level Material Group mix as the terrain shader: `density.w` replaces `landbrush::treeDensity(material)`, `ForestConfiguration::minSpacing` replaces the density-derived spacing constant (clamped to 2-60 m), `treeCandidateAccepted` gates clearings/clustering deterministically, `minNormalY` adds the slope gate and `scaleMin`/`scaleMax` replace the 0.80-1.20 spot scale. Null keeps the legacy table (the Lisbon/Madeira scene forests).
- `std::shared_ptr<const LayerImpostorAtlas> treeimpostor::bakeAtlas(const tree::TreeHandler& handler, uint32_t seed, const glm::vec3& barkColor = glm::vec3(0.30f, 0.21f, 0.13f), const glm::vec3& foliageTint = glm::vec3(1.0f), treebiome::Family family = treebiome::Family::Cork, const std::vector<Solid>& solids = {})` — rasterizes the generated tree into the shared 12x4 albedo atlas and half-resolution shading atlas, including the premultiplied mip chain. Branch pixels use linearised `barkColor`; leaf cards sample the shared leaf atlases in the family pair (Cork→cells 0/1, Eucalyptus→2/3, Pine→4/5) and are tinted with `foliageTint`. `solids` adds boxes/capsules/ellipsoids for static landmarks. Deterministic; null when the handler and solids produce no geometry.
- `std::shared_ptr<const LayerImpostorAtlas> treeimpostor::bakeAtlas(const tree::TreeHandler& handler, uint32_t seed, const glm::vec3& barkColor, const glm::vec3& foliageTint, int leafCellBase, const std::vector<Solid>& solids = {})` — plant overload: same baker and atlas layout with an explicit leaf-atlas cell-pair base (0/2/4, clamped to 0..4) instead of a tree family. The desert plant cache uses it so cacti/succulents share the tree impostor renderer and instance technique.
- `std::vector<LayerImpostorInstance> treeimpostor::makeInstances(const LayerImpostorAtlas& atlas, const std::vector<Spot>& spots, float worldHeight)` — creates per-placement billboard records from a baked atlas.
- `std::shared_ptr<LayerImpostor> treeimpostor::bake(...)` — convenience wrapper: `bakeAtlas()` plus `makeInstances()` for one placement set. Landmark loaders use this; scene forests share the atlas and call `makeInstances()` themselves.
- `std::string wssha1::base64Encode(const uint8_t* data, size_t len)` — Base64 encoder.
- `std::string wssha1::wsAcceptKey(const std::string& clientKey)` — RFC 6455 accept key for a client `Sec-WebSocket-Key`.
- `bool isTreeShape(TestShape shape)` — true for the `GeneratedTree`, paper and cork-oak shape entries.
- `tree::TreePreset treePresetForShape(TestShape shape)` — maps a test shape to its tree preset, or `tree::TreePreset::Count` when it is not a tree shape.
- `TestShape testShapeForTreePreset(tree::TreePreset preset)` — inverse mapping; defaults to `TestShape::GeneratedTree`.
- `using blender_export::ProgressFn = std::function<void(float fraction, const std::string& phase)>` — export progress callback type.
- `blender_export::Stats blender_export::exportSceneToBlender(Scene& scene, const Options& options, const Extras& extras, const ProgressFn& progress = {})` — offline `.glb`/`.blend` export with optional progress callback; declared through `BlenderExport.hpp`.

## Contracts

- Layer ids are stable keys (wire protocol, GPU per-layer arrays, settings/undo), while layer positions are list order; resolve ids through the owning scene document rather than by index (see [scenes/API.md](../scenes/API.md)).
- `GrassPlacement` and `LandBrush` must stay in sync with their GLSL twins (`VegetationPlacement.comp`, `LandBrush.glsl`); `scenes/SceneMaterialTable` must match the texture-array layer order.
- `treeimpostor::findBiomeForests` and the raymarch-node grass density consume the CPU `MaterialVegetationContext`; its `MaterialMixEvaluator` masks are the CPU twin of the terrain shader's `MaterialMixCore.glsl`, and the rule table itself lives in `scenes/SceneVegetationRules`. Keep the two in sync when the blend changes.
- `WsClient` is not internally synchronized; `scenes/RemoteScene` gives it a single owner. The wire format is documented in [docs/specs/agent-api.md](../docs/specs/agent-api.md); export details live in [docs/specs/blender_export.md](../docs/specs/blender_export.md).
- Scene documents and loaders live in [scenes/](../scenes/API.md): `Scene`/`LocalScene`/`RemoteScene` and the loader contract are documented there, while this folder keeps the layer, impostor, foliage and raymarch types they consume.
- The folder is deliberately Vulkan-free: the Blender exporter and `bin/server` reuse it without linking the renderer.
