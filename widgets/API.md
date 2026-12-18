# `widgets/` API

ImGui debug/editor panels and the radial HUD that edit application state by reference or pointer.

## Classes

### `Widget` (`Widget.hpp`)

Base class for every panel: title/icon, visibility flag and the pure-virtual render entry point.

- `Widget(const std::string& title_, const std::string& icon_ = {})` — stores the title and optional icon; starts hidden.
- `Widget(const std::string& title_, const char8_t* icon_)` — accepts UTF-8 `u8"..."` icon literals.
- `virtual ~Widget()` — virtual destructor.
- `virtual void render() = 0` — draws the panel.
- `bool isVisible() const` — current visibility.
- `void show()` / `void hide()` — set visibility.
- `const std::string& getTitle() const` — bare title.
- `std::string displayTitle() const` — icon plus title, or `"? "` plus title when no icon is set.

### `WidgetManager` (`WidgetManager.hpp`)

Registry that owns registered panels and renders the visible ones (or fills the `Windows` menu).

- `void addWidget(std::shared_ptr<Widget> widget)` — registers and keeps the panel, sorted by title.
- `void renderAll()` — renders every visible widget.
- `void renderAllExcept(const std::vector<Widget*>& skip)` — renders visible widgets except the listed instances (used while the background content build owns the octree).
- `void renderMenu()` — draws the `Windows` menu toggles.

### `Brush3dWidget` (`Brush3dWidget.hpp`)

Brush-entry editor: target layer, SDF type, material/brush map and file-backed SVG inputs.

- `Brush3dWidget(TextureArrayManager* texMgr, uint32_t loadedLayers, Brush3dManager& mgr, EventManager* eventMgr)` — binds the texture array manager, manager and event manager.
- `void render() override` — draws the editor and the brush mapper; when `sdfType == 12` it draws the Prism parameters (Sides `N >= 3`, Radius, Half Depth) with tooltips.
- `void setScene(Scene* scene)` — sets the scene used for the target-layer combo; may be null.
- `std::string layerDisplayName(int targetLayer) const` — label for a target layer.
- `void setBrushMap(BrushMap* map, uint32_t imageCount)` — supplies the per-brush image source table (Image / Video; the baked TextureMixer source was removed).
- `void setOnBrushMapChanged(std::function<void(size_t)> cb)` — called with the edited brush index so the app re-uploads it.
- `static constexpr int kSdfTypeCount = 13` — number of SDF primitive labels.
- `static const char* sdfTypeNames[]` — primitive labels indexed by `BrushEntry::sdfType` (Sphere through Tetrahedron plus Prism).
- `static const char* effectTypeNames[]` — effect labels indexed by `BrushEntry::effectType` (Perlin/Voronoi/Sine plus ridged-noise distort/carve).

### `CompositeBrushWidget` (`CompositeBrushWidget.hpp`)

Replaces the removed `BrushInterpolationWidget`. Edits the selected brush's recursive composite SDF tree (union/intersection/subtraction/smooth/Blend, operand refs and parameters) and validates it live. Texture Mixer editing moved to [`mixer/`](mixer/README.md).

- `CompositeBrushWidget(Brush3dManager& manager, MaterialMixLibrary& library)`.
- `void render() override`.

### `CameraWidget` (`CameraWidget.hpp`)

Camera move/angular-speed editor with a live position and Euler readout.

- `using ResetCameraCallback = std::function<void()>` — invoked by the `Reset Camera` button; `MyApp` binds it to `SceneManager::resetActiveCameraToInitial()`.
- `CameraWidget(Camera* cam, ResetCameraCallback resetCamera = {})` — binds the camera (not owned) and the optional scene-camera reset callback.
- `void render() override` — draws the panel. `Reset Camera` restores the active scene's initial loader/tab camera pose (position and orientation only; projection, far plane and speed settings stay); `Reset Orientation` replaces the camera with a default-constructed one at the current pose.

### `ControllerParametersWidget` (`ControllerParametersWidget.hpp`)

Per-controller page/subpage navigation and brush apply-mode editor.

- `ControllerParametersWidget(ControllerManager* cm, Brush3dManager* brushManager)` — binds both managers (not owned).
- `void render() override` — draws the panel; the brush Attribute page edits the SDF type (labels aligned with `Brush3dWidget::sdfTypeNames`) and the Prism sides/radius/half-depth controls when `sdfType == 12`.

### `GamepadWidget` (`GamepadWidget.hpp`)

Live gamepad/joystick and Wiimote/Nunchuk state viewer.

