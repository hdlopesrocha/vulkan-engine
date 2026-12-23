# Widgets, panels and menus

## Widget contract

Every editor panel derives from `Widget` with standardized metadata:
`title`, `WidgetCategory`, icon, visibility (`show`/`hide`/`isVisible`) and
`render()`. `WidgetCategory` labels group the panels:

- Scene & Objects
- World & Environment
- Rendering
- Materials & Textures
- Geometry & Procedural
- Input & Controls
- Media
- Diagnostics
- Animation (`Animation Studio` — project controls, Scene Recipe editor, Action Log with filters/multi-select/group/reorder/duplicate/delete/disable/edit/inspect/jump/execute, deterministic playback/scrub/speed, Simulation Timeline fixed-step/seed editor, property timeline with stable targets/extrapolation/constraints, keyframe/modifier editing, camera presets and offline render/export panel)

`WidgetManager` sorts panels by category/title and renders the **Panels** menu
as `Panels > <Category> > <Widget>` submenus (with checkmarks reflecting
visibility). Widgets also carry a scene/type availability flag
(`Widget::isAvailable()` / `setAvailable()`): unavailable widgets are skipped by
rendering and by the Panels menu entirely, independent of the user's
open/closed state. `OpenWorldTerrainWidget` uses this to expose **Open World
Terrain** only while the actual active scene type is `scene::kOpenWorldType`;
all other scenes (including Dynamic Materials) do not see the panel. Its
classic fBM / Fibonacci algorithm selector edits a local draft and queues an
explicit main-thread **Apply / Regenerate Terrain** snapshot through the
existing deferred `SceneManager` rebuild while preserving the camera; settings
are owned per Open World tab (`SceneTab::openWorldTerrain()`,
`LoadOptions::openWorldTerrain`).

## Menus

The top main-menu bar right-aligns a compact status line: framerate in FPS and
frame time in milliseconds (`<fps> FPS | <ms> ms`) appears to the left of the
controller context readouts (`Keyboard CAM: ... | Gamepad ... | Wiimote ...`).

The main menu is categorized:

- **File** — `New Scene Tab` (Empty / Procedural Worlds / Test & Tools),
  `Generate Scene` (Procedural Worlds / Test & Tools), `Scene File`
  (Save / Load / Run Action), `Export` (Blender), `Exit`
- **Environment** — `Weather` (all `WeatherPage` sections as submenu items),
  `Lighting`, `Atmosphere`, `Water & Wind`
- **View** — `Scene Windows` (open/tile/maximize/restore/minimize/close/switch),
  `Interface` (Editor Theme, Fullscreen, Show Demo)
- **Panels** — categorized widget submenus built by `WidgetManager`

## Brick destruction presets

Animation Studio exposes two independent destruction presets: **Add Wall
Destruction** (original 4 s Voronoi film with `SDF Wall Destruction` settings)
and **Add Real Brick Wall** (12 s individual-brick masonry film with its own
`Real Brick Wall Destruction` settings section). Both clear the default
branding overlay layers and create editable camera position/target/FOV tracks.

## Tree Lab authored assets

`TreeWidget` (Tree Generator) includes an **Authored tree assets** section:
path input + **Import .vktree** (loads the tree and its referenced
`.vkfoliage`, publishing the parameters to the active tree scene),
**Export .vktree** (writes the current parameters/skeleton as `.vktree` plus a
`foliage/<id>.vkfoliage` sidecar), and **Export .vkmodel** (model export only,
with an export world-height control). The editor's live preview and parameter
controls remain unchanged; exported trees are loaded by scenes through authored
assets rather than runtime simulation.

## No tabbed windows

ImGui tab bars were removed from panels. Section selection uses the shared
`ImGuiComponents::SelectionMenuField` (static method on the `ImGuiComponents` class) popup submenu helper (Weather, Texture &
Material Editor, material preview maps, procedural material preview), and the
main `Environment` menu exposes weather sections directly as submenus.

## Input helpers

`src/ui/widgets/components/InputHelpers.hpp` provides consistent labeled,
tooltipped helpers for every ImGui input kind: checkbox, float/int sliders
(1–4 components), drag float/int, color edit 3/4, combo, single-line and
multiline text, integer/float input, button, toggle button, radio button and
selection menu.
