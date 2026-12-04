# `shaders/includes/solid/`

Terrain rendering helpers for the solid pipeline. The tessellation stage bodies, displacement, triplanar sampling and the surface shading body live here so the raster terrain shaders and the octree raymarch shading path share one implementation.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `SolidTesc.glsl` | Tessellation control body included by `SolidRenderer.tesc`: computes per-edge/per-inside tessellation levels from distance and material tess settings. Defines `main()`. |
| `SolidTese.glsl` | Tessellation evaluation body included by `SolidRenderer.tese`: interpolates, applies material displacement and emits world position/normal/UV. Defines `main()`. |
| `SolidSurface.glsl` | Raster-parity terrain shading: material arrays, triplanar/projection sampling, dynamic snow, direct light, SDF/cloud shadows and debug views. Also included by `RaymarchShadeBody.glsl` for the raymarched terrain. |
| `Displacement.glsl` | `applyDisplacement()` and `materialDisplacementLod()`: height-map displacement with per-material mapping, inversion and tessellation height scale. |
| `Triplanar.glsl` | Triplanar UVs, albedo mixing, normal blending and dominant-axis roughness/AO sampling. |
| `TangentBasis.glsl` | `applyNormalConvention()`: applies the per-material `flipNormalY` and `swapNormalXZ` normal-map conventions before lighting. |

## Notes

- Consumers: [`renderer/solid/`](../../renderer/solid/) (`SolidRenderer.vert/.tesc/.tese`), [`includes/octree/RaymarchShadeBody.glsl`](../octree/RaymarchShadeBody.glsl), and the brush preview which mirrors the same shading for a single material.
- `SolidTesc.glsl` and `SolidTese.glsl` assume the entry shader already declared `SceneBindings.glsl`, `Locations.glsl`, textures and materials; they supply only the stage body and its `main()`.
- `SolidSurface.glsl` writes the global `outColor` and expects the caller's varyings, `ubo`, textures, shadow and triplanar helpers to be in scope; the header lists the exact requirements. Dynamic snow is included from `../weather/Snow.glsl`; the raymarch supplies `fragSnowCoverage`, the raster path computes it from the geometry normal. The snow albedo/normal/roughness/AO sample the authored Snow_001 material (layer 9) with triplanar mapping, and a smoothstep coverage keeps thin snow from reading as a transparent white wash.
- CPU mirrors: material layout in [`../../ssbo/Material.glsl`](../../ssbo/Material.glsl) / `vulkan/ssbo/Material.hpp`; mapping modes in `math/TextureType.hpp`.