- `GamepadWidget(ControllerManager* cm = nullptr, NunchukPublisher* nunchuk = nullptr)` — optional manager and publisher (not owned).
- `void render() override` — draws the panel.

### `GraphicsQualityWidget` (`GraphicsQualityWidget.hpp`)

Right-edge graphics-quality preset overlay that only queues a `SetGraphicsQualityEvent`; Minimal is the startup default and keeps the primary octree march on the flat base SDF, while Maximum restores tessellation and true raymarched displacement / live 3D procedural SDF CSG. Its tooltips describe the global `Settings` gates and the renderer-owned atmospheric-rays/wind masters that `MyApp` applies with the command.

- `explicit GraphicsQualityWidget(EventManager* eventManager)` — binds the event manager (not owned); the panel starts visible.
- `void render() override` — draws the pinned preset buttons; no renderer state is edited here.

### `GrassWidget` (`GrassWidget.hpp`)

Bladed-grass editor for the vegetation renderer (tuft scale and impostor hand-off).

- `explicit GrassWidget(VegetationRenderer* vegRenderer_)` — binds the renderer (not owned).
- `void render() override` — draws the panel.

### `FoliageWidget` (`FoliageWidget.hpp`)

Tree leaf-card editor. Edits the shared `foliage::FoliageSettings` in place,
mirrors changes into `FoliageRenderer` and draws a CPU down-sampled colour-atlas
preview (six 512 px cells) without creating an ImGui texture descriptor.

- `FoliageWidget(FoliageRenderer* renderer, foliage::FoliageSettings* settings, foliage::FoliageSystem* system = nullptr)` — borrows the renderer, settings and optional CPU system; none are owned.
- `void render() override` — opens the standalone window and calls `renderContent()`.
- `void renderContent()` — draws the controls without opening a window (parent-panel tab).
- `void setOnChanged(ChangedCallback callback)` — called after edits that change the CPU card build (density/size/jitter/cards/leaf pair/tint/enable) so the integrator can rebuild; wind/draw-only edits update the renderer directly without rebuilding.

### `ImpostorWidget` (`ImpostorWidget.hpp`)

`ImpostorService` capture and inspection panel for Fibonacci-sphere grass billboards, plus a read-only browser for `TreeImpostorRenderer` atlases.

- `ImpostorWidget(std::shared_ptr<ImpostorService> impostorService)` — shares the service.
- `void setVegetationRenderer(VegetationRenderer* renderer)` — forwards the renderer to the service (not owned).
- `void setTreeImpostorRenderer(TreeImpostorRenderer* renderer)` — attaches the scene's tree impostor renderer (not owned); pass `nullptr` to detach. The grass section keeps working without it.
- `void setTreeLayerNameResolver(std::function<std::string(Layer::Id)> resolver)` — optional display names for tree layer ids; falls back to the renderer's `layerLabel()`.
- `void render() override` — draws the grass capture/preview controls and the "Tree impostors" section: layer combo, view-cell grid, selected-view zoom preview and wind controls.

### `LayersWidget` (`LayersWidget.hpp`)

Active `Scene` layer list: the Render gates are the only solid/water visibility controls (there is no global "Render Solid" setting), plus Impostor gates, renderer kind and add/remove. App-global shared layers (the biome trees) are listed in a separate section with Render/Impostor gates but no rename/renderer/remove edits.

- `LayersWidget(Scene* scene, SceneRenderer* renderer, std::function<void()> onLayersChanged = {}, std::function<void(Layer::Id)> onLayerRepopulate = {})` — binds the scene/renderer and the optional app callbacks (none owned).
- `void render() override` — draws the per-scene rows, then the "Global layers (shared)" section (`Scene::globalLayerCount/globalLayerAt`), grouped by tree family, showing billboard/card counts.
- `void setScene(Scene* scene)` — re-points the edited scene.
- `void setAllowStructureEdit(bool allow)` — gates add/remove edits (disabled for the remote stream).
- `void setOnGlobalLayerChanged(std::function<void(Layer::Id)> cb)` — called after a global layer's Render/Impostor gate changes so the host marks the raymarch table dirty and re-uploads the tree assets; global layers have no per-scene repopulate path.

### `MusicWidget` (`MusicWidget.hpp`)

Music loading/decoding, transport, FFT/waveform visualisation and compact audio features.

