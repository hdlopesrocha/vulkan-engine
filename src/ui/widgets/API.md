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

### `VehicleLabWidget` (`VehicleLabWidget.hpp`)

- `using FocusCallback = std::function<void(const glm::vec3& target, float radius)>`; `using ViewCallback = std::function<void(const glm::vec3& position, const glm::vec3& target)>`.
- `explicit VehicleLabWidget(VehicleLabController* controller = nullptr, FocusCallback focusCallback = {}, ViewCallback viewCallback = {})` — Scene-category **Vehicle Lab** panel (responsive 330..470 x 340..760 constraints, scrollable section body, wrapped/adaptive labels, no clipped actions) with nine non-tabbed sections selected by `Section` (`Overview`, `Hierarchy`, `Component & Transform`, `Materials & Paint`, `Inspection Modes & Views`, `Interaction & Animation`, `Vehicle Library`, `Vehicle Creator`, `Component Library`). All edits call the controller; paint editing exposes linear albedo, HSV tint, base metallic/roughness, clearcoat weight/roughness, per-role transmission/roughness/metallic controls; Vehicle Creator exposes live parametric sliders with units/min-max/tooltips, derived dimensions, Reset/Undo/Redo, Pending/Rebuilding/Ready/Error status and stale-discard count, compatibility warnings and dirty/user/built-in state; Component Library binds controller search/category/compatible-only filters with counts/variants/sockets/installed parts, preview auto-framing above the floor, and confirmation modals for destructive deletes, Reset Active To Definition calls `VehicleLabController::resetActiveToDefinition()`, and the complete-vehicle restore button only restores visibility/interactions.
- `void render() override`; `void setStatus(const std::string& status)`; `void setSection(int section)` — clamps the active section to `0..8` (used by headless/UI capture control).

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
- `void render() override` — renders a **Memory Budget (Task 27)** diagnostics section from `StatsOverlayData::memorySnapshot`/`gpuMemorySnapshot`/`octreeMemory` (pressure, CPU/GPU allocated/reserved/used vs budgets, driver/tracked/pending-destroy/staging GPU bytes, authoritative/reconstructible/transient categories, admission/eviction counters, subsystems, regions, reclaimable caches, per-layer octree node/payload/pool rows, last diagnostic), existing statistics plus a compact **SDF Compression** summary section (ratio, bytes, templates/instances/symbol/reuse, CPU time, errors, GPU cost estimate) when stats are present. `MyApp` wires `StatsOverlayData` and shows the panel when `VULKAN_MEMORY_WIDGET` is set (forces a readable 700x620 capture layout).
- `StatsOctreeMemory` (`StatsOctreeMemory.hpp`) — one layer's octree allocator/payload-pool stats row (`layerName`, node/payload counts, shared savings, reserved/used bytes, budget denials, slab reclamation counter) filled from `Octree::memoryStats()`; `StatsOverlayData` adds `memorySnapshotValid`, `memorySnapshot`, `gpuMemorySnapshot` and `octreeMemory`.

### `OpenWorldTerrainWidget` (`OpenWorldTerrainWidget.hpp`)

