# `shaders/includes/solid/`

Terrain rendering helpers for the solid pipeline. The tessellation stage bodies, displacement, triplanar sampling, hierarchical material mixing and the surface shading body live here so the raster terrain shaders and the octree raymarch shading path share one implementation.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `SolidTesc.glsl` | Tessellation control body included by `SolidRenderer.tesc`: computes per-edge/per-inside tessellation levels from distance and material tess settings, preserving full (possibly MSB-set procedural) brush indices in the patch varyings and using `brushBaseIndex()` for material-table lookups. Defines `main()`. |
| `SolidTese.glsl` | Tessellation evaluation body included by `SolidRenderer.tese`: interpolates, applies material displacement and emits world position/normal/UV; preserves the brush-index MSB in varyings and uses the base index for material settings. Defines `main()`. |
| `SolidSurface.glsl` | Raster-parity terrain shading: per-corner hierarchical material evaluation, per-material mapping, dynamic snow, direct light, SDF/cloud shadows and debug views. Also included by `RaymarchShadeBody.glsl` for the raymarched terrain. |
| `MaterialMixCore.glsl` | Hierarchical material mixing core: the GPU record structs, the four mixing SSBO bindings (15–18), `mixEvaluateBrush()` (level 2 → level 1, or explicit texture mix), `mixVegetationDensity()` and the debug/consumer helpers. Masks MSB with `brushBaseIndex()` for table lookups, propagates the procedural MSB through direct/group/terrain mixes and accepts per-entry MSB in explicit Texture Mixer entries. Shares one implementation with the retained vegetation placement compute shader. |
| `MaterialMixSample.glsl` | `CornerMix` + `evaluateCornerMix()`: resolves a brush once per patch corner, blends albedo over all contributions, samples normals only for meaningful shares, takes roughness/AO from the dominant contribution and gathers the debug/vegetation bookkeeping; samples textures through `brushLayer()` and material records through `brushBaseIndex()`. |
| `Displacement.glsl` | `applyDisplacement()` and `materialDisplacementLod()`: height-map displacement with per-material mapping, inversion and tessellation height scale. |
| `Triplanar.glsl` | Triplanar UVs, albedo mixing, normal blending and dominant-axis roughness/AO sampling. |
| `TangentBasis.glsl` | `applyNormalConvention()`: applies the per-material `flipNormalY` and `swapNormalXZ` normal-map conventions before lighting. |

## Notes

- Consumers: [`renderer/solid/`](../../renderer/solid/) (`SolidRenderer.vert/.tesc/.tese`), [`includes/octree/RaymarchShadeBody.glsl`](../octree/RaymarchShadeBody.glsl), the brush preview which mirrors the same shading for a single material, [`renderer/vegetation/VegetationRenderer.frag`](../../renderer/vegetation/VegetationRenderer.frag) (group tint) and [`computation/vegetation/VegetationPlacement.comp`](../../computation/vegetation/VegetationPlacement.comp) (retained GPU placement).
- `SolidTesc.glsl` and `SolidTese.glsl` assume the entry shader already declared `SceneBindings.glsl`, `Locations.glsl`, textures and materials; they supply only the stage body and its `main()`.
- `SolidSurface.glsl` writes the global `outColor` and expects the caller's varyings, `ubo`, textures, shadow and triplanar helpers to be in scope; the header lists the exact requirements. Dynamic snow is included from `../weather/Snow.glsl`; both raster and raymarch evaluate its coverage in `shadeSolidSurface()` from the analytic shading normal, which is stable across octree cells; the screen-space derivative normal jitters on the snow shell and speckled the partial-snow edge. The opacity ramp spans the full coverage range and is derivative-anti-aliased. The snow albedo/normal/roughness/AO sample the authored Snow_001 material (layer 9) with a fixed world-space triplanar scale, independent of the per-cell terrain `fragUV`; a smoothstep coverage keeps thin snow from reading as a transparent white wash.
- Mixing is evaluation-time only: the octree still stores one `int` brush index per vertex, its MSB marks the procedural counterpart (`BrushIndex.glsl`), and no combined texture is generated. Material properties/records use `brushBaseIndex()`, texture fetches use `brushLayer()` (which resolves the MSB through `BrushMap` to a generator cache layer), and `mixEvaluateBrush()` propagates the MSB through direct/group/terrain mixes and into explicit Texture Mixer entries without one; entries may also set the MSB independently for loaded/procedural blends. Both levels sample the precomputed noise array from [`../noise/MixNoise.glsl`](../noise/MixNoise.glsl); the shading shaders contain no procedural Perlin for mixing.
- `evaluateCornerMix()` runs at most three times per fragment: identical (brush, mapping mode) corners and zero-weight corners reuse an already-evaluated corner, so uniform patches pay one evaluation and real seams at most three.
- Design note: [`docs/material_mixing.md`](../../../docs/material_mixing.md).
- CPU mirrors: material layout in [`../../ssbo/Material.glsl`](../../ssbo/Material.glsl) / `vulkan/ssbo/Material.hpp`; mixing records in `vulkan/ssbo/{MaterialGroupGpu,GroupMixerGpu,MaterialVariationGpu,TerrainMixerGpu,TerrainGroupEntryGpu,MaterialMixRefGpu,TextureMixerGpu}.hpp`; brush-index helpers in `types/BrushIndex.hpp`; mapping modes in `math/TextureType.hpp`.