- `MusicWidget()` — initialises the transport/analysis state.
- `~MusicWidget() override` — releases the audio engine and sound.
- `void render() override` — draws the player and analysis UI.
- `void tick()` — per-frame decode/analysis maintenance that runs while the window is hidden; same UI thread as `render()`.
- `const AudioFeatures& audioFeatures() const` — latest features for the renderer.
- `bool musicPlaying() const` — true when a decoded track is actively playing and analysed.
- `bool musicReactiveActive() const` — true when the widget currently produces live music-reactive output.

### `OctreeExplorerWidget` (`OctreeExplorerWidget.hpp`)

Recursive octree/layer browser with node flags and optional debug-cube output.

- `explicit OctreeExplorerWidget(Scene* scene, Camera* camera = nullptr)` — binds the scene and optional camera (none owned).
- `void setScene(Scene* s)` — re-points the explored scene.
- `void render() override` — draws the tree; starts collapsed.
- `bool getShowDebugCubes() const` — whether debug cubes are enabled.
- `const std::vector<CubeWithColor>& getExpandedCubes() const` — cubes of the currently expanded nodes.

### `PhysicsWidget` (`PhysicsWidget.hpp`)

GPU water-droplet simulation settings plus a one-shot reset request.

- `explicit PhysicsWidget(Settings& settings)` — binds the settings block.
- `void render() override` — draws the panel.
- `bool resetRequested = false` — set by `Reset now`; the app reads and clears it.

### `QueueTimelineWidget` (`QueueTimelineWidget.hpp`)

Per-queue timeline built from `VulkanApp` `QueueSegment` snapshots.

- `explicit QueueTimelineWidget(VulkanApp* app)` — initial binding; the pointer is not stored.
- `void updateWithApp(VulkanApp* app)` — per-frame snapshot refresh.
- `void render() override` — draws the latest-frame grid or rolling Gantt.

### `RadialMenu` (`RadialMenu.hpp`)

Radial HUD with page/subpage/texture/label/HSV rings and a navigation stack.

- `void SetVisible(bool visible)` / `bool IsVisible() const` — visibility.
- `void SetCenter(ImVec2 center)` / `void SetInputVector(const ImVec2& vector)` — screen centre and stick/aim vector.
- `void SetPages(const std::vector<Page>& pages)` — page definitions.
- `void Update()` / `void Draw()` — state update and rendering.
- `int GetHoveredPage() const` / `int GetHoveredSubPage() const` — hovered indices, `-1` when none.
- `void PushSubpageRing(int pageIndex)` — pushes the subpage ring of a page.
- `void PushTextureRing(const std::vector<ImTextureID>& textures)` — pushes an extra texture ring.
- `void PushLabelRing(const std::vector<std::string>& items, const std::vector<std::string>& textItems = {})` — pushes a label ring.
- `void PushHSVSliderRing(const std::string& name, float value, float minVal, float maxVal)` — pushes an HSV slider ring.
- `void SetSelectedIndex(int index)` — ghost-highlights an item in the top ring.
- `void PopRing()` — pops the top ring.
- `int GetStackDepth() const` — number of pushed rings.
- `RingType GetActiveRingType() const` — kind of the top ring.
- `int GetStackPageIndex() const` — page index of the first `SUBPAGE` ring, `-1` when none.
- `void SetTextures(const std::vector<ImTextureID>& textures)` — replaces the active texture ring contents.
- `int GetHoveredTexture() const` / `bool GetHoveredNavPrev() const` / `bool GetHoveredNavNext() const` — texture-ring hover queries.
- `void SetTexturePage(int page)` / `int GetTexturePage() const` / `void ResetTexturePage()` — texture pagination.
- `int GetHoveredLabel() const` / `void SetCurrentItem(int index)` — label-ring hover and active item.
- `float GetHSVSliderValue() const` / `std::string GetHSVSliderName() const` — HSV-ring value and name.

### `TextWidget` (`TextWidget.hpp`) — public `Widget`
- `explicit TextWidget(SdfRenderer* sdf)` — binds the SDF renderer (not owned).
- `void render() override` — edits `TextObject::Config`; any change calls `SdfRenderer::applyText()`. `Reload font` calls `TextObject::reloadFont()` first. Shows glyph count, unique glyphs, atlas size, SDF px/em and text bounds.

### `RaymarchWidget` (`RaymarchWidget.hpp`)

SDF raymarch effect editor bound directly to `SdfRenderer`'s `SdfEffectConfig`.