- `using ApplyCallback = std::function<bool(const OpenWorldTerrainSettings&)>` — main-thread apply snapshots; returns true when the deferred rebuild was queued.
- `explicit OpenWorldTerrainWidget(ApplyCallback onApply = {})` — creates the World-category **Open World Terrain** panel with Classic fBM defaults.
- `void render() override` — returns immediately when not scene-active; otherwise renders the algorithm selector, algorithm-specific Classic fBM or Fibonacci controls, world-field/climate/hydrology/erosion controls, the Phase 10 **Ecosystems, Ecological Niches and Emergent Biomes** section (12-channel cached CPU preview/readout), the live Phase 9 **Atmosphere, Sky & Volumetric Weather** section, dirty/busy/status feedback, **Apply / Regenerate Terrain** and **Reset to Defaults**.
- `void setGeologicalHistoryDiagnostics(std::shared_ptr<const GeologicalHistoryDiagnostics>)` / `geologicalHistoryDiagnostics()` — Task 29 runtime timeline diagnostics for the overlay and diagnostics readout.
- `VULKAN_GEOLOGY_VALIDATION_VIEW` switches `render()` to the compact **Geology & Timeline Validation (Tasks 27-29)** overlay (`drawGeologicalValidationOverlay()`): snapshot prev/next/initial/final/selector, initial-vs-selected `GeologicalStateComparison`, larger cross-section and CPU debug maps (22 channels including RiverIncision/SoilDepth/Drainage), centre rock/soil/exposure probe, and scrollable Task 29 timeline diagnostics. Optional `VULKAN_GEOLOGY_SNAPSHOT_INDEX`, `VULKAN_GEOLOGY_DEBUG_CHANNEL` and `VULKAN_GEOLOGY_DEBUG_RES` select the initial overlay state; the full interactive panel is unchanged when the variable is unset.
- `void setEcosystemField(std::shared_ptr<const EcosystemField> field)` / `const std::shared_ptr<const EcosystemField>& ecosystemField() const` — read-only applied field for diagnostics; pointer change invalidates the cached debug map. Private `drawEcosystemControls(bool&)` / `refreshEcosystemDebugMap()`.
- `void setSurfaceFormationField(std::shared_ptr<const SurfaceFormationField>)` / `surfaceFormationField()` — Phase 11 Stage F field for world-generation debug preview.
- `void setWorldGenerationState(std::shared_ptr<const WorldGenerationManifest>, std::shared_ptr<const WorldGenerationProgress>)` / `void setWorldGenerationCancelCallback(std::function<void()>)` — manifest/progress display and cooperative cancel action. Private `drawWorldGenesisControls(bool&)` / `refreshWorldGenesisDebugMap()` implement 9-stage controls, Generate/Regenerate selected/Rebuild invalidated/Reset original/Restore saved/Cancel actions and 13-channel CPU preview (`WorldGenerationDebugChannel`).
- `void setClimateField(...)`, `void setErosionField(...)`, `void setVegetationDensityField(...)`, `void setLinearFeatureNetwork(...)`, `void setHydrologyField(...)` — read-only applied fields feeding their respective diagnostic previews.
- `void setSceneActive(bool active)` / `bool sceneActive() const`; `void setBusy(bool busy)`; `void setStatus(const std::string& status)`.
- `void setAtmosphereWeatherLive(AtmosphereSettings* atmosphere, CloudSettings* clouds, SkySettings* sky, weather::WeatherSystem* weather, weather::WindSettings* wind, lighting::LightCollection* lights, int* debugMode, std::function<float()> getObserverAltitude = {}, std::function<void(float)> setObserverAltitude = {})` — binds borrowed live active-scene blocks for the Phase 9 section; null pointers disable the corresponding subgroup gracefully (the section shows a note when all core pointers are null). `debugMode` selects the shared `DebugMode` (including Phase 9 views 168–171); the optional observer-altitude callbacks move the live camera Y.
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
- `void render() override` — project/sequence management and project controls (new/load/save/save-as/export portable/validate/rebuild/undo/redo/render animation/render current frame, **Add Bullet Animation** / **Add Particle Physics** / **Add Wall Destruction** / **Add Real Brick Wall** presets, SDF Wall Destruction and Real Brick Wall Destruction per-sequence controls sections, **Render Active Sequence MP4** / **Render All Sequences MP4**), **Scene Recipe** summary/editor (type/name/world/chunk/seed/features, JSON blocks, asset manifest, validate/rebuild), **Action Log** (filter/search by text/type/target/group, multi-select checkboxes, chronological rows, duplicate/delete/enable/disable/move/group/inspect/edit parameters/execute/jump-to-time, submit-new-command editor), playback controls (play/pause/stop/restart/first/prev/next/last/scrub/speed/current-frame/current-time/runtime status), **Simulation Timeline** (fixed step, seed, deterministic/checkpoint flags, weather/wind/water/cloud/fog/snow/dayNight/particles JSON blocks, validate/restart), zoom/scroll property timeline with multi-select keyframe dragging, track/keyframe editing including stable target/extrapolation/constraints, modifier stack, camera presets/config/path overlay, **2D Overlays (Image / Video / Text)** per-sequence editor (add image/video/text layer (video defaults to the 480 px tall transparent VP9-alpha WebM branding banner with `blendMode=Screen`; image/text additions default to `Normal`), enable, opacity 0..1, **Blend Mode** combo listing all 19 `MaterialBlendMode` modes via `materialBlendModeName()` labels for Image/Video/Text layers with a Screen `1 - (1 - dst) * (1 - src)` hint, bottom-left pixel X/Y/size, image, WebM/MP4 video path, video loop/start, chroma-key toggle/colour/similarity/smoothness, multiline text/font/font size/line height/color/drop shadow, reorder, remove, clear, reset branding layers to the transparent animated webm banner), audio clip/waveform editing, export settings (PNG/EXR, MP4 H.264/H.265, quality/temporal/motion blur, resolution/range/paths), transition Cut/CrossFade duration with overlap/dissolve hint, render start/cancel/encode-sequence controls, **Interrupted Export** panel (when `AnimationStudioUiHost::exportResumeInfo()` reports a recoverable export: animation/sequence name, recoverability indication, progress bar, completed/remaining/first-missing/invalid counts, previous resolution/fps/format/mode/quality/temporal settings/frame range/paths, **Resume Export** and **Restart Export** with an explicit confirmation modal; when identity mismatches or the manifest is unreadable it explains the mismatch and offers a fresh restart; no panel is shown for normal exports) and progress/diagnostics. Property lists come from `AnimationPropertyRegistry`. Editing is disabled with a clear lock message while a render/encode snapshot is active.

