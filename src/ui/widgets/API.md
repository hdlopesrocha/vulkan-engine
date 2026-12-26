# `src/ui/widgets/` API

### `Widget` (`Widget.hpp`) and `WidgetCategory` (`WidgetCategory.hpp`)
- `Widget(const std::string& title, WidgetCategory category, const std::string& icon = {})`
- `Widget(const std::string& title, WidgetCategory category, const char8_t* icon)`
- `virtual void render() = 0`; `bool isVisible() const`; `void show()`; `void hide()`
- `bool isAvailable() const`; `void setAvailable(bool available)` — scene/type availability independent of the user's open/closed visibility; unavailable widgets are skipped by `WidgetManager::renderAll()`, `renderAllExcept()` and `renderMenuItems()`.
- `const std::string& title() const`; `WidgetCategory category() const`; `std::string displayTitle() const`
- Protected `bool& openFlag()`.
- `enum class WidgetCategory { Scene, World, Rendering, Materials, Geometry, Input, Media, Diagnostics, Animation, Count }`; `Widget::categoryLabel(WidgetCategory)`.

### `WidgetManager` (`WidgetManager.hpp`)
- `addWidget(std::shared_ptr<Widget>)` — sorts by category then title.
- `renderAll()`, `renderAllExcept(const std::vector<Widget*>&)`.
- `renderMenu()` — top-level `Panels` menu with one category submenu per non-empty `WidgetCategory`.
- `renderMenuItems()` — categorized entries for embedding in an existing menu.

### Input helpers (`components/InputHelpers.hpp`, `ImGuiComponents` namespace)
`CheckboxField`, `SliderFloatField`, `SliderFloat2Field`, `SliderFloat3Field`,
`SliderFloat4Field`, `SliderIntField`, `SliderInt2Field`, `SliderInt3Field`,
`DragFloatField`, `DragFloat3Field`, `DragIntField`, `ColorEdit3Field`,
`ColorEdit4Field`, `ComboField`, `InputTextField`, `InputTextMultilineField`,
`InputIntField`, `InputFloatField`, `ButtonField`, `ToggleButtonField`,
`RadioField`, `SelectionMenuField`, `FieldLabel`, `SeparatorField`,
`TooltipOnHover`.

### `SettingsWidget` (`SettingsWidget.hpp`)
- `explicit SettingsWidget(Settings&, AtmosphereSettings* = nullptr, CloudSettings* = nullptr, SkySettings* = nullptr, SurfaceMappingManager* = nullptr, SettingsDocument* = nullptr)` — **Renderer Settings** panel (`WidgetCategory::Rendering`). `render()` includes the **Grass** representation combo (`Bladed`, `None`, `SDF Repetition`) bound to `Settings::grassMode`, and a collapsible **SDF Vegetation** header editing `Settings::sdfVegetation` (`SDF Leaves` checkbox; `Patch Size` 0.5..12 m; `Grass Height` 0.35..1; `Coverage` 0..1; `Wind Response` 0..1.5; `Flowers` 0..0.5; `Small Plants` 0..0.5; `Leaf Density` 0..1; `Leaf Wind` 0..1.5), alongside the existing rendering/SDF/raycast/mapping controls.

### Volumetric Lighting panel (`weather/VolumetricLightingWidget.hpp`)
- `explicit VolumetricLightingWidget(VolumetricSunlightSettings& settings)` — dedicated panel editing the persisted `Settings::volumetricSunlight` block; `renderContent()` exposes eight presets, enable/crepuscular, intensity/scattering/distance/density/resolution/samples/early-out, sun/shadow/shaft controls, Rayleigh/Mie/anisotropy/forward/backward/colour, height/homogeneous/scale-height/local density, cloud shadows, temporal history/disocclusion and the six volumetric debug views.

### Weather pages (`weather/WeatherPage.hpp`)
- `enum class WeatherPage` from `Overview` through `WindTrails`; names via `WeatherWidget::pageName(WeatherPage)`.
- `WeatherWidget::page()`, `WeatherWidget::setPage(WeatherPage)` — sections are chosen via `SelectionMenuField` or the main `Environment` menu, not tabs.

### Texture editor sections (`textures/Context.hpp`)
- `Context::previewMap` — selected preview map; no tab bar.
- `TextureViewerWidget` section list: Standard Materials, Video Materials, Water Materials, Foliage Materials, Material Groups.

### `StatsWidget` (`StatsWidget.hpp`)

