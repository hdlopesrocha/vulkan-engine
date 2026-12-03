# `shaders/includes/vegetation/`

Shared helpers for the bladed-grass and impostor pipeline. The vertex/fragment twins for color and depth include the same placement, view-selection and shading code so the LOD hand-off and the depth prepass stay consistent; the wind sampling contract is also consumed by the sky, SDF, water and wind renderers.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `WindField.glsl` | Shared wind-field sampling contract (set 0 binding 27): `windFbm3`, `windAmbient`, `tornadoVelocity`, `windSVF`. Declares the `WindFieldBlock`; requires `Perlin.glsl` first. Consumed by the vegetation vertex shader, sky/clouds, SDF smoke, octree water composition, post-process and the wind particle/isosurface passes. |
| `VegetationCommon.glsl` | Blade helpers: `tiltToNormal`, `vegetationHeightScale` and `densityFactorForDistance`; requires `perlin2d` and the `windParams` UBO before inclusion. |
| `NormalTilt.glsl` | Dependency-free shortest-arc tilt (`rotateY`, `grassTiltToNormal`) shared with the impostor fragment shaders, which cannot include `VegetationCommon.glsl`. |
| `BladeGrass.glsl` | Blade tuft constants (blades per tuft, triangle layout) and the canonical per-blade hash and root/tip palette. |
| `GrassShading.glsl` | `grassShade()`: unified ambient + Lambert + Blinn-Phong + cloud-shadow shading for blades and captured tufts. |
| `ImpostorViews.glsl` | `impostorBestLayerIndex()`: Fibonacci best-view selection shared by the color and depth vertex twins. |
| `ImpostorPlacement.glsl` | Shared quad placement core (center, right/up, offset, final position, UV crop) for the impostor color/depth vertex shaders. |

## Notes

- `VegetationCommon.glsl` includes `NormalTilt.glsl`; `WindField.glsl` requires `Perlin.glsl` and the `WindParamsUBO` block. Include order is documented at the top of each file.
- `ImpostorViews.glsl` and `ImpostorPlacement.glsl` carry bit-identical contracts: the same inputs must produce the same layer/position as the inline code they replaced.
- Blade constants must match `RendererUtils::kBladeCount` and `kBladeIndicesPerTuft` used by [`renderer/vegetation/`](../../renderer/vegetation/) and [`computation/indirect/IndirectRenderer.comp`](../../computation/indirect/IndirectRenderer.comp).
- The impostor atlas layout and capture are described in [`docs/foliage_variations.md`](../../../docs/foliage_variations.md) and `services/ImpostorService`.
