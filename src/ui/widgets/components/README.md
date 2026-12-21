# `src/ui/widgets/components/`

Shared UI building blocks. `InputHelpers.hpp` provides one labelled/tooltiped helper
for every ImGui input kind (checkbox, slider 1–4, drag, numeric/text input,
combo, color, button/toggle, radio, submenu selection menu). `ColumnLayout.hpp`
keeps multi-column packing and `ColumnSection.hpp` the section record.

Reusable ImGui building blocks shared by the panels in `src/ui/widgets/`. They hold no
application state and no ownership: callers pass references, callbacks or
texture handles, and the components draw one section or return whether the
edited value changed.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `ColumnSection.hpp` | Column layout section fed to `LayoutSections`: `kColumnWidth` and the `draw`/`width` pair. |
| `ColumnLayout.hpp` | Multi-column panel layout: `BeginColumnWindow`, separators, labelled fields/sliders/colour rows and `LayoutSections`. |
| `FilePicker.hpp/.cpp` | Popup file picker with primary and compatible extension filters, directory navigation, bookmarks, save mode and an optional header line. |
| `PaginatedTexturePicker.hpp/.cpp` | Page-limited (3 rows by default) texture grid spanning the available width, with page navigation and optional item labels. |
| `MaterialEditor.hpp` | Shared `MaterialProperties` editor (material kind, Angular origin, blend mode, video slot); used by the Textures, Mixer and Video panels. |
| `SecondarySdfControls.hpp` | Shared sphere/cone/cylinder geometry and blend controls for the secondary-SDF pattern used by brushes and materials. |
| `SurfaceEffectStackEditor.hpp` | Reusable layer-stack editor for one material's `SurfaceEffectStack`: preset browser (20 built-in + save/load/remove user presets under `surface_presets/`), preview controls (bypass, disable geometry, mask-only, selected-layer-only), ordered layer list (enable/type badge/reorder/duplicate/delete/intensity), and inspector for General/SDF Mask/Material & Graph/Channels/Geometry/LOD sections. Returns whether the stack changed. |
| ~~`PerlinMixControls.hpp`~~ | Moved to [`../mixer/components/`](../mixer/components/README.md). |
| ~~`VoronoiMixControls.hpp`~~ | Moved to [`../mixer/components/`](../mixer/components/README.md). |
| ~~`BumpMixControls.hpp`~~ | Moved to [`../mixer/components/`](../mixer/components/README.md). |
| ~~`MixerNoiseControls.hpp`~~ | Moved to [`../mixer/components/`](../mixer/components/README.md). |
| `WindowGuard.hpp` | RAII ImGui window guard: `ImGui::Begin` on construction, `ImGui::End` on destruction and `visible()` for the early-out. |
| `ImGuiHelpers.hpp` | Theme-aware `SectionTitle`, hover tooltips, image-or-placeholder, page-category badge and small label helpers; includes `WindowGuard.hpp` for compatibility. |
| `QueueNames.hpp` | Canonical display names for the logical GPU queues, shared by the queue widgets. |

## Notes

- Most components are header-only inline code. `FilePicker` and `PaginatedTexturePicker`
  have a `.cpp` and must be linked; they are already part
  of the `src/ui/widgets/components/*.cpp` build set.
- Namespaces are `ImGuiComponents`, `MaterialEditor`, `SecondarySdfControls`,
  `ImGuiHelpers` and `QueueNames`; the mixer panels live under
  [`../mixer/components/`](../mixer/components/README.md). Components never store pointers to renderers
  or scenes, so they can be embedded in several panels.
- `MaterialEditor` and `SecondarySdfControls` are the single source of truth for
  their labels, ranges and tooltips; brush and material panels both call them so
  the parameter sets cannot drift.

| `InputHelpers.hpp` | Complete labelled input helper set; exposes `SelectionMenuField` for submenu-style section selectors (no tab bars). |
