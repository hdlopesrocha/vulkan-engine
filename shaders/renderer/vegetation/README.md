# `shaders/renderer/vegetation/`

Renders the legacy/selectable bladed-grass layer through paired depth and colour passes, and the far-distance impostor quads that replace the blades beyond a distance threshold. The default SDF-repetition grass path renders in `SdfRenderer.frag` instead; this renderer remains the `Bladed` `GrassMode` path. A separate capture pipeline bakes the impostor atlas from the same procedural blades. Blade colour is texture-driven: it adopts the hue of the terrain material under the tuft.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `VegetationRenderer.vert` | Vertex | Expands one triangle per blade (twelve blades per tuft), applies instance placement, terrain tilt and shared-field wind sway, and emits the blade varyings. Forwards the instance's terrain material as a flat `int`. Also compiled with `VEG_CAPTURE` as the capture vertex stage. |
| `VegetationRenderer.frag` | Fragment | Procedural root-to-tip colour and per-variant palette, tinted from the terrain material's albedo at the tuft's world XZ and the owning Material Group's `vegetationTint`; ambient, Lambert, Blinn-Phong and cloud shadows; opaque, no alpha discard. |
| `VegetationRendererDepth.frag` | Fragment | Depth-only prepass for the blades: every blade pixel writes depth, no colour and no discard. Declares the shared blade varyings (including the terrain material) so the vertex/fragment interface matches the colour pipeline. |
| `VegetationRendererImpostor.vert` | Vertex | Emits the camera-facing far-LOD quad, selects the Fibonacci view layer and applies the same instance rotation and surface tilt as the blade path. |
| `VegetationRendererImpostor.frag` | Fragment | Samples the albedo and normal arrays, reconstructs the captured surface point from the depth array and writes `gl_FragDepth` so the colour pass depth-matches the prepass. |
| `VegetationRendererImpostorDepth.vert` | Vertex | Impostor depth prepass vertex stage: same quad and layer selection, forwards the instance transform and the layer index. |
| `VegetationRendererImpostorDepth.frag` | Fragment | Fetches the captured depth, rebuilds the world position with the runtime transform and writes the reprojected depth. |
| `ImpostorCapture.frag` | Fragment | Capture pass: writes unlit composite albedo, the world-space blade normal and device depth for the 60-layer (3 types x 20 views) arrays. Declares the shared blade varyings, including the (unused) terrain material, to keep the capture interface matched. |

## Notes

- The blade colour and depth pipelines share `VegetationRenderer.vert`; the impostor colour and depth passes use the separate `VegetationRendererImpostor.vert` and `VegetationRendererImpostorDepth.vert`. The colour pipelines test `LESS_OR_EQUAL` against the prepass depth and do not write depth.
- The instance payload is unchanged at **32 bytes**: `vec4(world position, variant + rotation fraction)` plus `vec4(surface normal, terrain material as float)`. The terrain material rides in the normal's `.w`, so no new per-instance field was added for the material-driven tint.
- Texture-driven blade colour: the blade fragment samples `albedoArray` at `inWorldPos.xz * 0.20`, divides by the texel luminance (luminance-preserving), blends that hue in by `kTerrainColourInfluence = 0.65` and multiplies by `materialGroups[mixPrimaryGroup(material)].vegetationTint.rgb`. There is **no global green tint**, so a dry/yellow layer yields dry/yellow blades and a dark forest-floor layer yields dark blades.
- The blade fragment includes [`../../includes/solid/MaterialMixCore.glsl`](../../includes/solid/MaterialMixCore.glsl), so it declares the set-0 mixing bindings 15–17 (and 14 transitively) to read the group tint; `albedoArray` comes from [`../../includes/Textures.glsl`](../../includes/Textures.glsl).
- Wind, blade palette and tilt code live in [`weather/WindField.glsl`](../../includes/weather/WindField.glsl), [`BladeGrass.glsl`](../../includes/vegetation/BladeGrass.glsl), [`GrassShading.glsl`](../../includes/vegetation/GrassShading.glsl), [`ImpostorViews.glsl`](../../includes/vegetation/ImpostorViews.glsl) and [`NormalTilt.glsl`](../../includes/vegetation/NormalTilt.glsl).
- `ImpostorCapture.vert` is not a source file: the Makefile builds it from `VegetationRenderer.vert` with `-DVEG_CAPTURE=1`. That variant omits the set 2 `WindParamsBlock` declaration and compiles the wind skew to zero, matching the capture pipeline's set 0-only layout (`ImpostorCapture.frag` also declares only set 0).
- The density that decides *where* blades spawn is material-driven and evaluated on the CPU once per surface node; the solid path's debug views 70–75 show the same densities on the terrain, so a mismatch separates a mixing problem from a placement problem. See [`docs/specs/material_mixing.md`](../../../docs/specs/material_mixing.md).
- `VegetationRenderer.vert` scales absolute wind sway/drag by `clamp(billboardScale / 10, 0.05, 2.0)` (the wind strength is authored for 10 m reference tufts), so diorama-scale tufts do not bend metres or several times their own height; both the shared drag term and the per-blade sway amplitude use the scale factor.
- CPU owners: [`VegetationRenderer`](../../../vulkan/renderer/vegetation/VegetationRenderer.hpp) and [`ImpostorCapture`](../../../vulkan/renderer/vegetation/ImpostorCapture.hpp).
