# `shaders/includes/`

Shared GLSL include library used by both entry-point families. Files here declare descriptor bindings, decode packed buffers into named views and provide the shading/noise/SDF functions that renderers and compute passes compose. Nothing in this folder is compiled on its own; the [Makefile](../../Makefile) lists it only as a dependency of the shader modules.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `SceneBindings.glsl` | Canonical set 0 layout: `UniformObject` UBO (binding 0), `Material` SSBO (5), `SkyUniform` (6), `WaterParams` (7), `WaterRenderUBO` (10) and the `BrushMap` include, plus `materialNamed()` / `waterParamsNamed()` decoders. |
| `Locations.glsl` | Attribute, varying and fragment-output location constants matching the C++ pipeline vertex layouts and attachment order. |
| `Textures.glsl` | Texture-array bindings for albedo, normal, height, roughness and AO. |
| `TextureMapping.glsl` | Per-vertex texture-coordinate technique: triplanar, X/Y/Z projection, angular and custom UV. |
| `BrushMap.glsl` | Per-brush image source table (binding 28) resolving a brush index to an Image, TextureMixer or Video layer. |
| `Common.glsl` | Small shared helpers such as `sampleHeight()` with per-material inversion flags. |
| `BlendModes.glsl` | Nineteen W3C-style blend modes used by the video layer composite; indices match `MaterialBlendMode` in `types/MaterialProperties.hpp`. |
| `DebugModes.glsl` | Debug view ids mirroring `vulkan/includes/debug/DebugModes.hpp`, shared by solid, water, sky, vegetation and octree paths. |
| `Hsv.glsl` | HSV to RGB and RGB to HSV conversion in the engine's H range [0, 360]. |
| `brush/` | CPU brush-stack SDF mirror used by the brush preview and paint/remove tests. |
| `noise/` | 3D/4D Perlin with fBm (`Perlin.glsl`) and the dependency-free 2D variant (`Perlin2D.glsl`). |
| `octree/` | Octree raymarch table, traversal, displacement field, land classification and bit-exact cell math. |
| `physics/` | Generic GPU particle physics and the flattened-octree world SDF query. |
| `sdf/` | Generic SDF primitive/operation/effect libraries, model transforms, material shading and smoke. |
| `sky/` | Atmosphere, volumetric clouds, stars, celestial sphere and the sky block accessor. |
| `weather/` | Dynamic ground snow: altitude/lapse temperature, organic coverage, slope gate, SDF height and normal correction. |
| `solid/` | Terrain tessellation stage bodies, surface shading, displacement and triplanar helpers. |
| `vegetation/` | Blade tufts, shared grass shading, impostor view/placement and the shared wind-field sampling contract. |
| `water/` | Gerstner wave train geometry and the shared ripple shading normal. |
| `wind/` | Wind particle and trail-ring record layout. |

## Notes

- Include order matters: `SceneBindings.glsl` must precede files that use `materials[]`; `Perlin.glsl` must precede `vegetation/WindField.glsl`; the tessellation stage bodies (`solid/SolidTesc.glsl`, `solid/SolidTese.glsl`) require the bindings and varyings to be declared first.
- Prefer the canonical structs in [`../ubo/`](../ubo/), [`../ssbo/`](../ssbo/) and [`../types/`](../types/) over local declarations; several helpers are shared bit-for-bit between passes.
- `DebugModes.glsl` and `Locations.glsl` are the GLSL halves of C++ headers in [`vulkan/includes/`](../../vulkan/includes/); keep both sides identical.