- `RaymarchWidget(SdfRenderer* sdf, Camera* cam, VegetationRenderer* veg, Settings* settings = nullptr)` — binds the renderer, camera, vegetation renderer and optional settings (none owned).
- `void render() override` — draws the terrain-octree, surface/volume/emissive/transparent and fire/smoke sections. The terrain section edits tessellation displacement, the true-displacement / live 3D procedural SDF CSG master (`Settings::displacementEnabled`; Minimal starts off for a flat base march, Maximum turns it on), displacement SDF AO, screen-space hit epsilon, the distance-adaptive octree LOD (`LOD cell`: `Settings::octreeRaymarchLodPixels`, 1..32 px; `LOD distance`: `Settings::octreeRaymarchLodFullDist`/`octreeRaymarchLodFarDist`, kept near < far), the unified ray transport A/B controls: checkboxes for unified traversal (B, bit 1), adaptive bounded medium (C, bit 2), interval merging (D, bit 4) and contribution cut/rejection (E, bit 8) writing the clamped `Settings::rayTransportMode` (0..15), plus clamped `Medium segment budget` (`rayTransportMediumSteps`, 2..16) and `Contribution epsilon` (`rayTransportContributionEpsilon`, 0..0.05), and the experimental SVSO controls: `Enable Virtual SDF Octree` (`proceduralVirtualOctreeEnabled`; disabling also clears shared), `Enable shared cache` (`proceduralVirtualSharedCache`, disabled in UI when local is off), `Max virtual depth` 1..6 (`proceduralVirtualMaxDepth`), `Max virtual nodes / ray` 8..512 slider (`proceduralVirtualMaxNodes`, clamped 1..1024), `Min virtual cell size` 0..100 m (`proceduralVirtualMinCellSize`), `Sampling strategy` combo mapping to `proceduralVirtualStrategy` 0/1/2/6 (centre, centre+8 corners, adaptive corners, adaptive+parent reuse) and `Detailed performance statistics` (`proceduralVirtualStats`).
- `float timeScale = 1.0f` — authored effect time scale.

### `RenderTargetsWidget` (`RenderTargetsWidget.hpp`)

Thumbnail viewer for sky/solid/water/brush/SDF/vegetation targets with a depth-linearize pass.

- `RenderTargetsWidget(VulkanApp* app_, SceneRenderer* scene, SolidRenderer* solid, SkyRenderer* sky)` — binds the app and renderers (none owned).
- `~RenderTargetsWidget()` — removes only the ImGui descriptors this widget created, deferring destruction through the app when available.
- `void init(VulkanApp* app_, int width = 0, int height = 0)` — creates the static GPU resources; optional size creates the size-dependent targets.
- `void setFrameInfo(uint32_t frameIndex, int width, int height)` — per-frame frame index and target size.
- `void destroyLinearTargets()` — destroys the linear preview targets so they can be recreated at a new size.
- `void render() override` — draws the preview selector and the selected thumbnail.
- `void updateDescriptors(uint32_t frameIndex)` — refreshes the preview descriptors.
- `void invalidateImGuiDescriptors()` — frees all owned `ImGui_ImplVulkan_AddTexture` descriptors and resets them so they are recreated with the new DSL after ImGui re-initialization.
- `bool runLinearizePass(VulkanApp* app_, VkImage srcImage, VkImageView srcView, VkSampler srcSampler, VkSampler previewSampler, VkImageView dstView, VkDescriptorSet& dstDescriptor, bool& dstDescriptorOwned, uint32_t width, uint32_t height, float zNear, float zFar, float mode, uint32_t srcBaseArrayLayer = 0)` — fullscreen depth-linearize pass; `mode` 0.0 = perspective linearize, 1.0 = passthrough.

### `SettingsWidget` (`SettingsWidget.hpp`)

Global `Settings` editor with optional pointers to the atmosphere/cloud/sky blocks and the editor-theme selector. Solid/water visibility is not here: it is the per-layer Render gate in `LayersWidget`. It includes **Procedural SDF Materials**: quality preset, geometry/shading detail, noise octaves, pebble candidate radius, LOD detail filter, evaluation budget and an inspection combo mapping to `DebugMode::SdfWireframe/SdfSeam/SdfDistance/SdfNormal/SdfLipschitz` (canonical debug list extended with SDF IDs 95–112 and the snow-wetness/surface-wetness/vegetation-clump views 113–115; SDF Layer Thickness/debug names are in the shared combo).

- `explicit SettingsWidget(Settings& settings, AtmosphereSettings* atmosphere = nullptr, CloudSettings* clouds = nullptr, SkySettings* sky = nullptr, SurfaceMappingManager* mapping = nullptr)` — binds the global settings, optional sub-blocks and the optional surface-mapping manager used for runtime diagnostics (none owned).
- `void render() override` — draws the editor; the reset control restores application defaults, including the futuristic editor theme. Surface mapping is configured per material in Textures > Materials; the **Surface Texture Mapping** section exposes mapping diagnostic shortcuts (IDs 80–94), collapsible shared SDF/Spline parameter controls (visible when any material requests that algorithm) with UI clamping, and live runtime readouts (requested SDF/Spline flags, cache/build state, seeds/charts, accepted/rejected candidates, CPU SDF evaluations, GPU memory and optional GPU counters).

