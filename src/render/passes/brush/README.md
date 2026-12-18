# `src/render/passes/brush/`

SDF-driven brush preview. Instead of rasterizing a tessellated brush mesh, `BrushSdfRenderer` uploads the selected `BrushEntry` into a small per-frame UBO and ray-marches the brush field with a fullscreen fragment pass into offscreen color and front-depth targets. The post-process composite overlays those targets; the `SolidRenderer` also binds the same params set so the solid shader evaluates the brush SDF directly for PAINT/REMOVE mode.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `BrushSdfRenderer.hpp`, `.cpp` | Owns per-frame params buffers/descriptor sets, the raymarch pipeline and the offscreen color/depth targets; `recordPass()` draws the preview and `updateParams()` fills the UBO. |

## Notes

- `BrushSdfUBO` (`../../ubo/BrushSdfUBO.hpp`) is the single description consumed by both the preview and the solid shader; the GLSL layout lives in `../../../shaders/includes/brush/BrushSdf.glsl`. Its `xComposite` word switches evaluation to a compiled recursive program held in three fixed-capacity storage buffers bound at set=1 bindings 1..3 (instructions, smooth parameters, primitive records).
- `setCompositeProgram()` uploads a cached `CompiledCompositeBrush` only when its revision changed; the program buffers are evaluated on the CPU and by the shared brush shaders. See `../../../docs/specs/composite_brush.md`.
- Color and front-depth views are exposed per frame in flight, so recording a new preview never races a frame still sampling the old target.
- A radius of zero or less disables the preview and the PAINT/REMOVE intersection test for that frame.
- `updateParams()` packs the per-`sdfType` primitive parameters (0..12) for both the source entry and its interpolation target; the generic prism (`sdfType` 12) uses `params0 = sides, circumradius, half depth, 0`.
- Shaders: `../../../shaders/renderer/Fullscreen.vert` and `../../../shaders/renderer/brush/BrushSdf.frag`.