- `using CompressionStatsProvider = std::function<const SdfCompressionStats*()>`
- `explicit StatsWidget(const StatsOverlayData* data = nullptr, CompressionStatsProvider compressionStats = {})` — default-open Performance Stats panel; optional provider supplies the active scene's compression stats.
- `void setData(const StatsOverlayData* data)`; `void setCompressionStatsProvider(CompressionStatsProvider provider)`.
- `void render() override` — renders existing statistics plus a compact **SDF Compression** summary section (ratio, bytes, templates/instances/symbol/reuse, CPU time, errors, GPU cost estimate) when stats are present. `MyApp` wires the provider to `activeScene().sdfCompressionStats()`.

### `OpenWorldTerrainWidget` (`OpenWorldTerrainWidget.hpp`)

- `using ApplyCallback = std::function<bool(const OpenWorldTerrainSettings&)>` — main-thread apply snapshots; returns true when the deferred rebuild was queued.
- `explicit OpenWorldTerrainWidget(ApplyCallback onApply = {})` — creates the World-category **Open World Terrain** panel with Classic fBM defaults.
- `void render() override` — returns immediately when not scene-active; otherwise renders the algorithm selector, algorithm-specific Classic fBM or Fibonacci controls, dirty/busy/status feedback, **Apply / Regenerate Terrain** and **Reset to Defaults**.
- `void setSceneActive(bool active)` / `bool sceneActive() const`; `void setBusy(bool busy)`; `void setStatus(const std::string& status)`.
- `void loadApplied(const OpenWorldTerrainSettings& applied)` — resets local draft and dirty flag to a tab's applied settings.
- `const OpenWorldTerrainSettings& draft() const` / `applied() const`; `bool dirty() const`.

### `SdfCompressionWidget` (`SdfCompressionWidget.hpp`)

- `explicit SdfCompressionWidget(std::function<Scene*()> sceneProvider)` — Scene-category panel bound to the currently active scene via provider callback; registered in `MyApp`.
- `void render() override` — reads the active scene's `SdfCompressionConfig`/`SdfCompressionStats`; config edits call `Scene::markSdfCompressionChanged()` (sanitize + revision bump so the host repacks/re-uploads the compressed GPU table), displays the full `SdfCompressionStats` (bytes/ratio, nodes/templates/instances/symbol reuse, max/RMS/displacement/normal errors, GPU cost estimate, payload/region breakdown, all timing fields including new representation regions/timings and runtime direct/predecoded counts), offers **Analyze Active Scene Layers** (runs `SdfCompressionEngine` over non-global layer octrees, updates aggregate + per-layer results and publishes the analyzed documents via `Scene::setCompressedLayerDocuments()`), and renders the **Algorithm Benchmark (All Nine Methods)** section with a depth selector and measured benchmark table.
- `void runBenchmark(int depth = 2)` — runs `SdfCompressionBenchmark::runSynthetic(clamp(depth, 1, 3))` and stores the result/status for display; CPU timings are host-dependent and run synchronously on the calling thread.
- `bool hasBenchmark() const` / `const SdfCompressionBenchmarkResult& benchmark() const` — inspect the last in-app benchmark result.
### `AnimationStudioWidget` (`AnimationStudioWidget.hpp`)
Registered as `Panels > Animation > Animation Studio`.
- Private section renderers include `renderDestructionSection(bool locked)` for the per-sequence `SdfWallDestructionSettings` controls (wall/projectile, Voronoi fracture, physics/sleeping, visual, validate).
- `explicit AnimationStudioWidget(AnimationStudioUiHost*)` — `AnimationStudioUiHost` (`AnimationStudioUiHost.hpp`) is the UI-layer interface implemented by the app controller; the widget includes no app headers.
- `void render() override` — project/sequence management and project controls (new/load/save/save-as/export portable/validate/rebuild/undo/redo/render animation/render current frame, **Add Bullet Animation** / **Add Particle Physics** / **Add Wall Destruction** / **Add Real Brick Wall** presets, SDF Wall Destruction and Real Brick Wall Destruction per-sequence controls sections, **Render Active Sequence MP4** / **Render All Sequences MP4**), **Scene Recipe** summary/editor (type/name/world/chunk/seed/features, JSON blocks, asset manifest, validate/rebuild), **Action Log** (filter/search by text/type/target/group, multi-select checkboxes, chronological rows, duplicate/delete/enable/disable/move/group/inspect/edit parameters/execute/jump-to-time, submit-new-command editor), playback controls (play/pause/stop/restart/first/prev/next/last/scrub/speed/current-frame/current-time/runtime status), **Simulation Timeline** (fixed step, seed, deterministic/checkpoint flags, weather/wind/water/cloud/fog/snow/dayNight/particles JSON blocks, validate/restart), zoom/scroll property timeline with multi-select keyframe dragging, track/keyframe editing including stable target/extrapolation/constraints, modifier stack, camera presets/config/path overlay, **2D Overlays (Image / Video / Text)** per-sequence editor (add image/video/text layer (video defaults to the 480 px tall green-keyed branding banner), enable, opacity 0..1, bottom-left pixel X/Y/size, image or MP4 path, video loop/start, chroma-key toggle/colour/similarity/smoothness, multiline text/font/font size/line height/color/drop shadow, reorder, remove, clear, reset branding layers to the green-keyed animated banner), audio clip/waveform editing, export settings (PNG/EXR, MP4 H.264/H.265, quality/temporal/motion blur, resolution/range/paths), transition Cut/CrossFade duration with overlap/dissolve hint, render start/cancel/encode-sequence controls, **Interrupted Export** panel (when `AnimationStudioUiHost::exportResumeInfo()` reports a recoverable export: animation/sequence name, recoverability indication, progress bar, completed/remaining/first-missing/invalid counts, previous resolution/fps/format/mode/quality/temporal settings/frame range/paths, **Resume Export** and **Restart Export** with an explicit confirmation modal; when identity mismatches or the manifest is unreadable it explains the mismatch and offers a fresh restart; no panel is shown for normal exports) and progress/diagnostics. Property lists come from `AnimationPropertyRegistry`. Editing is disabled with a clear lock message while a render/encode snapshot is active.