### `AnimationStudioUiHost` (`AnimationStudioUiHost.hpp`)
Abstract UI-to-controller interface: project/clock/registry access, playback/preview controls, project save/load/new/validate/rebuild-from-recipe/portable export, command submission/immediate execution, deterministic frame seek, runtime undo/redo and status, recording mode, current-frame/range render, property value capture/keying, audio import, render start/cancel/encode-sequence, export resume queries/actions (`AnimationExportResumeInfo exportResumeInfo()`, `bool startResumeExport(std::string* error = nullptr)`, `bool startRestartExport(std::string* error = nullptr)`), per-sequence MP4 render (`startRenderSequence`, `startRenderAllSequences`), effect preset creation (`addBulletAnimationSequence`, `addParticlePhysicsSequence`, `addWallDestructionSequence`, `addRealBrickWallDestructionSequence`), diagnostics/status/errors, FFmpeg availability and camera pose/view-projection queries. Implemented by `AnimationStudioController`.

### `HumanCharacterStudioWidget` (`HumanCharacterStudioWidget.hpp`)
- `explicit HumanCharacterStudioWidget(HumanCharacterStudioController* controller = nullptr)` — Human Character Studio panel (`WidgetCategory::World`) with 26-section Section combo: Character Overview; Visualization Modes (all 100 modes incl. `skin-*`, dentition/dental-layer, brain, skull, spine, rib-cage, shoulder-girdle, pelvis, skull-brain, muscular, connective and Task 13 adipose/dermis/epidermis/appendage/cross-section modes); Body Editor; Surface & Morphology; Skeleton Editor; Joint Editor; Muscle Editor (global muscle belly length scale, pennation scale, skin contour influence, tone and resting activation sliders; per-muscle volume/radius/contraction/activation plus architecture, attachment extent, tendon fraction and aponeurosis readout); Tendon and Fascia Editor; Fat Distribution (including deep subcutaneous, superficial fraction and fibrous septa density); Skin Editor (including stratum corneum fraction, papillary dermis fraction and hair/sebaceous/eccrine/apocrine densities) (inspection-mode combo mapping to `CharacterVisualizationMode::Skin` / 11 appended inspection modes with channel legend, Task 04 chromophore-model/legacy compatibility section, eumelanin/pheomelanin/oxyhaemoglobin/deoxyhaemoglobin/carotenoid sliders, explicit legacy conversion, derived `SkinOpticalModel` appearance/undertone readout and swatch, all original and appended global skin sliders, per-region thickness/texture/material/chromophore modifiers, effective-value readout and wrinkle sample; material-only edits use `commitSkinMaterialEdit()` sidecar rewrite, geometry edits `commitAnatomyEdit()`); Face Editor (grouped non-tabbed facial workflow combo with Proportions & Symmetry, Eyes & Brows, Eyelids & Eyelashes, Nose, Lips & Mouth, Cheeks/Jaw/Chin, Ears, 46 structured Action Unit sliders with left/right independence, and Presets & Reset buttons for every FacialExpression, action/expression reset and facial-proportion reset); Ear and Nose Editor; Hand Editor (includes nail transverse/longitudinal curvature, plate thickness, free-edge, roughness and lunula visibility sliders); Foot Editor (same nail controls); Pose and Expression Presets; Biomechanics & Movement (biomechanics profile sliders/toggles, anatomy/skin+muscle/joint layer presets, full-body validation poses, joint articulation slider, hand/foot presets, antagonistic activation sliders with effective readouts, explicit activation clear/reset, self-intersection report/correction diagnostics); Locomotion (movement profile sliders/reset, enable/pause/reset/seek, analytic ground preset/parameters, movement intent/gesture/object reach, balance impulse/clear, runtime/gait/contact/COM/support/penetration/IK/activation diagnostics); Human Interaction (interaction profile sliders/reset, runtime enable/pause/reset/seek, object target selector, action/grasp-family combos, hand/two-handed/contact/grasp/release/environmental flags, strength/mass overrides, direct reach target, quick action buttons, live action/held/contacts/phase/blends/closure/load/grip/penetration/manipulation/balance/fallback diagnostics); Social Interaction (social runtime enable/pause/reset/seek, participant selector/spawn/remove, interaction config, attention/gesture/greeting/expression/action controls, conversation start/stop, behavioural variation sliders/seed/greeting style, optional top-down debug visualization and live social diagnostics); Voice & Speech (voice profile/language/accent/pitch/rate/resonance/breathiness/roughness/intensity/expressiveness/pause/pronunciation editing, synthesis provider, dialogue expression/rate/pitch/volume, Generate & Play/Synthesize Now, interrupt/pause/resume/stop, phoneme/viseme timeline and articulation readback, breathing/vocalization/conversation controls, explicit microphone opt-in and recognition controls); Anatomy Explorer; Validation Cameras; Skeletal Profile, Dentition & Brain (male/female/custom skeletal preset selector, centralized girdle/pelvis/craniofacial/brain morphology sliders with live measured readouts, individual-variation/age, dental profile controls + 32-tooth visibility list, anatomical mode buttons and single-bone inspection filter); Cardiopulmonary (20 mode buttons for complete/heart/chambers/valves/layers/conduction/coronary/pulmonary/systemic/lung/lobe/bronchial/alveoli/pleura-pericardium/cross-section/circulation, enable/rate/phase/contraction/expansion/valve/flow/LOD controls and individual structure isolation combo); Digestive (18 mode buttons for complete/oral-cavity/tongue/teeth/salivary-glands/pharynx-oesophagus/stomach/small-intestine/large-intestine/liver/biliary/pancreas/peritoneum-mesentery/tract-only/accessory-organs/internal-lumens/process/cross-section, process enable/speed/phase/stage/LOD/distension controls and individual structure isolation combo over 171 digestive structures); Character Diagnostics (including biomechanics timings, partial/unitary rebuild counts, intersection stats and interaction diagnostics). Private render helpers per section; all editable controls mutate `HumanCharacterStudioController` profile/pose/joint state and commit dirty-region rebuilds.

