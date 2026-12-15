# `shaders/includes/`

Shared GLSL include library used by both entry-point families. Files here declare descriptor bindings, decode packed buffers into named views and provide the shading/noise/SDF functions that renderers and compute passes compose. Nothing in this folder is compiled on its own; the [Makefile](../../Makefile) lists it only as a dependency of the shader modules.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `SceneBindings.glsl` | Canonical set 0 layout: `UniformObject` UBO (binding 0), `Material` SSBO (5), `SkyUniform` (6), `WaterParams` (7), `WaterRenderUBO` (10) and the `BrushMap` include, plus the `materialNamed()` decoder (`waterParamsNamed()` now lives in `types/WaterParamsNamed.glsl`). |
| `Locations.glsl` | Attribute, varying and fragment-output location constants matching the C++ pipeline vertex layouts and attachment order. |
| `Textures.glsl` | Texture-array bindings for albedo, normal, height, roughness and AO. |
| `TextureMapping.glsl` | Per-vertex texture-coordinate technique: triplanar, X/Y/Z projection, angular (legacy and explicit-tiling) and custom UV. |
| `VideoBump.glsl` | Albedo-derived video bump/carving height field shared by the video fragment shaders: the pre-clamped `VideoBumpParams` block (decoded once per draw), extraction/transformation/contrast, world-space dominant-axis projection and the single-Albedo-fetch march sample. The caller declares its own `videoArray` sampler at the shader's set/binding before including the file. |
| `BrushMap.glsl` | Per-brush image source table (binding 28) resolving a brush index to an Image, TextureMixer or Video layer. |
| `Common.glsl` | Small shared helpers such as `sampleHeight()` with per-material inversion flags. |
| `BlendModes.glsl` | Nineteen W3C-style blend modes used by the video layer composite; indices match `MaterialBlendMode` in `types/MaterialProperties.hpp`. |
| `DebugModes.glsl` | Debug view ids mirroring `vulkan/includes/debug/DebugMode.hpp`, shared by solid, water, sky, vegetation and octree paths (including the hierarchical material-mixing views 65–69 and the material-driven vegetation views 70–75). |
| `lighting/SceneLighting.glsl` | Scene-light helpers shared by the solid/raymarch shading: `sceneLightAttenuation()` for the `(kc, kl, kq)` point-light falloff. The light arrays themselves are in `UniformObject`. |
| `Hsv.glsl` | HSV to RGB and RGB to HSV conversion in the engine's H range [0, 360]. |
| `brush/` | CPU brush-stack SDF mirror used by the brush preview and paint/remove tests. |
| `foliage/` | Leaf-atlas grid/UV helpers, card wind functions and the shared foliage push-constant block. |
| `noise/` | 3D/4D Perlin with fBm (`Perlin.glsl`), the dependency-free 2D variant (`Perlin2D.glsl`) and the precomputed material-mixing mask (`MixNoise.glsl`, set 0 binding 14). |
| `octree/` | Octree raymarch table, traversal, displacement field, land classification and bit-exact cell math. |
| `physics/` | Generic GPU particle physics and the flattened-octree world SDF query. |
| `sdf/` | Generic SDF primitive/operation/effect libraries, model transforms, material shading and smoke. |
| `weather/` | Weather and environment library: atmosphere/fog, volumetric clouds, stars, celestial sphere and sky block accessor, shared wind field (binding 27), Gerstner water surface and dynamic ground snow. |
| `solid/` | Terrain tessellation stage bodies, hierarchical material mixing (core evaluation + per-corner sampling), surface shading, displacement and triplanar helpers. |
| `vegetation/` | Blade tufts, shared grass shading and impostor view/placement. |
| `wind/` | Wind particle and trail-ring record layout. |

## Notes

- Include order matters: `SceneBindings.glsl` must precede files that use `materials[]`; `Perlin.glsl` must precede `weather/WindField.glsl`; the tessellation stage bodies (`solid/SolidTesc.glsl`, `solid/SolidTese.glsl`) require the bindings and varyings to be declared first.
- Prefer the canonical structs in [`../ubo/`](../ubo/), [`../ssbo/`](../ssbo/) and [`../types/`](../types/) over local declarations; several helpers are shared bit-for-bit between passes.
- The hierarchical material-mixing records (set 0 bindings 14–17) are declared by [`solid/MaterialMixCore.glsl`](solid/MaterialMixCore.glsl) and [`noise/MixNoise.glsl`](noise/MixNoise.glsl). The octree still stores one `int` brush index per vertex; binding 17 resolves it to a direct material, a Material Group or a Terrain Group Mixer. Both mixing levels sample the precomputed noise array — no shading shader evaluates procedural Perlin for mixing, and no combined texture is generated. Design note: [`docs/material_mixing.md`](../../docs/material_mixing.md).
- `DebugModes.glsl` and `Locations.glsl` are the GLSL halves of C++ headers in [`vulkan/includes/`](../../vulkan/includes/); keep both sides identical.
