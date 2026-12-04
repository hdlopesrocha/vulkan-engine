# `scene/` API

Scene documents and the application-side scene lifecycle: tabs, the `SceneHost` boundary, procedural scene type registration, pattern-material ownership, debug overlays and the tiled window layout.

## Classes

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
- `void requestLoadFile(std::string path)` — defer loading a `.scene` bundle.
- `void requestTestShape(TestShape shape)` — rebuilds the active Test tab with the selected shape; ignored for other types and deferred while content is busy.
- `void requestTestShape(TestShape shape, const tree::TreeParameters& treeParams)` — same, snapshotting the tree inputs for the rebuild.
- `void setActiveTreeParams(const tree::TreeParameters& treeParams)` — stores live tree inputs on the active Test tab without rebuilding.
- `void setCameraPoseOverride(bool enabled)` — an explicit `VULKAN_CAMERA` pose wins over loader-provided poses.
- `bool contentLoading() const` — content build thread active.
- `bool contentReady() const` — active tab content is ready.
- `bool contentBusy() const` — loading or another blocking application-side job is in progress.
- `const std::string& contentError() const` — last content error.
- `bool contentIsFile() const` — active content came from a file.
- `const std::string& contentPath() const` — file path of file-backed content.
- `float contentElapsedSeconds() const` — elapsed content-build time.
- `bool takeLoadedSettings(Settings& out)` — transfers the `Settings` block written by a file load to the host.
- `void poll()` — main-thread pump: consumes finished builds and deferred requests after present, never during a frame.

### `SceneHost` (`SceneManager.hpp`)

Application-side hooks implemented by `MyApp`; the host owns Vulkan/GPU state and renderer wiring.
- `virtual ~SceneHost() = default` — polymorphic destruction.
- `virtual void prepareContentLoad(SceneTab& tab) = 0` — main thread, before a build: quiesce/evict GPU state and prepare layer handlers for the tab being rebuilt.
- `virtual void prepareLoadOptions(LoadOptions& options) = 0` — main thread: fill material indices/options for the loader factory.
- `virtual LoadContext makeLoadContext(SceneTab& tab) = 0` — main thread: snapshot per-layer handlers and current settings.
- `virtual void contentLoadFinished(SceneTab& tab, bool ok) = 0` — main thread, after the build joined: finalize GPU/CPU wiring.
- `virtual void prepareTabSwitch(SceneTab& from, SceneTab& to) = 0` — main thread: evict the outgoing tab's GPU state.
- `virtual void finishTabSwitch(SceneTab& to) = 0` — main thread: rebind and re-emit the incoming tab.
- `virtual bool gpuBusy() const` — extra application-side work that must block tab/content requests; default `false`.
- `virtual void tabCreated(SceneTab&)` — notification hook; default empty.
- `virtual void tabAboutToClose(SceneTab&)` — notification hook; default empty.

### `SceneTab` (`SceneTab.hpp`)

One independently owned scene document: CPU octrees/chunk state, persisted camera, source loader and the procedural type that produced it; copy-disabled.
- `SceneTab(std::string typeId, std::string name, std::unique_ptr<World> world, const Camera& camera)` / `~SceneTab()` — takes ownership of the world and copies the camera.
- `SceneTab(const SceneTab&) = delete` / `SceneTab& operator=(const SceneTab&) = delete` — no copying.
- `World& world()` / `const World& world() const` — owned world.
- `Camera& camera()` / `const Camera& camera() const` — persisted camera.
- `const std::string& typeId() const` / `void setTypeId(std::string typeId)` — registered scene type id.
- `const std::string& name() const` / `void setName(std::string name)` — tab display name.
- `TestShape testShape() const` / `void setTestShape(TestShape shape)` — selected test shape.
- `const tree::TreeParameters& treeParams() const` / `void setTreeParams(const tree::TreeParameters& params)` — tree-generation inputs.
- `bool contentReady() const` / `void setContentReady(bool ready)` — atomic content-ready flag.
- `const std::string& sourcePath() const` / `void setSourcePath(std::string path)` — file this tab was loaded from, empty for procedural tabs.
- `SceneLoaderCallback* loader() const` / `void setLoader(std::unique_ptr<SceneLoaderCallback> loader)` — loader kept alive so a persistent event listener stays valid; file/empty tabs have no loader.

