# `shaders/includes/`

Shared GLSL include library used by both entry-point families. Files here declare descriptor bindings, decode packed buffers into named views and provide the shading/noise/SDF functions that renderers and compute passes compose. Nothing in this folder is compiled on its own; the [Makefile](../../Makefile) lists it only as a dependency of the shader modules.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `SceneBindings.glsl` | Canonical set 0 layout: `UniformObject` UBO (binding 0), `Material` SSBO (5), `SkyUniform` (6), `WaterParams` (7), `WaterRenderUBO` (10) and the `BrushMap` include, plus the `materialNamed()` decoder (`waterParamsNamed()` now lives in `types/WaterParamsNamed.glsl`). |
| `Locations.glsl` | Attribute, varying and fragment-output location constants matching the C++ pipeline vertex layouts and attachment order. |
| `Textures.glsl` | Texture-array bindings for albedo, normal, height, roughness and AO. |
| `RayVisibility.glsl` | Per-pixel ray visibility map (set 3 binding 3, 8 B/px) and optional statistics buffer (binding 4, 80 uint words: per-class counters 0..63, globals 64..67, active unified-transport counters 68..70 with 71..72 reserved): depth/opacity/state words, independent per-class resolved mask, atomic opacity accumulation and the mandatory pre-march `rvmTestRay()` predicate (weight cutoff shared with `octree/RayTransport.glsl`). Included by `octree/RaymarchPrelude.glsl`. |
| `TextureMapping.glsl` | Per-vertex texture-coordinate technique: triplanar, X/Y/Z projection, angular (legacy and explicit-tiling) and custom UV. Exposes `mappingHeightUV()`, angular pole-cap weight/derivative bounds (`textureMappingAngularDerivatives`) and the angular branch-cut clamp helper; per-material surface mapping is resolved through `SurfaceMapping.glsl` helpers by material-aware callers. |
| `SurfaceMapping.glsl` | Per-material surface texture mapping evaluator: set 0 bindings 42/43/44 (data, spatial grid, optional stats), per-material selector resolution (`Material::normalParams.w`), SDF union sampler, Implicit-UVs log-map/parallel-transport seed blending, geodesic-spline inverse/blending (combined seed+chart table with `mappingChartMeta.x` header offset), mode-mask-prepared per-hit cache, debug curvature estimate and raw point evaluator for displacement. Compiles to a small stub when `SURFACE_MAPPING_DISABLED` is defined (traversal/telemetry passes). |
| `VideoBump.glsl` | Albedo-derived video bump/carving height field shared by the video fragment shaders: the pre-clamped `VideoBumpParams` block (decoded once per draw), extraction/transformation/contrast, world-space dominant-axis projection and the single-Albedo-fetch march sample. The caller declares its own `videoArray` sampler at the shader's set/binding before including the file. |
| `BrushIndex.glsl` | Brush-index bit encoding mirror of `src/core/types/BrushIndex.hpp`: `BRUSH_PROCEDURAL_BIT` (MSB `0x80000000`), `BRUSH_BASE_MASK`, `BRUSH_MAP_PROCEDURAL_OFFSET` (4096) and `brushIsProcedural()` / `brushBaseIndex()` / `brushMakeProcedural()` / `brushIsValid()` helpers. |
| `BrushMap.glsl` | Per-brush image source table (binding 28) resolving a brush index to an Image, TextureMixer or Video layer; MSB-set procedural brushes resolve through `brushMap[BRUSH_MAP_PROCEDURAL_OFFSET + base]` with loaded-source fallback. |
| `Common.glsl` | Small shared helpers such as `sampleHeight()` with per-material inversion flags. |
| `BlendModes.glsl` | Nineteen W3C-style blend modes used by the video layer composite; indices match `MaterialBlendMode` in `src/core/types/MaterialProperties.hpp`. |
| `DebugModes.glsl` | Debug view ids mirroring `src/render/gpu/includes/debug/DebugMode.hpp`, shared by solid, water, sky, vegetation and octree paths (including the hierarchical material-mixing views 65–69 and the material-driven vegetation views 70–75). |
| `lighting/SceneLighting.glsl` | Scene-light helpers shared by the solid/raymarch shading: `sceneLightAttenuation()` for the `(kc, kl, kq)` point-light falloff. The light arrays themselves are in `UniformObject`. |
| `Hsv.glsl` | HSV to RGB and RGB to HSV conversion in the engine's H range [0, 360]. |
| `brush/` | CPU brush-stack SDF mirror used by the brush preview and paint/remove tests. |
| `foliage/` | Leaf-atlas grid/UV helpers, card wind functions and the shared foliage push-constant block. |
| `noise/` | 3D/4D Perlin with fBm (`Perlin.glsl`), the dependency-free 2D variant (`Perlin2D.glsl`), tileable periodic FBM/Voronoi (`ProceduralNoise.glsl`) and the precomputed material-mixing mask (`MixNoise.glsl`, set 0 binding 14). |
| `procedural/` | Shared true-3D procedural material evaluator (`ProceduralMaterial3D.glsl`, 13 families/subtypes as four-component 3D SDF compositions), data-driven GPU SDF graph interpreter (`ProceduralSdfGraph.glsl`, 57 reusable nodes for the 113 studio definitions), scene bridge (`ProceduralMaterialScene.glsl`), generator slice adapter (`ProceduralTextureFields.glsl`) and seamless 3D SDF/noise library (`ProceduralSdf.glsl`). Ray marching evaluates the 3D field for displacement/normals; shading evaluates the same field for world-space albedo/roughness/AO. |
| `octree/` | Octree raymarch table, traversal, displacement field, land classification and bit-exact cell math. |
| `physics/` | Generic GPU particle physics and the flattened-octree world SDF query. |
| `src/geometry/sdf/` | Generic SDF primitive/operation/effect libraries, model transforms, material shading and smoke. |
| `src/world/weather/` | Weather and environment library: atmosphere/fog (including lunar single-scatter), `MoonAtmosphere.glsl` airmass/transmittance/haze/analytic halo, volumetric clouds with Moonlight, stars, celestial sphere (physical vs apparent Moon, real maps, boundary debug) and sky block accessor, shared wind field (binding 27), Gerstner water surface, SDF water foam/contact/volumetric `WaterFoam.glsl` and dynamic ground snow (including shading-only `snowWetness()`). |
| `solid/` | Hierarchical material mixing (core evaluation + per-corner sampling), surface shading and triplanar helpers. |
| `src/world/vegetation/` | Blade tufts, shared grass shading, deterministic world-space vegetation clump field (`VegetationClump.glsl`, mirrored by `src/world/vegetation/VegetationClump.hpp`), view-dependent leaf/grass transmission and impostor view/placement. |
| `wind/` | Wind particle and trail-ring record layout. |

