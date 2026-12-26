# `src/ui/widgets/`

ImGui editor panels built on the standardized `Widget` base
(`title`, `WidgetCategory`, icon, visibility, `render()`). Every panel is
registered with `WidgetManager`, which sorts by category and builds the
categorized **Panels** menu (`Panels > <Category> > <Widget>`) in
`Widget::Widget` category order: Scene & Objects, World & Environment,
Rendering, Materials & Textures, Geometry & Procedural, Input & Controls,
Media, Diagnostics, Animation.

Tabbed panel windows were removed: Editor sections use the shared
submenu-style `ImGuiComponents::SelectionMenuField` selector, and the main
Environment menu exposes Weather sections directly as categorized submenus.
Labeled controls use `components/InputHelpers.hpp` (checkbox, slider, drag,
input text/number, combo, color, button/toggle, radio and selection menu
helpers with consistent labels, widths, IDs and tooltips).

**API reference:** [API.md](API.md)

## Panels by category

| Category | Panels |
|---|---|
| Scene & Objects | Camera View, Scene Layers, Test Object Selector, SDF Compression |
| World & Environment | Weather & Environment (with Environment menu sections), Open World Terrain (available only while the active scene type is `open-world`), Tree Foliage Settings, Tree Generator (procedural tree lab with `.vktree` import/export and `.vkmodel` model export), Grass Settings, Water Droplets |
| Rendering | Renderer Settings (Grass mode selector `Bladed`/`None`/`SDF Repetition`, **SDF Vegetation** section with SDF Leaves, Patch Size, Grass Height, Coverage, Wind Response, Flowers, Small Plants, Leaf Density and Leaf Wind, plus render/SDF/raycast/mapping controls), Graphics Quality Presets, Render Target Viewer, Raymarch Quality, Impostor Atlas Viewer |
| Materials & Textures | Texture & Material Editor, Procedural Material Generator (Material Library / Recipes selector with category grouping and Apply Recipe, Continuous 3D Coordinates section, True SDF Displacement section with effective bound readout, disabled-surface-channel note, Displacement & Surface Diagnostics quick views), Procedural Texture Lab (default Plane test shape with left→right rock/sand/water biome bands; selected entry Biome Region drag/slider interval, Size/Center drag inputs, Intensity and Edge Softness sliders), Video Texture Manager, Texture Mixer Editor |
| Geometry & Procedural | Octree Inspector, Text SDF Editor, Brush Editor (per-entry Render Brush toggle plus Opacity), Composite Brush Editor |
| Input & Controls | Controller Bindings, Gamepad & Nunchuk |
| Media | Music Player & Analyzer |
| Diagnostics | GPU Profiling, Performance Stats, GPU Queue Timeline, Vulkan Memory & Resources |
| Animation | Animation Studio (project/sequences + project controls, Bullet Animation / Particle Physics / Wall Destruction / Real Brick Wall Destruction presets, SDF Wall Destruction and Real Brick Wall Destruction per-sequence control sections, per-sequence and batch MP4 render controls, recoverable/interrupted export panel with Resume Export / confirmed Restart Export, Scene Recipe editor, Action Log with filters/grouping/multi-select/edit/inspect/jump, playback clock/scrubbing/speed, Simulation Timeline fixed-step/seed editor, zoomable property timeline with extrapolation/constraints, keyframe/track/modifier editing, camera presets/path overlay, 2D overlay layer editor (add/remove/reorder image or text layers, per-animation opacity, position/size, image path, multiline text, font/size/line-height/color/shadow, reset branding defaults (single 480 px tall bottom-left green-keyed banner video), clear overlays), audio clips/waveforms, export settings, render progress/diagnostics) |

`AnimationStudioUiHost.hpp` defines the narrow interface between the Animation Studio panel and the app controller (keeping the UI layer independent of `src/app/`).

Subfolders: `weather/` (weather page widgets and components), `textures/`
(texture/material editor sections), `mixer/` (hierarchy mixer panel) and
`components/` (`InputHelpers.hpp`, `ColumnLayout.hpp`, `ColumnSection.hpp`,
`FilePicker`, `MaterialEditor`, `PaginatedTexturePicker`,
`SecondarySdfControls`, `WindowGuard`).


## Procedural Materials panel

`ProceduralMaterialsWidget` (Materials category, title **Procedural Materials**)
renders non-tabbed sections: Material Selector, GPU preview, Material Library
/ Recipes (category-grouped recipe combo from
`ProceduralMaterialRecipeCatalog`, shader-file readout, Apply Recipe to the
selected base profile with optional subtype retarget, calls
`generator->notifyEdited()`), Material Info, Continuous 3D Coordinates (world /
local space combo, coordinate frequency, local origin, local yaw), Colours,
3D SDF Components, True SDF Displacement (SDF enable, positive/negative gain,
overall strength, amplitude/SDF relief, detail scale, noise intensity, detail
scale count 1..4, blend influence, non-tabbed meter of raw amplitude, effective
max `|h|` and conservative `L' <= Ld + Lh`), Structure, Imperfections, Surface
(including appearance-channel and wetness notes), and Displacement & Surface
Diagnostics quick buttons for original/displaced/final-normal/magnitude/bounds/
residual/iterations/weights/Lipschitz/LOD debug modes. The shared
`ProceduralSettingsEditor` adds matching collapsible **Continuous 3D
Coordinates** and **True SDF Displacement** groups.