### `AnimationStudioUiHost` (`AnimationStudioUiHost.hpp`)
Abstract UI-to-controller interface: project/clock/registry access, playback/preview controls, project save/load/new/validate/rebuild-from-recipe/portable export, command submission/immediate execution, deterministic frame seek, runtime undo/redo and status, recording mode, current-frame/range render, property value capture/keying, audio import, render start/cancel/encode-sequence, export resume queries/actions (`AnimationExportResumeInfo exportResumeInfo()`, `bool startResumeExport(std::string* error = nullptr)`, `bool startRestartExport(std::string* error = nullptr)`), per-sequence MP4 render (`startRenderSequence`, `startRenderAllSequences`), effect preset creation (`addBulletAnimationSequence`, `addParticlePhysicsSequence`, `addWallDestructionSequence`, `addRealBrickWallDestructionSequence`), diagnostics/status/errors, FFmpeg availability and camera pose/view-projection queries. Implemented by `AnimationStudioController`.

### `HumanCharacterStudioWidget` (`HumanCharacterStudioWidget.hpp`)
- `explicit HumanCharacterStudioWidget(HumanCharacterStudioController* controller = nullptr)` — Human Character Studio panel (`WidgetCategory::World`) with Section combo: Character Overview; Visualization Modes; Body Editor; Skeleton Editor; Joint Editor; Muscle Editor; Tendon and Fascia Editor; Fat Distribution; Skin Editor; Face Editor; Ear and Nose Editor; Hand Editor; Foot Editor; Pose and Expression Presets; Anatomy Explorer; Validation Cameras; Character Diagnostics. Private render helpers per section; all editable controls mutate `HumanCharacterStudioController` profile/pose/joint state and commit dirty-region rebuilds.

## MusicWidget::playOneShot

`bool playOneShot(const std::string& path, float volume, float pitch = 1.0f)` — fire-and-forget one-shot on the existing miniaudio engine for distance-delayed thunder; safe/no-op when audio is unavailable.

## Tree Widget authored tree assets

`TreeWidget` includes an **Authored tree assets** section: `importTreeAsset()` loads a `.vktree` + referenced `.vkfoliage` and publishes its parameters; `exportTreeAsset()` writes `<name>.vktree` plus `foliage/<id>.vkfoliage`; `exportTreeModel()` writes a procedural `.vkmodel` only (model export), scaled by `exportWorldHeight_`.

### Procedural Materials panel (`ProceduralMaterialsWidget.hpp/.cpp`, `ProceduralSettingsEditor.hpp/.cpp`)
- `ProceduralMaterialsWidget(ProceduralMaterialGenerator*, TextureArrayManager*, Settings*, BrushManager*, const MaterialMixLibrary*)` — Materials-category panel; private section renderers `drawRecipes`, `drawCoordinates`, `drawDisplacement`, `drawDiagnostics` alongside the existing selector/preview/colour/component/structure/imperfection/surface/resolution sections. `selectedRecipeIndex`/`recipeAppliesNewSubtype` select an entry from `proceduralMaterialRecipes()` and apply it with `applyProceduralMaterialRecipe()`; coordinate/displacement edits write `generator->settings(selectedBase)` and call `generator->notifyEdited(selectedBase)`.
- `bool drawProceduralSettingsEditor(ProceduralTextureSettings&, bool& changed, float width = ...)` (signature in `ProceduralSettingsEditor.hpp`) — shared collapsible settings editor; adds **Continuous 3D Coordinates** (space, frequency, local origin, yaw) and **True SDF Displacement** (enable, gains, strength, amplitude, detail scale, noise intensity, detail scales 1..4, blend influence) groups and reports edits through `changed`.
