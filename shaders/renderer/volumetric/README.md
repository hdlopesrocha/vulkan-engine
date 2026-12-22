# `shaders/renderer/volumetric/`

Shadow-aware volumetric sunlight / crepuscular-ray fullscreen fragment stage.
It includes the shared octree raymarch prelude/field/root-schedule/shadow
libraries and the shared weather atmosphere/cloud/wind includes, so it uses the
same SDF shadow caster representation and cloud field as surface shading.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|---|---|---|
| `VolumetricSunlight.frag` | Fragment | Integrates Beer–Lambert extinction, Rayleigh/Mie dual-lobe Henyey–Greenstein phase, exponential/homogeneous/local fog density, SDF/cloud shadow visibility and separate crepuscular forward-lobe shafts from camera to opaque depth (or max distance on sky); applies per-frame step jitter, temporal reprojection/accumulation with depth disocclusion and debug views. Outputs location 0 `RGBA16F` (RGB in-scatter, A luminance transmittance; debug colour in debug modes) and location 1 `R32F` ray limit. |

## Bindings

- Set 0: scene layout (`UniformObject` binding 0, `SkyUniform` binding 6,
  materials/textures/wind field via `RaymarchPrelude.glsl`, `Atmosphere.glsl`
  and `Clouds.glsl`).
- Set 1: brush params (prelude requirement).
- Set 2: octree node/root/compressed/dynamic-SDF tables (`RaymarchTable.glsl`,
  `RaymarchDynamicSdf.glsl`).
- Set 3: 0 scene depth sampler, 1 previous history colour sampler, 2 previous
  history depth sampler, 3/4 visibility dummy SSBOs, 5
  `VolumetricSunlightUniform` UBO.
- Push constants: 72-byte octree base block (`pc.viewport` carries the scaled
  volumetric target extent; visibility flags are zero in this pass).

Compiled with `-DOCTREE_NO_LEGACY_PROCEDURAL=1` like the trace/shade modules;
CPU owner: [`src/render/passes/volumetric/`](../../../src/render/passes/volumetric/README.md).

## Exposure and shadow LOD calibration

- The composite writes linear HDR straight to the un-tonemapped sRGB swapchain,
  so the shader scales the scene sun radiance by a 0.5 display reference
  calibrated against the analytic atmosphere defaults and applies a smooth rational soft cap to
  the forward Mie/HG source term relative to local sky radiance (a tighter cap
  on sky rays, a higher cap on finite scene rays). Ordinary haze stays linear;
  sharp solar peaks saturate gracefully instead of clipping the frame white
  while shadowed-versus-lit shaft contrast remains visible.
- When `shadowCellSize == 0`, the distance-scaled shadow LOD cell is snapped
  down to an octree power-of-two cell size so the inherited-LOD contract in
  `RaymarchShadow.glsl` matches stored cells.