## Open World Terrain panel

`OpenWorldTerrainWidget` (World category, title **Open World Terrain**) edits a
local draft copy of the active Open World tab's `OpenWorldTerrainSettings`.
`MyApp::syncOpenWorldTerrainWidget()` derives availability from the actual
active scene type every frame and calls `Widget::setAvailable()`/`setSceneActive()`
so the panel is rendered and listed in `Panels > World & Environment` only in
Open World; it is hidden/unavailable in Main, Test, Dynamic Materials, SDF
Materials and every other scene. The panel exposes **Terrain Generation
Algorithm** (`Classic fBM` default / `Fibonacci Curves`), shows the existing
Classic fBM parameters when selected, and organized Fibonacci sections
(General, Curve Structure, Fibonacci Hierarchy, Branching, Ridge and Valley,
Performance, Terrain Adaptation) when selected. Edits stay local until
**Apply / Regenerate Terrain**; the button is disabled while loading/streaming
and while there are no pending changes. Applying snapshots the sanitized
settings on the main thread, stores them on the active Open World tab
(`SceneManager::setActiveOpenWorldTerrain`), keeps the current camera and
queues the existing deferred `requestGenerate` path; Reset to Defaults only
resets the draft. The widget is not a global settings panel and has no effect
on Dynamic Materials.

The default-open **Performance Stats** panel also shows a compact SDF
compression summary for the active scene (ratio, original/compressed KiB,
templates/instances/symbols/reuse, CPU ms, max/RMS error and GPU cost estimate)
whenever analysis stats exist, with a pointer to the detailed SDF Compression
panel.

`Widget` also exposes an availability flag (`isAvailable()`/`setAvailable()`)
independent of user visibility; `WidgetManager` skips unavailable widgets in
rendering and in the Panels menu.

## SDF Compression panel

`SdfCompressionWidget` (Scene category) edits the active scene's
`SdfCompressionConfig` (enabled, all nine algorithms, quality preset,
error/displacement/normal/RMS thresholds, sampling density/depth, Fourier/
wavelet/low-rank/symbol/Lorenzo/BlockFloat/AdaptiveQuant parameters, optimizer
weights including memory-access weight, GPU runtime strategy, predecode
resolution, compact topology, Morton experiment, LOD/automatic/explicit/
hysteresis/debug view 0..12) and shows
the full `SdfCompressionStats` performance breakdown in-app: formatted original/
compressed bytes and ratio, source/surface/compressed node counts, templates,
instances, symbol count/reuse, max/RMS SDF error, surface displacement, normal
deviation, GPU cost estimate, payload bytes (templates/instances/coefficients/
residuals), region counts, total/phase timings (hashing, candidate search,
symbol, Fourier, wavelet, low-rank, optimization, serialization/deserialization)
and a per-layer results table from the last scene analysis.
"Analyze Active Scene Layers" runs `SdfCompressionEngine` over non-global layers,
updates the aggregate/per-layer stats and publishes the analyzed documents into
the active scene via `Scene::setCompressedLayerDocuments()` (keyed by
`Layer::Id`) so the host packs and uploads the live compressed GPU table; the
original octrees remain the exact fallback. Config edits call
`Scene::markSdfCompressionChanged()`, sanitizing the config and bumping
`sdfCompressionRevision()` so the renderer repacks/re-uploads the GPU table.
The **Algorithm Benchmark (All Nine Methods)** section runs the synthetic
benchmark in-app for a selectable octree depth (1–3) and displays a measured
table (compressed bytes, ratio, templates, instances, symbol reuse, max/RMS
error, displacement, GPU cost estimate, CPU ms) for Recursive, Symbol, Fourier,
Wavelet, LowRank and Hybrid.

| `HumanCharacterStudioWidget.hpp/.cpp` | Human Character Studio editor panel (WidgetCategory::World), non-tabbed Section selector with 17 dedicated sections: Character Overview; Visualization Modes (mode/layer toggles + granular region visibility); Body Editor (body type, height/trunk widths/depths, limb scales, asymmetry, posture); Skeleton Editor (bone selector, dimensions/joint positions/axes/limits, pose orientation); Joint Editor (limits/stiffness/damping/local+world axes); Muscle Editor (per-muscle catalogue data, volume/radius/contraction overrides, activation); Tendon and Fascia Editor; Fat Distribution (global/regional/visceral/facial/asymmetry/presets); Skin Editor (global + per-region modifiers + wrinkle preview); Face Editor (eyes/nose/mouth/jaw/cheeks/ears/expressions); Ear and Nose Editor; Hand Editor (palm/digits/thumb/nails/tendons/creases/gestures); Foot Editor (arch/heel/toes/nails); Pose and Expression Presets; Anatomy Explorer (regions, landmarks); Validation Cameras (camera list + landmarks + joint axes); Character Diagnostics (bodies/capacity/deformer rebuild counts/layer counts). Controls mutate the controller's actual anatomy/pose and trigger incremental rebuilds. |
