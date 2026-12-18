# `src/ui/widgets/mixer/components/`

Reusable panels of the Texture Mixer window. They are stateless draw helpers
except for `MaskHeightCache`, which is owned by the window.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `MaskPreview.hpp/.cpp` | CPU mask tile (black source, white target, grey blend) for Perlin, Voronoi or Bump masks. |
| `MaskHeightCache.hpp/.cpp` | Lazily decoded material height maps for Bump masks. |
| `MaterialPicker.hpp/.cpp` | Picks a material or a `MaterialGroup` for a mixer side. |
| `MixerNoiseControls.hpp` | 3-way mask selector plus the Perlin/Voronoi/Bump knobs and height gate. |

## Related documentation

- [`../API.md`](../API.md) — window signatures.
- [`../../../materials/README.md`](../../../materials/README.md) — mix data model.
- [`../../../docs/specs/material_mixing.md`](../../../docs/specs/material_mixing.md) — design notes.
