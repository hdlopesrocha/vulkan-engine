# `src/ui/widgets/textures/components/`

Building blocks for the Textures window's Groups tab. They are stateless draw
functions: the caller owns the `MaterialGroup`, the texture descriptors and the
dirty flag.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `MaterialGroupPreview.hpp` | Weighted albedo thumbnail for one `MaterialGroup` (variation participation = weight × 2^(2·bias)). |
| `MaterialGroupEditor.hpp/.cpp` | Edits name, up to four variations, influence/scale, the group's Mixing Function and vegetation signals. |

## Related documentation

- [`../../API.md`](../../API.md) — window signatures.
- [`../../../materials/README.md`](../../../materials/README.md) — group data model.
- [`../../../docs/specs/material_mixing.md`](../../../docs/specs/material_mixing.md) — design notes.
