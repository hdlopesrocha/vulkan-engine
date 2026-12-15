# `shaders/renderer/post/`

Final single-pass compositing for the tabbed single-scene view: sky background plus solid, water, brush, vegetation, SDF/fire, debug and video inputs, with atmosphere and cloud transmittance folded in. Overlays are resolved against the stored depth rather than a depth attachment.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `PostProcessRenderer.frag` | Fragment | Reads the scene, sky and overlay colour/depth targets (set 0 bindings 0-21), composites them back to front, applies the video layer's blend mode and writes the swapchain colour. Includes [`Atmosphere.glsl`](../../includes/weather/Atmosphere.glsl), [`Clouds.glsl`](../../includes/weather/Clouds.glsl) and [`AtmosphericSdf.glsl`](../../includes/weather/AtmosphericSdf.glsl); the atmospheric SDF composite runs before the atmosphere/fog step and is gated by `sky.atmSdfMode.x`. The atmospheric rays use `sky.volumetricShadowSteps`; zero steps skip the whole quadrature while analytic fog remains. |

## Notes

- Vertex stage: the shared [`../Fullscreen.vert`](../Fullscreen.vert); the fragment samples depth textures instead of attaching a depth buffer.
- Inputs include the raymarched solid colour/depth, the water body/column pair used by the optional depth-guided blur, brush colour/depth, vegetation colour/depth, the SDF volume colour, debug cube colour/depth and the video layer colour/depth. Binding 21 re-binds the scene/atmosphere block; the wind-field binding 27 comes with that layout.
- A 32 B per-command-buffer push constant carries `windTime`, `sunDirection` and `dayFactor` for the wind debug views and the atmospheric SDF composite.
- Atmospheric SDF composite (step 7.5): raymarches `sky.atmSdf*` brush-SDF repetitions (configurable Fibonacci / blue-noise / Perlin FBM positioning; `AtmosphericSdf.glsl` pulls the Perlin include itself) between the wind debug overlay and step 8 atmosphere. The ray is clipped by `sdfObstacleDepth` (solid + vegetation + visible water + brush) so foreground geometry occludes shapes while sky rays reach `maxDistance`; step 8 then applies atmosphere/fog to the composited colour on finite-depth pixels. Disabled mode costs one `sky.atmSdfMode.x` compare.
- Video blend modes come from [`BlendModes.glsl`](../../includes/BlendModes.glsl); the video SDF shape shaders store the mode in the colour alpha for this pass to decode.
- CPU owner: [`PostProcessRenderer`](../../../vulkan/renderer/post/PostProcessRenderer.hpp).