### `ProfilingWidget` (`ProfilingWidget.hpp`)

Registered `Widget` titled **Profiling** (default visible, movable/closable and listed in the Windows menu), showing GPU/CPU timings plus the SDF-engine counters and optional march-counter toggle from the app-filled `StatsOverlayData` snapshot. `MyApp` synchronizes the GPU profiler master with its visibility.

- `explicit ProfilingWidget(const app::StatsOverlayData* data = nullptr)` — binds the plain snapshot pointer (not owned).
- `void setData(const app::StatsOverlayData* data)` — rebinds the snapshot pointer.
- `void render() override` — draws the panel; holds no application back-pointer.

### `StatsWidget` (`StatsWidget.hpp`)

Registered `Widget` titled **Stats** (default visible, movable/closable and listed in the Windows menu), drawing the remainder of the former overlay: loaded/visible counts, vegetation counts, chunk-mesh utilization table and GPU memory budgets.

- `explicit StatsWidget(const app::StatsOverlayData* data = nullptr)` — binds the plain snapshot pointer (not owned).
- `void setData(const app::StatsOverlayData* data)` — rebinds the snapshot pointer.
- `void render() override` — draws the panel; holds no application back-pointer.

### `TestSceneWidget` (`TestSceneWidget.hpp`)

`TestShape` dropdown, per-role paginated thumbnail material pickers and the single-glyph inputs for the active TestScene tab.

- `using ShapeCallback = std::function<void(TestShape)>` — shape selection callback type.
- `using TextConfigCallback = std::function<void(const TestTextConfig&)>` — text-glyph edit callback type.
- `using MaterialBrushCallback = std::function<void(const std::array<int, 2>&)>` — per-role material pick callback type.
- `TestSceneWidget(ShapeCallback onShapeSelected, TextConfigCallback onTextConfigChanged = {}, MaterialBrushCallback onMaterialBrushesChanged = {}, ProceduralMaterialGenerator* proceduralMaterials = nullptr, TextureArrayManager* textures = nullptr)` — stores the callbacks and borrowed thumbnail providers (not owned); callbacks only record the request. Loaded tiles call `TextureArrayManager::getImTexture(base, 0)`; procedural tiles call `ProceduralMaterialGenerator::thumbnailDescriptorSet(base)` after `requestThumbnails()` and display the GPU-generated 64x64 sample (P badge).
- `void render() override` — draws the dropdown and material pickers (`drawMaterialPickers()`); each role uses a 4-row `PaginatedTexturePicker` grid of 226 loaded/procedural tiles (pairs adjacent by base brushIndex MSB-ignored), with hover tooltips, procedural `P` badge, current-material readout and Reset Material Picks. When `TestShape::Text` is selected, also draws the character, font (discovered `assets/fonts/` TTF/OTF plus a custom path), height, width (0 = auto) and extrusion depth controls. Edits are deferred until the control is released.
- `void setSelected(TestShape shape)` — current selection.
- `void setSceneActive(bool active)` — gates the panel to an active TestScene tab.
- `void setTextConfig(const TestTextConfig& config)` / `const TestTextConfig& textConfig() const` — current text-glyph inputs.
- `void setMaterialBrushes(const std::array<int, 2>& brushes)` / `const std::array<int, 2>& materialBrushes() const` — per-role loaded/procedural brush indices (`kNoTestMaterialOverride` keeps the shape default). The pickers are driven by `TestShapeMaterials.hpp`: video shapes have zero roles, most shapes one and multi-material shapes two; the thumbnail grid is sorted by base brushIndex ignoring the MSB with loaded and procedural (shader-generated) variants adjacent, plus **Reset Material Picks**.

### `TextureViewerWidget` (`textures/TextureViewerWidget.hpp`)

Textures window shell with a Materials tab (material/browser editor) and a Groups tab
(group previews and editing). Exact tab/component signatures are in
[`textures/API.md`](textures/API.md).