### `SceneMaterialController` (`SceneMaterialController.hpp`)

Owns the application-global nine secondary-SDF pattern material slots shared by `MusicScene` and the catalogue scenes.
- `using UploadFn = std::function<void(size_t, const MaterialProperties&)>` — uploads one material index to the GPU.
- `SceneMaterialController(std::vector<MaterialProperties>& materials, UploadFn upload)` — binds the material array and upload callback.
- `void setPatternBase(size_t base)` / `size_t patternBase() const` — first of the nine pattern slots (`materialCount - 9`).
- `void configurePatterns(bool musicScene)` — `true` points the patterns along the `MusicScene` capsule axes and enables displacement; `false` restores the authored catalogue defaults.
- `void updateMusic(const MusicAudioFrame& frame)` — modulates the nine pattern materials; no-op while the frame is not playing.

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

### `SceneTypeRegistry` (`SceneType.hpp`)

Registry of procedural scene factories and presentation metadata; new scenes are added by registering a `SceneType`.
- `void add(SceneType type)` — registers a type; throws `std::invalid_argument` for an empty or duplicate id.
- `const SceneType* find(const std::string& id) const` — registered type or `nullptr`.
- `const std::vector<SceneType>& all() const` / `bool empty() const` — iteration helpers.
- `static SceneTypeRegistry builtins()` — the engine's built-in procedural scenes (empty, main, open world, Lisbon, test, music, pattern/blend/displacement test).

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `MusicAudioFrame` | `SceneMaterialController.hpp` | `float amplitude`, `bass`, `mid`, `high`, `beat`; `bool playing` | Compact per-frame music analysis consumed by the material layer. |
| `LoadOptions` | `SceneType.hpp` | `TestShape testShape`; `int videoBrushIndex`; `int sdfGivenBrushIndex`; `size_t patternMaterialBase`; `Settings* settings`; `tree::TreeParameters treeParams`; `bool keepCamera` | Parameters a loader may need from the app; `keepCamera` keeps the live camera instead of applying the loader pose. |
| `SceneType` | `SceneType.hpp` | `std::string id`, `displayName`; `std::function<std::unique_ptr<SceneLoaderCallback>(const LoadOptions&)> makeLoader`; `std::function<SceneCameraPose(const LoadOptions&)> cameraPose`; `bool testShapePicker`, `musicReactive`, `editable` | A type is a factory + presentation metadata, not a class hierarchy. |
| `LoadContext` | `SceneManager.hpp` | `std::vector<Octree::OctreeNodeDataHandler> updateHandlers`, `deleteHandlers`; `int videoBrushIndex`, `sdfGivenBrushIndex`; `size_t patternMaterialBase`; `Settings* settings` | Everything the manager needs for one content build; snapshot on the main thread. |
| `SceneWindowLayout::Rect` | `SceneWindowLayout.hpp` | `float x`, `y`, `w`, `h` | Pane/handle rectangle. |
| `SceneWindowLayout::SplitHandle` | `SceneWindowLayout.hpp` | `int id`; `Rect rect`, `parent`; `bool vertical`; `float ratio` | `rect` is the grab area centred on the divider; `vertical` means children side by side. |

## Contracts

- Built-in type ids are the string constants `scene::kEmptyType` (`"empty"`), `kMainType` (`"main"`), `kOpenWorldType` (`"open-world"`), `kLisbonType` (`"lisbon"`), `kTestType` (`"test"`), `kMusicType` (`"music"`), `kPatternTestType` (`"pattern-test"`), `kBlendTestType` (`"blend-test"`) and `kDisplacementTestType` (`"displacement-test"`).
- `SceneHost` is implemented by `MyApp`: it quiesces GPU state before a build, snapshots layer handlers and material slots, and finalizes or switches tabs on the main thread. `SceneManager` itself stays CPU-only and testable.
- `SceneTab` keeps its `SceneLoaderCallback` alive so a loader-owned event listener (for example the Main scene's infinite terrain) outlives the content build.
- `SceneManager::stopPools()` is terminal because thread pools cannot restart; it is only for shutdown or the device-lost path.
- The tiled workspace and its per-pane rendering are described in [docs/scene-windows.md](../docs/scene-windows.md); loaders and their contract are in [../utils/API.md](../utils/API.md).
