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
| `SettingsWidget.hpp/.cpp` | Global `Settings` editor plus pointers to the atmosphere/cloud/sky blocks, the optional `SurfaceMappingManager` diagnostics and the Classic/Futuristic editor-theme selector; `resetToDefaults()` restores the application defaults. Includes the **Surface Texture Mapping** section: per-material requested SDF/Spline indicators, mapping diagnostic shortcuts (IDs 80–94), collapsible shared SDF/Spline parameter editors (shown when requested by the material table) and live seed/chart/build/memory/GPU-stat readouts; surface mapping itself is configured per material in Textures > Materials. **Procedural SDF Materials** section: quality preset (`Performance`/`Balanced`/`High Quality`/`Ultra Quality`), geometry/shading detail, fBm octaves, pebble candidate radius combo, LOD detail filter, evaluation budget and SDF inspection shortcut combo (Wireframe, Seam, Distance, Composite Normal, Lipschitz); the debug combo also lists all eighteen SDF diagnostic IDs 95–112. |
| `CameraWidget.hpp/.cpp` | Camera move/angular-speed editor with a live position and Euler readout, plus `Reset Camera` (restores the active scene's initial pose) and `Reset Orientation`. |
| `ControllerParametersWidget.hpp/.cpp`, `GamepadWidget.hpp/.cpp` | Per-controller page/subpage navigation, brush apply mode, and live gamepad/joystick plus Wiimote/Nunchuk state. |
| `GraphicsQualityWidget.hpp/.cpp` | Right-edge preset buttons (Minimal is the startup default and marches the flat base SDF; Maximum enables true displacement / 3D procedural SDF CSG); only queues `SetGraphicsQualityEvent` so `MyApp` applies the settings command plus the atmospheric-rays and wind masters. |
| `weather/` | Weather editor window and all weather-specific tabs; see [weather/README.md](weather/README.md). |
| `weather/components/` | The twelve weather component panels (Lights, Sky, Night, Stars, Moon, Aurora, Clouds, Atmosphere, Atmospheric SDF, Water, Wind, Wind Trails); each keeps a standalone `render()` and exposes `renderContent()` for the Weather tabs. See [weather/components/README.md](weather/components/README.md). |
| `PhysicsWidget.hpp/.cpp` | GPU droplet simulation settings from `Settings` plus the one-shot `resetRequested` flag. |
| `LayersWidget.hpp/.cpp` | Active `Scene` layer list: independent Render/Impostor gates, renderer kind, add/remove; notifies the app to repopulate chunk layers and rebuild handlers. Renders the app-global shared layers (the biome trees) in a separate, read-only-structure section with Render/Impostor gates. |
| `Brush3dWidget.hpp/.cpp` | Brush entry editor: target layer, SDF type (including the generic Prism sides/radius/half-depth controls), material/brush map, file-backed SVG/extrusion inputs and secondary-SDF controls. |
| `CompositeBrushWidget.hpp/.cpp` | Edits the selected brush's recursive composite SDF tree (including linear `Blend`). Replaces the removed two-SDF interpolation window. |
| `mixer/` | Texture Mixer editor window, tabs and noise-specific panels; see [`mixer/README.md`](mixer/README.md). |
| `textures/` | Textures editor window: Materials and Groups tabs, group previews and group editing; see [`textures/README.md`](textures/README.md). |
| ~~`TextureMixerWidget.hpp/.cpp`~~ | Removed: the baked-texture mixer editor is superseded by `MaterialMixLibrary` / `TextureMaterialMixer` (see `mixer/` and the `mixer.set` agent command). |
| `ProceduralMaterialsWidget.hpp/.cpp` | Per-texture GPU procedural material editor: source-material combo over the 113-entry catalogue with loaded/procedural brushIndex readout, cache slot/layer/status, Material Group membership/jump, Use as Procedural/Loaded Brush and reset controls, subtype/seed, colour, **3D SDF Components & Biome Mixing** (primary/secondary/joint/accent percentages, organic mixing, relief depth, live SDF toggle), structure/imperfection/surface controls, seven preview tabs (Combined GPU/Albedo/Normal/Height/Roughness/AO/Loaded Albedo), resolution selector and generator profiling stats. Per-material surface mapping is edited in the Textures tab (`MaterialsTab`), not here. |
| `ProceduralTextureLabWidget.hpp/.cpp` | Full-window Procedural SDF Texture Studio workspace (active only for the lab scene): left 113-material searchable library with family filter/GPU thumbnails/loaded-vs-procedural comparison/Add; centre live 3D viewport with drag orbit/zoom/right-drag object rotation and shape/transform/mapping/preview toolbar; right composition list/sliders, distribution/noise/background editor, mapping, GPU SDF Graph Studio (definition/metrics/reference-map inspector, multi-scale controls, reusable node list/add/duplicate/delete/reorder, mesh/CSG/noise/realism node parameter editor, six per-node material slots, graph reuse from any pack and live validation), studio lighting and complete selected-material parameter editor; bottom preset v2 load/save/save-overrides/duplicate/delete/rename/restore/randomize controls, active-count/status and real GPU/CPU profiling. |
| `ProceduralSettingsEditor.hpp/.cpp` | Reusable collapsible complete editor for one `ProceduralTextureSettings` (identity/seed, colours, pattern/structure, imperfections, PBR response, large-scale variation, 3D SDF fractions/technique/enabled) used by the lab panel. |
| `VideoTextureWidget.hpp/.cpp` | Clip list, load/unload, transport/seek/loop, live previews, the material bound to each video slot and the full Albedo-derived **Bump & Carving** control set (enable, extraction, transformation, contrast, offset, strength, signed world height scale, spatial scale). |
| `ImpostorWidget.hpp/.cpp` | `ImpostorService` capture/inspection of Fibonacci-sphere grass billboard views, plus a read-only tree-impostor atlas browser (layer combo, view grid, zoom preview, wind controls) attached through `setTreeImpostorRenderer()`. |
| `GrassWidget.hpp/.cpp` | `VegetationRenderer` grass tufts (scale, colour, impostor hand-off). |
| `FoliageWidget.hpp/.cpp` | Tree leaf-card controls (density, card size, atlas leaf pair, wind/flutter/branch sway, cull distance, tint) plus a CPU atlas preview; mirrors edits into `FoliageRenderer` and can request a rebuild. |
| `RaymarchWidget.hpp/.cpp` | SDF effect controls (surface/volume/emissive/transparent, fire and smoke) bound directly to `SdfEffectConfig`, plus the terrain-octree section: screen-space hit epsilon, distance-adaptive raymarch LOD (cell target in pixels, near/far step-budget ramp), unified ray transport A/B controls (unified traversal B, adaptive bounded medium C, interval merging D, contribution-aware E, medium segment budget 2..16 and contribution epsilon 0..0.05), and experimental SVSO controls (enable Virtual SDF Octree, shared cache, max virtual depth 1..6, max virtual nodes/ray 8..512 slider writing 1..1024, min cell size metres, sampling strategy centre/corners/adaptive/adaptive+parent reuse and detailed performance statistics). |
| `TextWidget.hpp/.cpp` | Font-to-SDF text editor: enable, font path/reload, UTF-8 text, em height, width, extrusion depth, spacing, world transform, material and glyph/atlas diagnostics; edits call `SdfRenderer::applyText()`. |
| `TreeWidget.hpp/.cpp`, `TestSceneWidget.hpp/.cpp` | Generated-tree parameters with a local skeleton preview and deferred rebuild, including the default-off **Light emission** toggle/controls (crown-center point light + halo; light-only edits skip rebuilds); Test tab shape dropdown, per-role paginated thumbnail material pickers (loaded albedo tiles + GPU-shader 64x64 procedural sample tiles with a `P` badge, pairs sorted by base brushIndex ignoring the MSB, hover tooltips, Reset Material Picks) and the `Text` glyph inputs (character, discovered TTF/OTF font or custom path, height/width/extrusion depth in metres). |
| `MusicWidget.hpp/.cpp` | Music loading/decoding, transport, FFT/waveform display and compact audio features for music-reactive water. |
| `OctreeExplorerWidget.hpp/.cpp` | Recursive octree/layer browser with node flags and optional debug-cube output. |
| `RenderTargetsWidget.hpp/.cpp` | Thumbnails of sky, solid colour/depth, water colour/depth and offscreen brush previews, with a depth-linearize pipeline. |
| `QueueTimelineWidget.hpp/.cpp` | Per-queue timeline from `VulkanApp`'s `QueueSegment` snapshots (latest-frame grid or rolling Gantt). |
| `VulkanResourcesManagerWidget.hpp/.cpp` | Instance/device/swapchain/queue/descriptor/pipeline views, per-queue in-flight activity history, and a Pipeline Manager diagnostics tree (requests/unique/dedup, compile timings/failures/queue/workers, shader/layout reuse, cache load/save, GPL/binary/prewarm counters). |
| `RadialMenu.hpp/.cpp`, `RadialMenuIcons.hpp`, `Page.hpp`, `SubPage.hpp`, `RingType.hpp` | Radial HUD: page/subpage/texture/label/HSV rings, navigation stack and Font Awesome codepoint labels. Driven by `events/RadialMenuHandler`. |
| `ProfilingWidget.hpp/.cpp`, `StatsWidget.hpp/.cpp`, `StatsOverlayData.hpp`, `StatsMemoryBudget.hpp` | Registered movable/closable widgets splitting the former fixed top-left overlay: **Profiling** shows GPU/CPU timing and SDF-engine counters; **Stats** shows loaded/visible counts, chunk-mesh utilization and GPU memory budgets. `app::StatsOverlayData` (and its `app::StatsMemoryBudget` rows) is filled by the app; the widgets hold only a pointer to that plain snapshot and no application back-pointer. |

## Notes

- ImGui is a release-build feature (`-DUSE_IMGUI`); the standalone `bin/server`
  object set filters out `widgets/*.o`, so no panel is linked into the headless
  server.
- `WeatherWidget` is the single entry point for environment editing: the twelve
  panels under [weather/components/](weather/components/README.md) are composed
  as tabs and are no longer registered with `WidgetManager`. The
  weather-specific tabs (Weather, Season, Snow, Dust) and window live in
  [weather/](weather/README.md).
- `WidgetManager` does not own the edited state, and nothing here owns a
  renderer, `Scene`, `Settings` or `Camera`; those lifetimes stay with `MyApp`.
  `ImpostorWidget` and `VideoTextureWidget` hold `shared_ptr` services, and
  `ProceduralMaterialsWidget` borrows its generator, texture arrays, settings,
  brush manager and optional `MaterialMixLibrary`.
- `LayersWidget` uses the Render gate as the only toggle for solid/water
  rendering (freeing meshes on hide, repopulating on show or renderer
  switch); there is no global "Render Solid" switch — turning every solid
  layer off in LayersWidget hides the whole solid scene.
  For impostor-backed layers Render and Impostor are independent: Render off
  does not repopulate chunks, it only notifies the host so `MyApp` switches
  between real-only, hand-off and full-impostor modes.
- `ImpostorWidget`'s tree section is opt-in: the integrator calls
  `setTreeImpostorRenderer(SceneRenderer::treeImpostorRenderer.get())` after the
  scene renderer is created, and may supply names with
  `setTreeLayerNameResolver()`. No `MyApp` include is required by the widget;
  the atlas cells are previewed through the renderer's read-only
  `getAtlasImGuiDescSet()`.
- Shared editor building blocks live in [components/README.md](components/README.md);
  the controller-side menu logic is in [events/README.md](../events/README.md).
- Supporting value types own their headers: `StatsOverlayData.hpp` and
  `StatsMemoryBudget.hpp` hold the profiling/stats snapshot, and
  [weather/Context.hpp](weather/Context.hpp) holds the weather tab context.
  Panels stay in the header named after them; the composed Textures panel is
  `textures/TextureViewerWidget.hpp`, and its Materials/Groups tab content lives
  in `textures/MaterialsTab.*` and `textures/GroupsTab.*`.
