# `widgets/textures/`

The Textures editor window, organised like [`../weather/`](../weather/README.md)
and [`../mixer/`](../mixer/README.md): a window shell, a borrowed-reference
context, tab content and reusable group panels in [`components/`](components/README.md).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `TextureViewerWidget.hpp/.cpp` | Window shell: builds `textures_ui::Context` and draws the Materials/Groups tab bar. |
| `Context.hpp` | `textures_ui::Context`: borrowed texture array, material table, material library, video service and callbacks, plus material/group selection. |
| `MaterialsTab.hpp/.cpp` | Material type tabs, per-kind editor, base-image navigation, per-map previews and the compact `ScrollableTexturePicker` for selecting texture layers. |
| `GroupsTab.hpp/.cpp` | Grid of every `MaterialGroup` albedo preview, group creation from the current material, and an editor for the selected group. |
| `components/` | `MaterialGroupPreview` (weighted albedo thumbnail) and `MaterialGroupEditor` (name, variations, mixer and vegetation signals). |

## Tabs

| Tab | Source |
|---|---|
| Materials | `textures_ui::drawMaterialsTab` — unchanged material/browser workflow, now a tab. |
| Groups | `textures_ui::drawGroupsTab` — create groups, see all group results at once, select and edit one. |

The window never owns edited state: `TextureArrayManager`, the `MaterialProperties`
vector, `MaterialMixLibrary` and `VideoTextureService` belong to `MyApp`. Group
edits call `MaterialMixLibrary::touch()` so the next frame re-uploads the mix tables.

## Related documentation

- [`../../materials/README.md`](../../materials/README.md) — CPU material-group model.
- [`../../docs/material_mixing.md`](../../docs/material_mixing.md) — design notes and debug views.
- [`../README.md`](../README.md) — widget index.
- [`components/README.md`](components/README.md) — group panels.