- `TextureViewerWidget()` — constructs an unbound panel.
- `void init(TextureArrayManager* arrayManager_, std::vector<MaterialProperties>* materials_)` — binds the array manager and material array (none owned).
- `void setImageCount(uint32_t count)` — number of base images listed (mixer outputs and videos have their own panels).
- `void render() override` — draws the browser.
- `void setOnMaterialChanged(std::function<void(size_t)> cb)` — called with the edited material index.
- `void setVideoSlotNamesProvider(std::function<std::vector<std::string>()> fn)` — supplies video-slot names for Video materials.
- `void setVideoPreviewProvider(std::function<ImTextureID(uint32_t, int)> fn)` — live video preview: `(slot, map index)` → ImGui texture; map index 0 albedo, 1 normal, 2 height, 3 roughness, 4 AO.
- `void setVideoService(VideoTextureService* service)` — full video service for listing, assigning and transporting clips (not owned).
- `void setVideoMaterialIndex(int index)` — material painted on the video-layer demo cube.
- `void setOnFocusVideoCube(std::function<void()> cb)` — optional camera jump to the demo cube.
- `void setMaterialMixLibrary(MaterialMixLibrary* library)` — binds the material-group library used by the Groups tab.

### `TreeWidget` (`TreeWidget.hpp`)

Generated-tree parameter editor with a local skeleton/foliage preview and deferred rebuild callbacks.

- `using ApplyCallback = std::function<void(const tree::TreeParameters&)>` — publishes a parameter snapshot.
- `using ShapeCallback = std::function<void(TestShape)>` — shape selection.
- `using PresetCallback = std::function<void(tree::TreePreset)>` — preset selection.
- `TreeWidget(ApplyCallback onApply, ShapeCallback onSelectShape, PresetCallback onPresetSelected)` — stores the callbacks (none owned).
- `void render() override` — draws the editor and preview, including the **Light emission** section (`Emit light from center` toggle plus, when enabled, light color, intensity, range and glow controls; edits clamp to valid ranges).
- `void setParams(const tree::TreeParameters& params)` — adopts a tab/content snapshot; a light-only difference keeps the cached skeleton/foliage preview valid and only refreshes the light fields.
- `const tree::TreeParameters& params() const` — current parameters.
- `void setDefaults(const tree::TreeParameters& defaults)` — values used by Reset.
- `void setPreset(tree::TreePreset preset)` — active preset; `Count` maps to `Generic`.
- `void setSceneActive(bool active)` — gates drawing to Test tabs.
- `void setTreeActive(bool active)` — enables the preview controls while a tree `TestShape` is active.
- `void setBusy(bool busy)` — marks a content rebuild in flight.

### `ProceduralMaterialsWidget` (`ProceduralMaterialsWidget.hpp`)
Per-texture GPU procedural material editor, registered with `WidgetManager` under the exact title **Procedural Materials**.
- `ProceduralMaterialsWidget(ProceduralMaterialGenerator* generator, TextureArrayManager* textures, Settings* settings, Brush3dManager* brushManager, const MaterialMixLibrary* mixLibrary = nullptr)` — all dependencies borrowed (not owned); the optional mix library supplies Material Group membership.
- `void render() override` — draws the selected source-material combo over the 113 catalogue entries with base/procedural brushIndex readout, cache slot/layer/status, Material Group membership with jump buttons, **Use as Procedural Brush**, **Use as Loaded Brush** and **Reset to Catalogue Defaults**; subtype and seed; all colour controls; **3D SDF Components & Biome Mixing** (`drawComponents()`: primary/secondary/joint/accent percentages, organic mixing, 3D SDF relief depth in metres, live 3D SDF toggle and composition-technique combo (`Union of SDFs`/`Intersection of SDFs`/`Surface Shift`)); pattern-structure, imperfection and surface-response controls; a seven-tab preview using the actual generated resources (Combined GPU lit preview via the shared generator preview descriptor, Albedo, Normal, Height, Roughness, AO, Loaded Albedo); and resolution/profiling readouts (512/1024/2048 selector mapped to `Settings::textureArraySize`, generator stats including generations/dispatches/evictions, stage timings, memory and cache-layer counts). Every edit calls `ProceduralMaterialGenerator::notifyEdited(selectedBase)` and `selectPreview(selectedBase)`; no application restart or terrain rebuild is required.

### `VideoTextureWidget` (`VideoTextureWidget.hpp`)

Per-clip video panel with transport, live previews and video-slot material assignment.

