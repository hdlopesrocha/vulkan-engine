# `shaders/renderer/vegetation/`

Renders the bladed-grass layer through paired depth and colour passes, and the far-distance impostor quads that replace the blades beyond a distance threshold. A separate capture pipeline bakes the impostor atlas from the same procedural blades.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `VegetationRenderer.vert` | Vertex | Expands one triangle per blade (twelve blades per tuft), applies instance placement, terrain tilt and shared-field wind sway, and emits the blade varyings. Also compiled with `VEG_CAPTURE` as the capture vertex stage. |
| `VegetationRenderer.frag` | Fragment | Procedural root-to-tip colour and per-variant palette with ambient, Lambert, Blinn-Phong and cloud shadows; opaque, no alpha discard. |
| `VegetationRendererDepth.frag` | Fragment | Depth-only prepass for the blades: every blade pixel writes depth, no colour and no discard. |
| `VegetationRendererImpostor.vert` | Vertex | Emits the camera-facing far-LOD quad, selects the Fibonacci view layer and applies the same instance rotation and surface tilt as the blade path. |
| `VegetationRendererImpostor.frag` | Fragment | Samples the albedo and normal arrays, reconstructs the captured surface point from the depth array and writes `gl_FragDepth` so the colour pass depth-matches the prepass. |
| `VegetationRendererImpostorDepth.vert` | Vertex | Impostor depth prepass vertex stage: same quad and layer selection, forwards the instance transform and the layer index. |
| `VegetationRendererImpostorDepth.frag` | Fragment | Fetches the captured depth, rebuilds the world position with the runtime transform and writes the reprojected depth. |
| `ImpostorCapture.frag` | Fragment | Capture pass: writes unlit composite albedo, the world-space blade normal and device depth for the 60-layer (3 types x 20 views) arrays. |

## Notes

- The blade colour and depth pipelines share `VegetationRenderer.vert`; the impostor colour and depth passes use the separate `VegetationRendererImpostor.vert` and `VegetationRendererImpostorDepth.vert`. The colour pipelines test `LESS_OR_EQUAL` against the prepass depth and do not write depth.
- Wind, blade palette and tilt code live in [`weather/WindField.glsl`](../../includes/weather/WindField.glsl), [`BladeGrass.glsl`](../../includes/vegetation/BladeGrass.glsl), [`GrassShading.glsl`](../../includes/vegetation/GrassShading.glsl), [`ImpostorViews.glsl`](../../includes/vegetation/ImpostorViews.glsl) and [`NormalTilt.glsl`](../../includes/vegetation/NormalTilt.glsl).
- `ImpostorCapture.vert` is not a source file: the Makefile builds it from `VegetationRenderer.vert` with `-DVEG_CAPTURE=1`.
- CPU owners: [`VegetationRenderer`](../../../vulkan/renderer/vegetation/VegetationRenderer.hpp) and [`ImpostorCapture`](../../../vulkan/renderer/vegetation/ImpostorCapture.hpp).