## MusicWidget::playOneShot

`bool playOneShot(const std::string& path, float volume, float pitch = 1.0f)` — fire-and-forget one-shot on the existing miniaudio engine for distance-delayed thunder; safe/no-op when audio is unavailable. `MusicWidget::initAudio()` also returns false without touching miniaudio when `VULKAN_NO_AUDIO` is set, for headless offline renders and audio-free hosts.

## Tree Widget authored tree assets

`TreeWidget` includes an **Authored tree assets** section: `importTreeAsset()` loads a `.vktree` + referenced `.vkfoliage` and publishes its parameters; `exportTreeAsset()` writes `<name>.vktree` plus `foliage/<id>.vkfoliage`; `exportTreeModel()` writes a procedural `.vkmodel` only (model export), scaled by `exportWorldHeight_`. The constructor accepts an optional final `TreeAssetWrittenCallback onTreeAssetWritten = {}` (`std::function<void(const std::string&)>`); successful `.vktree` + sidecar variant writes report the written tree path so `MyApp` can call `BiomeTreeCache::invalidateAuthoredLibrarySnapshot()` for in-process authored updates.

`TreeWidget` also embeds `BotanicalLabPanel` (`botanical/BotanicalLabPanel.hpp/.cpp`) under **Botanical engine labs**. `BotanicalLabPanel::draw(tree::TreeParameters&, bool& changed)` exposes species/layer presets, bark/wood, leaf morphology with close-up outline preview, branch hierarchy preview, root/soil controls, reproductive cycle preview, deterministic growth playback, hierarchical wind, ground cover/litter, ecology/succession, LOD/streaming diagnostics, leaf optics/canopy lighting, forest atmosphere and environmental/planetary previews; edits accumulate in the existing TreeWidget parameter snapshot and publish through its existing apply callback. Its bark/wood apply button calls `BotanicalBarkMaterial::applyAppearanceToTreeParameters()` only (geometry/morphology untouched).

