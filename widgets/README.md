# `widgets/`

ImGui debug/editor panels for the running application. Every panel derives
`Widget`, is registered with `WidgetManager` and edits application state by
reference or pointer: renderers, `Settings`, the camera/light, the active
`Scene` or a shared service. Panels own only their own UI state (and shared
service pointers where noted).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `Widget.hpp/.cpp`, `WidgetManager.hpp/.cpp` | Panel base (title, icon, visibility, `render()`) and the registry that renders visible panels and fills the `Windows` menu sorted by title. |
| `SettingsWidget.hpp/.cpp` | Global `Settings` editor plus pointers to the atmosphere/cloud/sky blocks; `resetToDefaults()` restores the application defaults. |
| `CameraWidget.hpp/.cpp`, `LightWidget.hpp/.cpp` | Camera position/orientation readout and light azimuth/elevation, colour and intensity; `LightWidget::renderContent()` is reused in the Weather panel's Light tab. |
| `ControllerParametersWidget.hpp/.cpp`, `GamepadWidget.hpp/.cpp` | Per-controller page/subpage navigation, brush apply mode, and live gamepad/joystick plus Wiimote/Nunchuk state. |
| `GraphicsQualityWidget.hpp/.cpp` | Right-edge preset buttons; only queues `SetGraphicsQualityEvent` so `MyApp` runs `GraphicsSettingsCommand`. |
| `WeatherWidget.hpp/.cpp` | Single weather editor: Weather/Season/Light/Sky/Stars/Clouds/Atmosphere/Water/Wind tabs over `weather::WeatherSystem` and the live settings blocks. Replaces the former standalone Light/Sky/Clouds/Atmosphere/Water/Wind windows. |
| `SkyWidget.hpp/.cpp`, `SkySettings.hpp` | Sky mode/colors, celestial star map, moon parameters and sun flare; `renderContent()` / `renderStarsContent()` feed the Sky and Stars tabs. |
| `CloudWidget.hpp/.cpp`, `CloudSettings.hpp` | Three altitude cloud tiers, global wind response, detail, cloud tint and lighting. |
| `AtmosphereWidget.hpp/.cpp`, `AtmosphereSettings.hpp` | Height/distance fog, Rayleigh/Mie scattering, cloud-shadow quality tier and volumetric budget. |
| `PhysicsWidget.hpp/.cpp` | GPU droplet simulation settings from `Settings` plus the one-shot `resetRequested` flag. |
| `WaterWidget.hpp/.cpp` | `WaterRenderer` controls and the authored per-layer `WaterSettings` vector. |
| `LayersWidget.hpp/.cpp` | Active `Scene` layer list: enable/disable, renderer kind, impostor gate, add/remove; notifies the app to repopulate and rebuild handlers. |
| `Brush3dWidget.hpp/.cpp` | Brush entry editor: target layer, SDF type, material/brush map, file-backed SVG/extrusion inputs and secondary-SDF controls. |
| `BrushInterpolationWidget.hpp/.cpp` | Edits the embedded `BrushSdfTarget` of the selected brush for two-SDF interpolation. |
| `TextureViewerWidget.hpp/.cpp` (`TextureViewer`) | Base texture-layer browser with `MaterialProperties` editing, map previews and video-slot assignment. |
| `TextureMixerWidget.hpp/.cpp` | `MixerParameters` editor for the twelve blend layers, shared material editor and Albedo/Normal/Bump preview tabs. |
| `VideoTextureWidget.hpp/.cpp` | Clip list, load/unload, transport/seek/loop, live previews and the material bound to each video slot. |
| `ImpostorWidget.hpp/.cpp` | `ImpostorService` capture and inspection of Fibonacci-sphere grass billboard views. |
| `GrassWidget.hpp/.cpp` | `VegetationRenderer` grass tufts (scale, colour, impostor hand-off). |
| `WindWidget.hpp/.cpp`, `WindParticlesWidget.hpp/.cpp` | Shared wind field and tornado slots; trail presentation from `Settings::windParticles` and optional raymarched wind surface. |
| `RaymarchWidget.hpp/.cpp` | SDF effect controls (surface/volume/emissive/transparent, fire and smoke) bound directly to `SdfEffectConfig`. |
| `TreeWidget.hpp/.cpp`, `TestSceneWidget.hpp/.cpp` | Generated-tree parameters with a local skeleton preview and deferred rebuild; Test tab shape dropdown. |
| `MusicWidget.hpp/.cpp` | Music loading/decoding, transport, FFT/waveform display and compact audio features for music-reactive water. |
| `OctreeExplorerWidget.hpp/.cpp` | Recursive octree/layer browser with node flags and optional debug-cube output. |
| `RenderTargetsWidget.hpp/.cpp` | Thumbnails of sky, solid colour/depth, water colour/depth and offscreen brush previews, with a depth-linearize pipeline. |
| `QueueTimelineWidget.hpp/.cpp` | Per-queue timeline from `VulkanApp`'s `QueueSegment` snapshots (latest-frame grid or rolling Gantt). |
| `VulkanResourcesManagerWidget.hpp/.cpp` | Instance/device/swapchain/queue/descriptor/pipeline views plus per-queue in-flight activity history. |
| `RadialMenu.hpp/.cpp`, `RadialMenuIcons.hpp`, `Page.hpp`, `SubPage.hpp`, `RingType.hpp` | Radial HUD: page/subpage/texture/label/HSV rings, navigation stack and Font Awesome codepoint labels. Driven by `events/RadialMenuHandler`. |
| `StatsOverlay.hpp/.cpp` | Top-left performance overlay; `app::StatsOverlayData` is filled by the app, so the overlay holds no application back-pointer. |

## Notes

- ImGui is a release-build feature (`-DUSE_IMGUI`); the standalone `bin/server`
  object set filters out `widgets/*.o`, so no panel is linked into the headless
  server.
- `WeatherWidget` is the single entry point for environment editing: the
  former Light/Sky/Clouds/Atmosphere/Water/Wind windows are composed as tabs
  and are no longer registered with `WidgetManager`.
- `WidgetManager` does not own the edited state, and nothing here owns a
  renderer, `Scene`, `Settings` or `Camera`; those lifetimes stay with `MyApp`.
  `ImpostorWidget` and `VideoTextureWidget` hold `shared_ptr` services.
- Shared editor building blocks live in [components/README.md](components/README.md);
  the controller-side menu logic is in [events/README.md](../events/README.md).