## Notes

- Include order matters: `SceneBindings.glsl` must precede files that use `materials[]`; `Perlin.glsl` must precede `weather/WindField.glsl`.
- Prefer the canonical structs in [`../ubo/`](../ubo/), [`../ssbo/`](../ssbo/) and [`../types/`](../types/) over local declarations; several helpers are shared bit-for-bit between passes.
- The hierarchical material-mixing records (set 0 bindings 14–18) are declared by [`solid/MaterialMixCore.glsl`](solid/MaterialMixCore.glsl) and [`noise/MixNoise.glsl`](noise/MixNoise.glsl). The octree still stores one `int` brush index per vertex; its low 31 bits select the direct material, Material Group, Terrain Group Mixer or explicit Texture Mixer through binding 17, while the MSB (see [`BrushIndex.glsl`](BrushIndex.glsl) / `src/core/types/BrushIndex.hpp`) marks the procedural counterpart. `MaterialMixCore.glsl` propagates the MSB through direct/group/terrain mixes and into explicit Texture Mixer entries that did not set it themselves, and explicit entries may carry per-entry MSB flags. Material-table lookups use `brushBaseIndex()` while texture sampling uses `brushLayer()`, which resolves MSB-set brushes to the generator's cache layer through [`BrushMap.glsl`](BrushMap.glsl). Both mixing levels sample the precomputed noise array — no shading shader evaluates procedural Perlin for mixing, and no combined texture is generated. Design note: [`docs/specs/material_mixing.md`](../../docs/specs/material_mixing.md).
- `DebugModes.glsl` and `Locations.glsl` are the GLSL halves of C++ headers in [`src/render/gpu/includes/`](../../vulkan/includes/); keep both sides identical.
- Procedural material shader helpers live in [`procedural/`](procedural/) and [`noise/ProceduralNoise.glsl`](noise/ProceduralNoise.glsl); `ProceduralMaterial3D.glsl` is binding-free, `ProceduralMaterialScene.glsl` reads the scene profile table through `SceneBindings.glsl` (binding 45), and the generator adapter uses its own binding 0 record. They never depend on the video texture system.
