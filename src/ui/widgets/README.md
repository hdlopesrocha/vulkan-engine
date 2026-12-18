# `src/ui/widgets/`

ImGui editor panels built on the standardized `Widget` base
(`title`, `WidgetCategory`, icon, visibility, `render()`). Every panel is
registered with `WidgetManager`, which sorts by category and builds the
categorized **Panels** menu (`Panels > <Category> > <Widget>`) in
`Widget::Widget` category order: Scene & Objects, World & Environment,
Rendering, Materials & Textures, Geometry & Procedural, Input & Controls,
Media, Diagnostics.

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
| Scene & Objects | Camera View, Scene Layers, Test Object Selector |
| World & Environment | Weather & Environment (with Environment menu sections), Tree Foliage Settings, Tree Generator, Grass Settings, Water Droplets |
| Rendering | Renderer Settings, Graphics Quality Presets, Render Target Viewer, Raymarch Quality, Impostor Atlas Viewer |
| Materials & Textures | Texture & Material Editor, Procedural Material Generator, Procedural Texture Lab (default Plane test shape with left→right rock/sand/water biome bands; selected entry Biome Region drag/slider interval, Size/Center drag inputs, Intensity and Edge Softness sliders), Video Texture Manager, Texture Mixer Editor |
| Geometry & Procedural | Octree Inspector, Text SDF Editor, Brush Editor, Composite Brush Editor |
| Input & Controls | Controller Bindings, Gamepad & Nunchuk |
| Media | Music Player & Analyzer |
| Diagnostics | GPU Profiling, Performance Stats, GPU Queue Timeline, Vulkan Memory & Resources |

Subfolders: `weather/` (weather page widgets and components), `textures/`
(texture/material editor sections), `mixer/` (hierarchy mixer panel) and
`components/` (`InputHelpers.hpp`, `ColumnLayout.hpp`, `ColumnSection.hpp`,
`FilePicker`, `MaterialEditor`, `PaginatedTexturePicker`,
`SecondarySdfControls`, `WindowGuard`).