- `explicit VideoTextureWidget(std::shared_ptr<VideoTextureService> videos)` — shares the video service.
- `void setMaterials(std::vector<MaterialProperties>* mats)` — material array edited by the shared material editor (not owned).
- `void setOnMaterialChanged(std::function<void(size_t)> cb)` — called with the edited material index.
- `void render() override` — draws the clip list, transport, previews, the shared material editor and the **Bump & Carving** section (master enable, extraction mode, transformation + parameters, independent contrast, height offset, bump strength, signed world height scale in 0.1 m steps and world-space spatial scale). Every edit packs into the material's `VideoBumpSettings` and calls the material-changed callback, so the shader updates live.

### `VulkanResourcesManagerWidget` (`VulkanResourcesManagerWidget.hpp`)

Instance/device/swapchain/queue/descriptor/pipeline views, per-queue in-flight activity history and the Pipeline Manager diagnostics tree (`PipelineStats`: requests/unique/dedup, compile counts/times/failures/queue/workers, shader-module and layout reuse, persistent cache load/save, graphics-library/binary statistics and prewarm counters).

- `VulkanResourcesManagerWidget(VulkanResourceManager* mgr_)` — binds the resource manager (not owned).
- `void updateWithApp(VulkanApp* app)` — per-frame cached value refresh (including `app->getPipelineStats()`); the app pointer is not stored.
- `void render() override` — draws the panels, including the `Pipeline Manager` tree node.

### Weather editor and components

The weather window and its tabs live in [`weather/`](weather/API.md)
(`WeatherWidget`, `weather_ui::Context` in [`weather/Context.hpp`](weather/Context.hpp)
and the per-tab draw functions, including `drawDustTab` for the procedural
dust palette). The
twelve panels it composes — `LightWidget`, `SkyWidget`, `NightWidget`,
`StarWidget`, `MoonWidget`, `AuroraWidget`, `CloudWidget`, `AtmosphereWidget`,
`AtmosphericSdfWidget`, `WaterWidget`, `WindWidget` and
`WindParticlesWidget` — live in
[`weather/components/`](weather/components/API.md); each keeps a standalone
`render()` and exposes its `renderContent()` entry points for the tabs.

## Structs and enums

| Type | Header | Fields/values | Notes |
|---|---|---|---|
| `Page` | `Page.hpp` | `label`, `textLabel`, `subPages` | Radial-menu page: icon label, centre text and subpages. |
| `SubPage` | `SubPage.hpp` | `label`, `textLabel` | Radial-menu subpage. |
| `RingType` | `RingType.hpp` | `NONE`, `SUBPAGE`, `TEXTURE`, `LABEL`, `HSV_SLIDER` | Kind of the active radial ring. |
| `OctreeExplorerWidget::CubeWithColor` | `OctreeExplorerWidget.hpp` | `BoundingCube cube`, `glm::vec3 color` | Debug-cube output of the expanded nodes. |
| `app::StatsMemoryBudget` | `StatsMemoryBudget.hpp` | `uint64_t flags`, `uint64_t usage`, `uint64_t budget`, `uint64_t size` | Memory-budget row drawn by `StatsWidget`. |
| `app::StatsOverlayData` | `StatsOverlayData.hpp` | `SceneRenderer* renderer`, `uint32_t loadedTextureLayers`, `float sceneTabBarHeight`, `bool* sdfProfiling`, `float depthPrepass`, `sky`, `solidDraw`, `vegetation`, `water`, `postProcess`, `imgui`, `sdf`, `sdfCpu`, `octreeMarch`, `fps`, `cpuUpdate`, `cpuRecord`, `cpuRecordCull`, `cpuRecordUbo`, `cpuRecordDesc`, `cpuRecordBarrier`, `uint64_t totalSubmitted`, `std::vector<StatsMemoryBudget> memoryBudgets` | App-filled plain snapshot read by `ProfilingWidget` and `StatsWidget`; the widgets hold no application back-pointer. The four `cpuRecord*` sub-timers are attribution buckets inside `cpuRecord` (cull task join, UBO build, descriptor refresh, async pass/barrier record-submit-join) and are drawn indented under the Record line. |
| `ICON_FA_*` macros | `RadialMenuIcons.hpp` | Font Awesome 6 Solid UTF-8 labels, codepoints `U+F005`–`U+F3ED` | Page, subpage, navigation, control, paint-mode and light icons; see the header for the per-icon codepoint. |

The weather settings blocks (`SkySettings` and its nested `NightSettings`/
`StarSettings`/`MoonSettings`/`AuroraSettings`, `CloudSettings`,
`AtmosphereQuality`, `AtmosphereSettings` and its nested
`AtmosphericSdfSettings` block `atmosphericSdf`) now live in `weather/`; see
[weather/API.md](weather/API.md) for their fields.

## Free functions