`TreeWidget::PreviewLeaf` plus `static void refreshPreviewMaterial(std::vector<PreviewLeaf>&, const tree::TreeParameters&)` expose the cached preview material refresh used by `setParams()`/`rebuildPreview()`: geometry fields (center/axis/half extents/shape) are preserved while palette/season colors are re-evaluated when `sameMaterial()` changes, and the preview light marker reads the updated light fields when `sameLight()` changes; only a geometry change regenerates the skeleton/point cloud.

### Procedural Materials panel (`ProceduralMaterialsWidget.hpp/.cpp`, `ProceduralSettingsEditor.hpp/.cpp`)
- `ProceduralMaterialsWidget(ProceduralMaterialGenerator*, TextureArrayManager*, Settings*, BrushManager*, const MaterialMixLibrary*)` — Materials-category panel; private section renderers `drawRecipes`, `drawCoordinates`, `drawDisplacement`, `drawDiagnostics` alongside the existing selector/preview/colour/component/structure/imperfection/surface/resolution sections. `selectedRecipeIndex`/`recipeAppliesNewSubtype` select an entry from `proceduralMaterialRecipes()` and apply it with `applyProceduralMaterialRecipe()`; coordinate/displacement edits write `generator->settings(selectedBase)` and call `generator->notifyEdited(selectedBase)`.
- `bool drawProceduralSettingsEditor(ProceduralTextureSettings&, bool& changed, float width = ...)` (signature in `ProceduralSettingsEditor.hpp`) — shared collapsible settings editor; adds **Continuous 3D Coordinates** (space, frequency, local origin, yaw) and **True SDF Displacement** (enable, gains, strength, amplitude, detail scale, noise intensity, detail scales 1..4, blend influence) groups and reports edits through `changed`.

- `void setGeologicalEvolution(std::shared_ptr<const GeologicalEvolutionResult>)` /
  `geologicalEvolution()` — active Phase 12 timeline result for inspection.
- Phase 12 controls are drawn by `drawGeologicalTimeControls(bool&)`; cached
  previews use `refreshGeologicalCrossSection()` and
  `refreshGeotimeDebugMap()` (18 `GeologicalDebugChannel` values).


- `void setHydrologicalEvolution(std::shared_ptr<const HydrologyEvolutionResult>)` /
  `hydrologicalEvolution()` — active Phase 13 dynamic landscape result for
  readout/history/debug inspection.
- Phase 13 controls are drawn by `drawHydrologicalEvolutionControls(bool&)`;
  cached previews use `refreshHydroEvoDebugMap()` (12
  `HydrologyEvolutionDebugChannel` values).

