# `shaders/renderer/foliage/`

Leaf-card stages for `FoliageRenderer`. `Foliage.vert` expands a unit quad
around each world-space card and applies wind; `Foliage.frag` samples the
colour/normal/params atlas layers, discards cutout texels and shades a
two-sided leaf.

**API reference:** [API.md](API.md)

## Files

| File | Stage | Purpose |
|---|---|---|
| `Foliage.vert` | Vertex | Expands `[-0.5, 0.5]` quad by `centerSize`, rebuilds the card frame from the instance axes, applies height-based sway + flutter, culls past `cullDistance`, applies the per-card rank LOD by projected height, emits tangent basis and atlas cell. |
| `Foliage.frag` | Fragment | Samples the three array atlases, alpha-cutouts, tangent-space normal mapping, sun + hemisphere ambient + weak back-light/specular, applies the shared weather foliage tint. |

## Bindings

- Set 0, binding 0: `SolidParamsBlock { UniformObject ubo; }` (view-projection, camera, light, seasonal tint).
- Set 1, binding 0: `sampler2DArray colorAtlas` (sRGB).
- Set 1, binding 1: `sampler2DArray normalAtlas` (linear).
- Set 1, binding 2: `sampler2DArray paramsAtlas` (linear; R=AO, G=roughness, B=opacity).
- Push constants (48 B, vertex+fragment): `wind`, `flutter`, `render`; the block lives in [`../../includes/foliage/FoliageParams.glsl`](../../includes/foliage/FoliageParams.glsl).

## Notes

- The renderer uploads the six populated atlas cells as array layers, so the
  low three bits of `axisZCell.w` are both atlas cell and array layer. This is
  the mip-safety mechanism: clamp-to-edge is per layer and mips cannot bleed
  between leaves. The bits above them carry the per-cluster card rank used by
  the vertex LOD; `Foliage.vert` has the extraction helpers.
- Card UV is inset by 1.5 texels; the cell border is transparent padding.
- The alpha cutoff is interpolated down from the authored value to `0.02` at
  high mip LOD (`smoothstep(5, 9, lod)`), so transparent mip averaging cannot
  make distant cards vanish completely.
- Two-sided: cull is disabled and the fragment mirrors the normal/bitangent on
  `gl_FrontFacing == false`.
- Branch sway moves the card around its anchor; the SDF branch geometry does
  not deform. See [`../../../vulkan/renderer/foliage/README.md`](../../../vulkan/renderer/foliage/README.md).
- Shared helpers: [`../../includes/foliage/`](../../includes/foliage/README.md).