None; every public entry point is a class or struct member listed above.

## Contracts

- **Build gating:** the folder is compiled only with `-DUSE_IMGUI`; the standalone `bin/server` object set excludes `widgets/*.o`.
- **Ownership:** widgets never own the state they edit. `Settings`, `Camera`, `Light`, `Scene`, renderers, managers and callbacks are borrowed; only `VideoTextureWidget` and `ImpostorWidget` share services through `std::shared_ptr`. `FoliageWidget` borrows its `FoliageRenderer`, `FoliageSettings` and optional `FoliageSystem`. `ProceduralMaterialsWidget` borrows the generator, texture array manager, Settings, brush manager and optional `MaterialMixLibrary`.
- **Weather composition:** [`weather/WeatherWidget`](weather/API.md) owns its `LightWidget`/`SkyWidget`/`NightWidget`/`StarWidget`/`MoonWidget`/`AuroraWidget`/`CloudWidget`/`AtmosphereWidget`/`AtmosphericSdfWidget`/`WaterWidget`/`WindWidget`/`WindParticlesWidget` children ([`weather/components/`](weather/components/API.md)) as `std::unique_ptr` and calls their `renderContent()` entry points inside tabs; those child windows are not registered separately.
- **Registry lifetime:** `WidgetManager::addWidget` takes `shared_ptr` and is the owner of the panel objects; it still does not own the edited application state.
- **Initial visibility:** `Widget` starts hidden; panels that must be visible on startup (e.g. `GraphicsQualityWidget`) set `isOpen` themselves.
- **Deferred rebuilds:** `TreeWidget` coalesces edits and publishes through `ApplyCallback`; `SceneManager` owns the in-place rebuild. Light-only edits (`TreeParameters::sameGeometry`) skip the local preview regeneration and the skeleton/octree rebuild.
- **Remote scene:** `LayersWidget::setAllowStructureEdit(false)` disables add/remove while the remote stream is shown.
- **ImGui descriptor ownership:** `RenderTargetsWidget` only removes descriptors whose `*Owned` flag it set, and defers removal through `VulkanApp::deferDestroyUntilAllPending`; call `invalidateImGuiDescriptors()` after ImGui is re-initialized.
- **No stored app pointer:** `QueueTimelineWidget` and `VulkanResourcesManagerWidget` refresh through `updateWithApp` each frame rather than retaining `VulkanApp*`.
- **Naming:** `Brush3dWidget::sdfTypeNames` is indexed by `BrushEntry::sdfType` and covers `kSdfTypeCount` entries.
- See [README.md](README.md) for the folder map and [components/API.md](components/API.md) for the shared editor building blocks.


### Procedural SDF Texture Studio widgets

- `ProceduralTextureLabWidget(ProceduralTextureLabState*, ProceduralMaterialGenerator*, TextureArrayManager*, Settings*, EditedCallback onEdited, OrbitCallback onOrbit, ZoomCallback onZoom, ResetCameraCallback onResetCamera)` (`ProceduralTextureLabWidget.hpp`) — `EditedCallback = std::function<void(bool geometryRebuild)>`; `OrbitCallback = std::function<void(float yawDeltaDeg, float pitchDeltaDeg)>`; `ZoomCallback = std::function<void(float factor)>`.
- `void setSceneActive(bool)`, `struct Profile { float gpuFrameMs, solidPassMs, traversalMs, shadingMs, cpuUpdateMs, uploadMs, packMs; uint32_t activeEntries, maxActive; uint64_t uploadBytes, lastUploadBytes, uploads, lastChangedEntries; }`, `void setProfile(const Profile&)`, `void setStatus(const std::string&)`, `void applyPreviewDebugMode()` (applies the current Lab preview mode to `Settings::debugMode`; an explicit headless `VULKAN_DEBUG_MODE` override is preserved, so SVSO/procedural diagnostic views are not replaced by Lab activation), `void render() override`.
- Graph studio panel (private `drawSdfGraphStudio()`): definition inspector, macro/medium/micro scale sliders, node add/duplicate/delete/move/edit controls (`selectedGraphNode_`, `addGraphNodeOp_`), six material slot editors, library graph reuse (`graphLibraryBase_`), live `validateProceduralSdfGraph()` display; `graphEnabled`, `graphEdited` and node/material edits touch the document and upload changed entry graphs.
- `bool drawProceduralSettingsEditor(ProceduralTextureSettings& settings, ProceduralTextureFamily family, bool& changed)` (`ProceduralSettingsEditor.hpp`) — edits every field in collapsible groups and returns whether any field changed.
