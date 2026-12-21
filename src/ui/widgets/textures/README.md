# `src/ui/widgets/textures/`

The Textures editor window, organised like [`../weather/`](../weather/README.md)
and [`../mixer/`](../mixer/README.md): a window shell, a borrowed-reference
context, tab content and reusable group panels in [`components/`](components/README.md).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `TextureViewerWidget.hpp/.cpp` | Window shell: builds `textures_ui::Context` and draws the five tabs (Textures / Video / Water / Foliage / Groups). |
| `Context.hpp` | `textures_ui::Context`: borrowed texture array, material table, material library, video service, `SurfaceEffectStore` and callbacks, plus material/group selection. |
| `MaterialsTab.hpp/.cpp` | Shared body of the four material-kind tabs: preview first with a full-width image and a 4-row paginated picker; the shared editor and all other fields (including the per-material **Surface Mapping** combo and the **Surface Effects** stack editor for the selected material slot) follow in the next column. Surface-effect edits call `ctx.onSurfaceEffectsChanged(currentIndex)` after `markChanged()` so `MyApp` re-uploads the sidecar buffers. |
| `GroupsTab.hpp/.cpp` | Grid of every `MaterialGroup` albedo preview, group creation from the current material, and an editor for the selected group. |
| `components/` | `MaterialGroupPreview` (weighted albedo thumbnail) and `MaterialGroupEditor` (name, variations, mixer and vegetation signals). |

## Tabs

| Tab | Source |
|---|---|
| Textures / Video / Water / Foliage | `textures_ui::drawMaterialsTab` — the selected material follows the tab's `MaterialKind`; editor, preview and picker. |
| Groups | `textures_ui::drawGroupsTab` — create groups, see all group results at once, select and edit one. |

The window never owns edited state: `TextureArrayManager`, the `MaterialProperties`
vector, `MaterialMixLibrary` and `VideoTextureService` belong to `MyApp`. Group
edits call `MaterialMixLibrary::touch()` so the next frame re-uploads the mix tables.

## Related documentation

- [`../../materials/README.md`](../../materials/README.md) — CPU material-group model.
- [`../../docs/specs/material_mixing.md`](../../docs/specs/material_mixing.md) — design notes and debug views.
- [`../README.md`](../README.md) — widget index.
- [`components/README.md`](components/README.md) — group panels.
