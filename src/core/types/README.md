# `src/core/types/`

Plain-data structs and enums shared across the application: settings, brush
authoring records, material descriptions, texture sources and secondary-SDF
ids. They carry no Vulkan, renderer or widget dependency.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `Settings.hpp` (moved to `src/core/settings/Settings.hpp`) | Global runtime settings: shadow/reflection/refraction/GI gates, clouds, vegetation, `GrassMode` (`Bladed`, `None`, `Sdf`), `SdfVegetationSettings sdfVegetation` (`src/core/settings/SdfVegetationSettings.hpp`), ray-marching, SDF march cost, droplets, LoD/tessellation, debug flags, shared SDF/spline preprocessing parameters (the legacy global mapping-mode slot is reserved for bundle layout stability), camera planes, the UI theme, the wind sub-settings, the appended unified ray transport A/B controls (`rayTransportMode`, `rayTransportMediumSteps`, `rayTransportContributionEpsilon`) and the appended experimental Shared Virtual SDF Octree controls (`proceduralVirtualOctreeEnabled`, `proceduralVirtualSharedCache`, `proceduralVirtualMaxDepth`, `proceduralVirtualMaxNodes`, `proceduralVirtualMinCellSize`, `proceduralVirtualStrategy`, `proceduralVirtualStats`; all disabled by default). Field defaults are the Minimal tier (primary octree Solid/Water march only, trees on; `grassMode = Sdf` and `sdfVegetation.enabled/sdfLeaves = true` are the class defaults used by the default/Maximum profiles, while `applyBuiltinGraphicsPreset(Minimal)` selects `None` and disables `sdfVegetation`; default transport mode 12 = interval merging + contribution-aware performance preset; mode 0 = reference A). See [`../../settings/README.md`](../../settings/README.md). |
| `ProceduralSdfQuality.hpp`, `ProceduralSdfSettings.hpp` | Universal procedural SDF quality preset enum (`Performance`, `Balanced`, `HighQuality`, `UltraQuality`), display names, and the app-wide `ProceduralSdfSettings` detail/shading/octave/candidate/LOD/evaluation-budget block (appended to `Settings`). |
| `SurfaceMappingMode.hpp` | `SurfaceMappingMode` enum (`Triplanar = 0`, `SdfSurfaceFollowing = 1`, `SmoothedGeodesicSplines = 2`), name table/count, `surfaceMappingModeName()`, `surfaceMappingModeFromInt()`, `surfaceMappingModeFromName()` (env/CLI names) and `surfaceMappingModeBit()`. Each `MaterialProperties` carries its own selector. |
| `WaterSettings.hpp` | Per-layer water look: tint/absorption, refraction/IOR, depth fade, noise spectrum, reflection strength and SDF reflection/refraction gates. |
| `WindParticlesSettings.hpp`, `WindRaymarchSettings.hpp` | Presentation settings for the wind-trail particles (count, trail life, color ramp, width, spawn band) and the wind isosurface raymarcher (target speed, distance, steps, opacity). |
| `BrushEntry.hpp`, `BrushSdfTarget.hpp` | One editable SDF brush: primitive id (0..12, including prism sides/radius/half-depth), CSG mode, layer, transform, capsule/torus/tapered/prism shape parameters, effect, sweep, secondary-SDF, opacity/HSV and SVG options; the target is a self-contained SDF description for two-shape interpolation. Includes the controller translation helper. |
| `BrushImage.hpp`, `BrushMap.hpp`, `ImageType.hpp` | Which texture source a brush samples (base image, TextureMixer output or video slot) and the per-brush map uploaded to the GPU; `BrushMap` reserves `[kProceduralBrushMapOffset, kProceduralBrushMapOffset + base)` for the procedural generator's base-to-cache-layer mapping. |
| `BrushIndex.hpp` | Brush-index bit encoding shared by CPU and GLSL (`shaders/includes/BrushIndex.glsl`): MSB `kProceduralBrushBit = 0x80000000` marks a procedural lookup, the low bits are the base brush/material index; `isProceduralBrush()`, `brushBaseIndex()`, `makeProceduralBrush()`, `isValidBrush()`, plus `kBrushBaseMask`, `kProceduralBrushMapOffset = 4096` and `kProceduralExtraPoolLayers = 8`, plus the reserved Lab base `kLabBrushBase = 253`, `makeLabBrush()` and `isLabBrush()`. |
| `MaterialProperties.hpp`, `MaterialKind.hpp`, `MaterialBlendMode.hpp` | Per-material surface-mapping selection (`surfaceMappingMode`; organic/natural scene table defaults to SDF Surface-Following, other materials to Triplanar), mapping/tessellation, normal conventions, roughness/specular/reflection controls; whether a material samples textures, video, water or seasonal foliage; and the Photoshop-style blend modes used by the video composite. Includes `VideoBumpSettings` for the Albedo-derived video bump/carving pipeline. |
| `VideoBumpSettings.hpp`, `VideoBumpExtractionMode.hpp`, `VideoBumpTransform.hpp` | Video Widget parameters for the Albedo-derived height field (enable, extraction, transformation + parameters, contrast, offset, strength, signed world height scale, world-space spatial scale) and the two selectors uploaded to the packed Material SSBO. |
| `SecondarySdfOperation.hpp`, `SecondarySdfPattern.hpp` | How a GPU-only secondary SDF combines with the primary field (displace/union/intersection/subtraction), the pattern ids shared with `DisplacementField.glsl`, names and blend-target helpers (including the ridged-noise mask). |
| `GraphicsQuality.hpp`, `BootStage.hpp` | Maximum/Minimal quality preset selector (Minimal is the startup default) and the staged application bring-up sequence. |
| `TestTextConfig.hpp` | TestShape::Text inputs: UTF-8 character/glyph, font path, and actual glyph height/width (0 = natural aspect) plus full extrusion depth, all in metres. |

## Notes

- These are value types copied into commands and snapshots; the scene loader deliberately takes copies (for example `LoadOptions`) instead of reading live UI state.
- `Settings` is written as a raw struct into `.scene` bundles by `LocalScene::save`/`load`. Appended fields preserve the prefix: V6 appends `ProceduralSdfSettings`, followed by the unified ray transport fields, and older bundles read their shorter tail safely with default-initialized appended fields.
- `SecondarySdfPattern.hpp` ids and names must stay in sync with `shaders/includes/octree/DisplacementField.glsl`.
- `BrushIndex.hpp` mirrors `shaders/includes/BrushIndex.glsl`; the octree still stores one `int` per vertex, with the MSB marking procedural texture lookups while `BrushMap` maps base materials to generator cache layers.
- `VideoBumpExtractionMode` / `VideoBumpTransform` ids and names must stay in sync with the `BUMP_EXTRACT_*` / `BUMP_TRANSFORM_*` constants in `shaders/includes/VideoBump.glsl`; `VideoBumpSettings` defaults mirror the Video Widget sliders and the shader clamps.
- `MaterialProperties` reuses `TextureType` from `src/core/math/TextureType.hpp`; material mapping modes and the per-vertex painter enum intentionally share values.
