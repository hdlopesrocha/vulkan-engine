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

### `AtmosphereWidget` (`AtmosphereWidget.hpp`)

Atmosphere panel bound to caller-owned settings: height/distance fog, scattering and the volumetric quality tier.

- `explicit AtmosphereWidget(AtmosphereSettings& settings)` — binds the settings block.
- `void render() override` — draws the panel.
- `void renderContent()` — draws the sections without opening a window (Weather panel's Atmosphere tab).

### `Brush3dWidget` (`Brush3dWidget.hpp`)

Brush-entry editor: target layer, SDF type, material/brush map and file-backed SVG inputs.

- `Brush3dWidget(TextureArrayManager* texMgr, uint32_t loadedLayers, Brush3dManager& mgr, EventManager* eventMgr)` — binds the texture array manager, manager and event manager.
- `void render() override` — draws the editor and the brush mapper.
- `void setScene(Scene* scene)` — sets the scene used for the target-layer combo; may be null.
- `std::string layerDisplayName(int targetLayer) const` — label for a target layer.
- `void setBrushMap(BrushMap* map, uint32_t imageCount, uint32_t mixerCount)` — supplies the per-brush image source table and source ranges.
- `void setOnBrushMapChanged(std::function<void(size_t)> cb)` — called with the edited brush index so the app re-uploads it.
- `static constexpr int kSdfTypeCount = 12` — number of SDF primitive labels.
- `static const char* sdfTypeNames[]` — primitive labels indexed by `BrushEntry::sdfType`.

### `BrushInterpolationWidget` (`BrushInterpolationWidget.hpp`)

Edits the embedded `BrushSdfTarget` of the selected brush for two-SDF interpolation.

- `explicit BrushInterpolationWidget(Brush3dManager& manager)` — binds the manager that owns the selected entry.
- `void render() override` — draws the target-SDF window.

### `CameraWidget` (`CameraWidget.hpp`)

Camera move/angular-speed editor with a live position and Euler readout.

- `CameraWidget(Camera* cam)` — binds the camera (not owned).
- `void render() override` — draws the panel; `Reset Orientation` replaces the camera with a default-constructed one at the current pose.

### `CloudWidget` (`CloudWidget.hpp`)

Three-tier volumetric cloud editor bound to caller-owned settings.

- `explicit CloudWidget(CloudSettings& settings)` — binds the settings block.
- `void render() override` — draws the panel.
- `void renderContent()` — draws the sections without opening a window (Weather panel's Clouds tab).

### `ControllerParametersWidget` (`ControllerParametersWidget.hpp`)

Per-controller page/subpage navigation and brush apply-mode editor.

- `ControllerParametersWidget(ControllerManager* cm, Brush3dManager* brushManager)` — binds both managers (not owned).
- `void render() override` — draws the panel.

### `GamepadWidget` (`GamepadWidget.hpp`)

Live gamepad/joystick and Wiimote/Nunchuk state viewer.

- `GamepadWidget(ControllerManager* cm = nullptr, NunchukPublisher* nunchuk = nullptr)` — optional manager and publisher (not owned).
- `void render() override` — draws the panel.

### `GraphicsQualityWidget` (`GraphicsQualityWidget.hpp`)

Right-edge graphics-quality preset overlay that only queues a `SetGraphicsQualityEvent`.

- `explicit GraphicsQualityWidget(EventManager* eventManager)` — binds the event manager (not owned); the panel starts visible.
- `void render() override` — draws the pinned preset buttons; no renderer state is edited here.

### `GrassWidget` (`GrassWidget.hpp`)

Bladed-grass editor for the vegetation renderer (tuft scale and impostor hand-off).

- `explicit GrassWidget(VegetationRenderer* vegRenderer_)` — binds the renderer (not owned).
- `void render() override` — draws the panel.

### `ImpostorWidget` (`ImpostorWidget.hpp`)

`ImpostorService` capture and inspection panel for Fibonacci-sphere grass billboards.

- `ImpostorWidget(std::shared_ptr<ImpostorService> impostorService)` — shares the service.
- `void setVegetationRenderer(VegetationRenderer* renderer)` — forwards the renderer to the service (not owned).
- `void render() override` — draws capture and preview controls.

### `LayersWidget` (`LayersWidget.hpp`)

Active `Scene` layer list: enable/disable, renderer kind, impostor gate and add/remove.

- `LayersWidget(Scene* scene, SceneRenderer* renderer, std::function<void()> onLayersChanged = {}, std::function<void(Layer::Id)> onLayerRepopulate = {})` — binds the scene/renderer and the optional app callbacks (none owned).
- `void render() override` — draws the layer rows.
- `void setScene(Scene* scene)` — re-points the edited scene.
- `void setAllowStructureEdit(bool allow)` — gates add/remove edits (disabled for the remote stream).

### `LightWidget` (`LightWidget.hpp`)

Sun azimuth/elevation, direction, colour and intensity editor.

- `LightWidget(Light* light)` — binds the light (not owned) and reads its current direction/colour.
- `void render() override` — draws the panel.
- `void renderContent()` — draws the controls without opening a window (Weather panel's Light tab) and refreshes the cached azimuth/elevation/colour/intensity from the live light each frame. Elevation is authored **above the horizon** (`+90` = zenith); `Light::setFromSpherical` stores the direction from the light toward the scene, so the boundary negates it.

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

### `RaymarchWidget` (`RaymarchWidget.hpp`)

SDF raymarch effect editor bound directly to `SdfRenderer`'s `SdfEffectConfig`.

- `RaymarchWidget(SdfRenderer* sdf, Camera* cam, VegetationRenderer* veg, Settings* settings = nullptr)` — binds the renderer, camera, vegetation renderer and optional settings (none owned).
- `void render() override` — draws the surface/volume/emissive/transparent and fire/smoke sections.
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

Global `Settings` editor with optional pointers to the atmosphere/cloud/sky blocks.

- `explicit SettingsWidget(Settings& settings, AtmosphereSettings* atmosphere = nullptr, CloudSettings* clouds = nullptr, SkySettings* sky = nullptr)` — binds the global settings and optional sub-blocks (none owned).
- `void render() override` — draws the editor; the reset control restores application defaults.

### `SkyWidget` (`SkyWidget.hpp`)

Sky mode, colours, celestial star map, moon and sun-flare editor.

- `explicit SkyWidget(SkySettings& settings)` — binds the settings block.
- `void render() override` — draws the full panel (gradient + celestial sections).
- `void renderContent()` — day/night gradient, warmth, exponent, sun flare and star intensity (Weather panel's Sky tab).
- `void renderStarsContent()` — Milky Way photo and moon controls (Weather panel's Stars tab).

### `StatsOverlay` (`StatsOverlay.hpp`)

Draws the top-left performance overlay from an app-filled snapshot.

- `void render(const StatsOverlayData& data)` — draws the supplied timings, counters and memory budgets; holds no application back-pointer.

### `TestSceneWidget` (`TestSceneWidget.hpp`)

`TestShape` dropdown for the active TestScene tab.

- `using ShapeCallback = std::function<void(TestShape)>` — selection callback type.
- `explicit TestSceneWidget(ShapeCallback onShapeSelected)` — stores the callback (not owned); it only records the request.
- `void render() override` — draws the dropdown.
- `void setSelected(TestShape shape)` — current selection.
- `void setSceneActive(bool active)` — gates the panel to an active TestScene tab.

### `TextureMixerWidget` (`TextureMixerWidget.hpp`)

`MixerParameters` editor and Albedo/Normal/Bump previews for the twelve blend layers.

- `TextureMixerWidget(std::shared_ptr<TextureMixer> textures, std::vector<MixerParameters>& mixerParams, const char* title_ = "Texture Mixer")` — shares the mixer service and binds the parameter vector.
- `void render() override` — draws the mix editor and preview tabs.
- `void setMaterials(std::vector<MaterialProperties>* mats)` — material array edited by the shared material editor (not owned).
- `void setOnMaterialChanged(std::function<void(size_t)> cb)` — called with the edited material index.

### `TextureViewer` (`TextureViewerWidget.hpp`)

Base texture-layer browser with `MaterialProperties` editing, map previews and video-slot assignment.

- `TextureViewer()` — constructs an unbound panel.
- `void init(TextureArrayManager* arrayManager_, std::vector<MaterialProperties>* materials_)` — binds the array manager and material array (none owned).
- `void setImageCount(uint32_t count)` — number of base images listed (mixer outputs and videos have their own panels).
- `void render() override` — draws the browser.
- `void setOnMaterialChanged(std::function<void(size_t)> cb)` — called with the edited material index.
- `void setVideoSlotNamesProvider(std::function<std::vector<std::string>()> fn)` — supplies video-slot names for Video materials.
- `void setVideoPreviewProvider(std::function<ImTextureID(uint32_t, int)> fn)` — live video preview: `(slot, map index)` → ImGui texture; map index 0 albedo, 1 normal, 2 height, 3 roughness, 4 AO.
- `void setVideoService(VideoTextureService* service)` — full video service for listing, assigning and transporting clips (not owned).
- `void setVideoMaterialIndex(int index)` — material painted on the video-layer demo cube.
- `void setOnFocusVideoCube(std::function<void()> cb)` — optional camera jump to the demo cube.

### `TreeWidget` (`TreeWidget.hpp`)

Generated-tree parameter editor with a local skeleton/foliage preview and deferred rebuild callbacks.

- `using ApplyCallback = std::function<void(const tree::TreeParameters&)>` — publishes a parameter snapshot.
- `using ShapeCallback = std::function<void(TestShape)>` — shape selection.
- `using PresetCallback = std::function<void(tree::TreePreset)>` — preset selection.
- `TreeWidget(ApplyCallback onApply, ShapeCallback onSelectShape, PresetCallback onPresetSelected)` — stores the callbacks (none owned).
- `void render() override` — draws the editor and preview.
- `void setParams(const tree::TreeParameters& params)` — adopts a tab/content snapshot.
- `const tree::TreeParameters& params() const` — current parameters.
- `void setDefaults(const tree::TreeParameters& defaults)` — values used by Reset.
- `void setPreset(tree::TreePreset preset)` — active preset; `Count` maps to `Generic`.
- `void setSceneActive(bool active)` — gates drawing to Test tabs.
- `void setTreeActive(bool active)` — enables the preview controls while a tree `TestShape` is active.
- `void setBusy(bool busy)` — marks a content rebuild in flight.

### `VideoTextureWidget` (`VideoTextureWidget.hpp`)

Per-clip video panel with transport, live previews and video-slot material assignment.

- `explicit VideoTextureWidget(std::shared_ptr<VideoTextureService> videos)` — shares the video service.
- `void setMaterials(std::vector<MaterialProperties>* mats)` — material array edited by the shared material editor (not owned).
- `void setOnMaterialChanged(std::function<void(size_t)> cb)` — called with the edited material index.
- `void render() override` — draws the clip list, transport and previews.

### `VulkanResourcesManagerWidget` (`VulkanResourcesManagerWidget.hpp`)

Instance/device/swapchain/queue/descriptor/pipeline views plus per-queue in-flight activity history.

- `VulkanResourcesManagerWidget(VulkanResourceManager* mgr_)` — binds the resource manager (not owned).
- `void updateWithApp(VulkanApp* app)` — per-frame cached value refresh; the app pointer is not stored.
- `void render() override` — draws the panels.

### `WaterWidget` (`WaterWidget.hpp`)

`WaterRenderer` controls and the authored per-layer `WaterSettings` vector.

- `WaterWidget(WaterRenderer* renderer_, std::vector<WaterSettings>* params_)` — binds the renderer and parameter vector (none owned).
- `void render() override` — draws the global controls and the selected layer.
- `void renderContent()` — draws the per-layer sections without opening a window (Weather panel's Water tab) and re-uploads the edited layer.

### `WeatherWidget` (`WeatherWidget.hpp`)

Single weather editor composing the former Light/Sky/Clouds/Atmosphere/Water/Wind panels as tabs over `weather::WeatherSystem` and the live settings blocks.

- `WeatherWidget(weather::WeatherSystem& weather, Light& light, SkySettings& sky, CloudSettings& clouds, AtmosphereSettings& atmosphere, WaterRenderer* waterRenderer, std::vector<WaterSettings>* waterParams, VegetationRenderer* vegetationRenderer, Settings* settings)` — binds the system and every live target (none owned; `waterRenderer`/`vegetationRenderer`/`settings` are stored by the child tabs).
- `~WeatherWidget() override` — destroys the composed sub-panels.
- `void render() override` — draws the tabbed window: Weather, Season, Light, Sky, Stars, Clouds, Atmosphere, Water, Wind.

### `WindParticlesWidget` (`WindParticlesWidget.hpp`)

Wind-trail particle editor; presentation comes from `Settings::windParticles`, wind from the shared field.

- `WindParticlesWidget(Settings* settings_, VegetationRenderer* vegetationRenderer_)` — binds settings and the renderer owning the wind field (none owned).
- `void render() override` — draws the panel.

### `WindWidget` (`WindWidget.hpp`)

Shared wind field and tornado slot editor with an optional raymarched wind-surface mode.

- `explicit WindWidget(VegetationRenderer* vegetationRenderer_, Settings* settings_ = nullptr)` — binds the renderer and optional settings (none owned).
- `void render() override` — draws the wind/tornado sections.
- `void renderContent()` — draws the sections without opening a window (Weather panel's Wind tab).

## Structs and enums

| Type | Header | Fields/values | Notes |
|---|---|---|---|
| `SkySettings::Mode` | `SkySettings.hpp` | `Gradient = 0`, `Grid = 1` | Sky dome mode. |
| `SkySettings` | `SkySettings.hpp` | `mode`, `horizonColor`, `zenithColor`, `warmth`, `exponent`, `sunFlare`, `nightHorizon`, `nightZenith`, `nightIntensity`, `starIntensity`, `starMapEnabled`, `starMapIntensity`, `starMapTiltDeg`, `starMapYawDeg`, `moonEnabled`, `moonAzimuthDeg`, `moonElevationDeg`, `moonAngularDiameterDeg`, `moonBrightness`, `moonEarthshine`, `moonTint` | Public POD for UI binding; star-map, moon and tint parameters are physical/art controls. |
| `CloudSettings` | `CloudSettings.hpp` | `enabled`, `lowEnabled`, `lowBaseHeight`, `lowThickness`, `lowCoverage`, `lowDensity`, `lowScale`, `lowWindSpeedMul`, `midEnabled`, `midBaseHeight`, `midThickness`, `midCoverage`, `midDensity`, `midScale`, `midWindSpeedMul`, `highEnabled`, `highBaseHeight`, `highThickness`, `highCoverage`, `highDensity`, `highScale`, `highWindSpeedMul`, `windResponse`, `timeScale`, `detailStrength`, `densityScale`, `shadowStrength`, `ambientBoost`, `silverLining`, `sunForwardG`, `exposure`, `cloudTint`, `raymarchSteps`, `lightSteps` | Three altitude tiers plus global wind, look and quality; master gate is also `Settings::cloudsEnabled`. `cloudTint` multiplies the final cloud radiance (weather/season cloud colour). |
| `AtmosphereQuality` | `AtmosphereSettings.hpp` | `Low = 0`, `Medium = 1`, `High = 2` | Mirrored into `SkyUniform.atmosphereQuality`. |
| `AtmosphereSettings` | `AtmosphereSettings.hpp` | `enabled`, `density`, `distanceDensity`, `heightFalloff`, `referenceAltitude`, `color`, `noiseStrength`, `rayleigh`, `mie`, `mieAnisotropy`, `scatteringScale`, `atmosphereHeight`, `scatteringStrength`, `sunScattering`, `ambientTinting`, `maxDistance`, `cloudShadowSoftness`, `quality`, `volumetricSteps` | Single authored source for `SkySphere::fillSkyUniform`. |
| `Page` | `Page.hpp` | `label`, `textLabel`, `subPages` | Radial-menu page: icon label, centre text and subpages. |
| `SubPage` | `SubPage.hpp` | `label`, `textLabel` | Radial-menu subpage. |
| `RingType` | `RingType.hpp` | `NONE`, `SUBPAGE`, `TEXTURE`, `LABEL`, `HSV_SLIDER` | Kind of the active radial ring. |
| `OctreeExplorerWidget::CubeWithColor` | `OctreeExplorerWidget.hpp` | `BoundingCube cube`, `glm::vec3 color` | Debug-cube output of the expanded nodes. |
| `app::StatsMemoryBudget` | `StatsOverlay.hpp` | `uint64_t flags`, `uint64_t usage`, `uint64_t budget`, `uint64_t size` | Memory-budget row drawn by the overlay. |
| `app::StatsOverlayData` | `StatsOverlay.hpp` | `SceneRenderer* renderer`, `uint32_t loadedTextureLayers`, `float sceneTabBarHeight`, `bool profiling`, `bool* sdfProfiling`, `float depthPrepass`, `sky`, `solidDraw`, `vegetation`, `water`, `postProcess`, `imgui`, `sdf`, `sdfCpu`, `octreeMarch`, `fps`, `cpuUpdate`, `cpuRecord`, `uint64_t totalSubmitted`, `std::vector<StatsMemoryBudget> memoryBudgets` | App-filled plain snapshot; the overlay holds no back-pointer. |
| `ICON_FA_*` macros | `RadialMenuIcons.hpp` | Font Awesome 6 Solid UTF-8 labels, codepoints `U+F005`–`U+F3ED` | Page, subpage, navigation, control, paint-mode and light icons; see the header for the per-icon codepoint. |

## Free functions

None; every public entry point is a class or struct member listed above.

## Contracts

- **Build gating:** the folder is compiled only with `-DUSE_IMGUI`; the standalone `bin/server` object set excludes `widgets/*.o`.
- **Ownership:** widgets never own the state they edit. `Settings`, `Camera`, `Light`, `Scene`, renderers, managers and callbacks are borrowed; only `TextureMixerWidget`, `VideoTextureWidget` and `ImpostorWidget` share services through `std::shared_ptr`.
- **Weather composition:** `WeatherWidget` owns its `LightWidget`/`SkyWidget`/`CloudWidget`/`AtmosphereWidget`/`WaterWidget`/`WindWidget` children as `std::unique_ptr` and calls their `renderContent()` entry points inside tabs; those child windows are not registered separately.
- **Registry lifetime:** `WidgetManager::addWidget` takes `shared_ptr` and is the owner of the panel objects; it still does not own the edited application state.
- **Initial visibility:** `Widget` starts hidden; panels that must be visible on startup (e.g. `GraphicsQualityWidget`) set `isOpen` themselves.
- **Deferred rebuilds:** `TreeWidget` coalesces edits and publishes through `ApplyCallback`; `SceneManager` owns the in-place rebuild.
- **Remote scene:** `LayersWidget::setAllowStructureEdit(false)` disables add/remove while the remote stream is shown.
- **ImGui descriptor ownership:** `RenderTargetsWidget` only removes descriptors whose `*Owned` flag it set, and defers removal through `VulkanApp::deferDestroyUntilAllPending`; call `invalidateImGuiDescriptors()` after ImGui is re-initialized.
- **No stored app pointer:** `QueueTimelineWidget` and `VulkanResourcesManagerWidget` refresh through `updateWithApp` each frame rather than retaining `VulkanApp*`.
- **Naming:** `Brush3dWidget::sdfTypeNames` is indexed by `BrushEntry::sdfType` and covers `kSdfTypeCount` entries.
- See [README.md](README.md) for the folder map and [components/API.md](components/API.md) for the shared editor building blocks.
