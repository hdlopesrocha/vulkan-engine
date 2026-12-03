# `vulkan/renderer/brush/`

SDF-driven brush preview. Instead of rasterizing a tessellated brush mesh, `BrushSdfRenderer` uploads the selected `BrushEntry` into a small per-frame UBO and ray-marches the brush field with a fullscreen fragment pass into offscreen color and front-depth targets. The post-process composite overlays those targets; the `SolidRenderer` also binds the same params set so the solid shader evaluates the brush SDF directly for PAINT/REMOVE mode.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `BrushSdfRenderer.hpp`, `.cpp` | Owns per-frame params buffers/descriptor sets, the raymarch pipeline and the offscreen color/depth targets; `recordPass()` draws the preview and `updateParams()` fills the UBO. |

## Notes

- `BrushSdfUBO` (`../../ubo/BrushSdfUBO.hpp`) is the single description consumed by both the preview and the solid shader; the GLSL layout lives in `../../../shaders/includes/brush/BrushSdf.glsl`.
- Color and front-depth views are exposed per frame in flight, so recording a new preview never races a frame still sampling the old target.
- A radius of zero or less disables the preview and the PAINT/REMOVE intersection test for that frame.
- Shaders: `../../../shaders/renderer/Fullscreen.vert` and `../../../shaders/renderer/brush/BrushSdf.frag`.
