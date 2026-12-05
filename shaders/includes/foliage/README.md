# `shaders/includes/foliage/`

Shared GLSL declarations for the leaf-card foliage. None of these files is a
stage entry point; `Foliage.vert`/`Foliage.frag` include them.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `LeafAtlas.glsl` | Atlas grid constants (4x2 cells of 512 px, six populated cells), card UV inset, array-layer UV helper and the packed-2D-atlas equivalent for tools/tests. |
| `Wind.glsl` | Safe normalize, XZ wind-direction helper, whole-card sway and per-corner flutter. No bindings; callers pass time, strength and the card frame. |
| `FoliageParams.glsl` | The shared 48-byte push-constant block (`wind`, `flutter`, `render`) used identically by both stages. |

## Notes

- `FoliageRenderer` splits the packed atlas into six 2D-array layers, so the
  cell index is the layer index. `foliageLayerUV()` builds the
  `(u, v, layer)` coordinate.
- `foliageCardUV()` insets by 1.5 texels; keep the transparent cell border out
  of the filtered sample.
- Wind helpers are pure functions (no UBO); the caller supplies the frame's
  time/direction/strength from the renderer push constants.
- CPU twin constants live in [`../../../models/tree/foliage/FoliageLeafType.hpp`](../../../models/tree/foliage/FoliageLeafType.hpp)
  and the renderer push block in
  [`../../../vulkan/renderer/foliage/FoliageRenderer.hpp`](../../../vulkan/renderer/foliage/FoliageRenderer.hpp).
