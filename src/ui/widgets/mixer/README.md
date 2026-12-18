# `src/ui/widgets/mixer/`

The single-panel Texture Mixer window. It browses every mixer family, shows a
CPU mask tile and edits every authored field of the selected mixer or material group.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `MixerWidget.hpp/.cpp` | Window shell; owns selection plus the CPU noise/height preview caches. |
| `Context.hpp` | `mixer_ui::Context`: borrowed brush manager, mixer library, texture array and preview caches. |
| `MixerPanel.hpp/.cpp` | The whole editor: paginated navigator, source/target columns, full field editors and mask preview. |
| `components/` | `MaskPreview`, `MaskHeightCache`, `MaterialPicker` and the Perlin/Voronoi/Bump mask controls. |

## Layout

| Section | Content |
|---|---|
| Mixer navigator | Same paginated picker as the Textures panel: three rows per page with page navigation, mask thumbnail tiles and labels for all groups, terrain mixers and texture mixers. New mixers can be created here. |
| Source / target | Two columns; each side is a single texture material or a `MaterialGroup`. |
| Authored fields | All fields of the selected group/terrain/texture mixer: names, entries, weights, biases, flags, vegetation signals and mask settings. |
| Mask preview | CPU 2D tile: black = source, white = target, grey = blend. |

The window owns no authored state: `MaterialMixLibrary`, `Brush3dManager` and
`TextureArrayManager` belong to `MyApp`. Edits call `MaterialMixLibrary::touch()`.

## Related documentation

- [`../../materials/README.md`](../../materials/README.md) — mixer/group data model.
- [`../../docs/specs/material_mixing.md`](../../docs/specs/material_mixing.md) — design notes.
- [`../textures/README.md`](../textures/README.md) — material-group browser.
