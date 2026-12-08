# `widgets/mixer/`

The single Texture Mixer editor window, organized like
[`../weather/`](../weather/README.md): a window shell, a borrowed-reference
context, tab content and reusable panels in [`components/`](components/README.md).

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `MixerWidget.hpp/.cpp` | Window shell: builds `mixer_ui::Context` (including the borrowed texture array), draws the tab bar and marks the shared library dirty after noise edits. |
| `Context.hpp` | `mixer_ui::Context`: borrowed brush manager, mixer library, selected brush entry and tab selection indices. |
| `MixerTabs.hpp/.cpp` | Mixer-list tab (reusable explicit-weight mixers, 50/50 Grass/Sand preset) and noise/bump tab for the selected group or terrain mixer. |
| `components/` | Noise-specific panels (Perlin, Voronoi, Bump height and their dispatcher) plus `MixerTexturePreview`, the weighted albedo thumbnail. |

## Tabs

| Tab | Source |
|---|---|
| Mixers | `mixer_ui::drawMixersTab` — mixer id, stroke blend, shared mixer list, preset creation and a preview of the current mixer. |
| Preview | `mixer_ui::drawPreviewTab` — a grid of **all** shared mixers and their weighted albedo results, visible at once. |
| Noise / Bump | `mixer_ui::drawNoiseTab` — target selector plus `MixerNoiseControls::draw` (one Mixing Function choice: Perlin, Voronoi or Bump height). |

The window never owns the state it edits: `MaterialMixLibrary`,
`Brush3dManager` and the `TextureArrayManager` used for previews are owned by
`MyApp`. The recursive composite SDF editor stays
in [`../CompositeBrushWidget`](../CompositeBrushWidget.hpp).

## Related documentation

- [`../../materials/README.md`](../../materials/README.md) — the CPU authoring model.
- [`../../docs/material_mixing.md`](../../docs/material_mixing.md) — design notes.
- [`../README.md`](../README.md) — widget index.
- [`components/README.md`](components/README.md) — the noise-specific panels.