- `void setEcologicalWorld(std::shared_ptr<EcologicalWorld>)` /
  `ecologicalWorld()` — active Phase 14 persistent simulation owner for
  inspection/runtime controls (renderer consumes the immutable snapshot).
- Phase 14 controls are drawn by `drawEcologicalControls(bool&)`; cached
  previews use `refreshEcologicalDebugMap()` (12 `EcologicalDebugChannel`
  values). Buttons include pause/resume/step/reset/focus-at-sample; Apply /
  Regenerate publishes a new renderer snapshot.


## Phase 15 wildlife additions

- `void setWildlifeWorld(std::shared_ptr<WildlifeWorld>)` /
  `wildlifeWorld()` — active Phase 15 persistent wildlife simulation owner for
  inspection/runtime controls/accelerated observation (renderer consumes the
  immutable snapshot).
- Phase 15 controls are drawn by `drawWildlifeControls(bool&)`; cached
  previews use `refreshWildlifeDebugMap()` (12 `WildlifeDebugChannel` values).
  Buttons include focus/reset/pause/resume/step/advance 1 or 5 years; Apply /
  Regenerate publishes a new renderer snapshot.


## Phase 16 insect ecology additions

- `void setInsectEcologyWorld(std::shared_ptr<InsectEcologyWorld> world);`
- `const std::shared_ptr<InsectEcologyWorld>& insectEcologyWorld() const;`
- Private `drawInsectEcologyControls(bool&)` and `refreshInsectDebugMap()`;
  cached channel/resolution/map state and sample XZ inspection controls.

### Civilization lab widgets (`ArchitectureLabWidget`, `ReligiousLabWidget`, `GardenLabWidget`, `AgricultureLabWidget`)

- `ArchitectureLabWidget(CivilizationLabController*, RegenerateCallback, CameraCallback)` — Scene-category **Architecture Lab** panel: period/region/style/typology/dimensions/floors/roof type/material & structure flags/detail/seed editing, side-by-side entry list + Add Comparison (+seed)/Remove/Reset, resolved palette + validation diagnostics, manual/Auto apply regeneration and Frame Selected/Frame All views. `RegenerateCallback = std::function<void()>`, `CameraCallback = std::function<void(int)>` (0 selected, 1 all, 2 exterior, 3 interior).
- `ReligiousLabWidget(...)` — **Religious Architecture Lab**: period/region/tradition/typology/style, structural configuration (towers, nave bays, aisles, transept/choir/dome/monastery/cloister/crypt), nave dimensions, decoration density, material/interior flag, detail/seed, comparison entries, regenerate and Exterior/Interior camera views.
- `GardenLabWidget(...)` — **Historical Gardens Lab**: period/region/typology/architectural influence/layout style, dimensions/slope, water enable/density, planting density, preferred trees/shrubs/flowers, season/detail/architecture/seed, comparison entries and regenerate/views.
- `AgricultureLabWidget(...)` — **Historical Agriculture Lab**: period/region/tradition/terrain/field layout/parcel scale/crop density/dimensions/slope, crop multi-selection, orchard/vineyard/livestock/irrigation toggles, preferred orchard trees, season/detail/buildings/boundaries/seed, comparison entries and regenerate/views.
- All four are registered by `MyApp` as `WidgetCategory::Scene` panels (available/show only for the matching active lab scene), edit `CivilizationLabController`, mark dirty revisions, optionally auto-apply on edit release, and call `MyApp::applyCivilizationLabRecipe()` to replace the active tab's `.vkscene` document and rebuild live with the current camera.


## Task 05 Hair Editor API
- `HumanCharacterStudioWidget`: 27-section combo appends `Hair Editor` (`renderHairEditor()`), leaving existing indices intact; exposes `HairBiologyProfile`/`HairPigmentation` controls, existing `FacialParameters` brow/eyelash controls, appended hair diagnostic modes, derived `HairSystemMetrics`/GPU estimate/LOD/current diagnostics readouts, and routes edits to `commitHairMaterialEdit()` or `commitAnatomyEdit()`.
- Added private state `selectedHairDomain_`.
