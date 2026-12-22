# `src/render/passes/water/`

Water parameters and droplet rendering. Water surfaces are shaded by the octree SDF raymarch, so there is no water geometry pass; `WaterRenderer` is the small service that owns the per-layer `WaterParams` SSBO contents and the `WaterRenderUBO`. `DropletRenderer` draws the simulated droplets as camera-facing billboards whose SDF spheres are ray-marched in the fragment stage.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `WaterRenderer.hpp`, `.cpp` | Per-layer `WaterParams` uploads, music-reactive audio update, `WaterRenderUBO` ownership and a zeroed 1x1 dummy view for the composite's unused water inputs. |
| `DropletRenderer.hpp`, `.cpp` | Instanced billboard pass inside the solid scope: droplet state SSBO at set 1 binding 0, sky/environment at binding 1, ray-marched refraction/reflection, depth test on and depth write off. |

## Notes

- Water hits write the solid color/depth targets; the post-process water inputs therefore point at the dummy view and the water blur path can be disabled.
- Droplets are simulations independent of the render pass; the draw returns false and records nothing when the state buffer or sky view is unavailable.
- Shaders: `../../../shaders/renderer/water/DropletRenderer.vert` and `.frag`.
- Simulation, collision reuse and tuning are documented in `../../../docs/specs/water_droplets.md`.

## Water shading in the raymarch

Water is a terrain layer in the octree pass, not a separate geometry pass, so
its shading runs in `RaymarchShadeBody.glsl` next to the solid branch:

- **Surface** — the wind-driven Gerstner swell supplies the slope and the
  per-pixel FBM ripple perturbs the normal; both move the reflection and
  refraction ray origins.
- **Refraction** — the Snell-bent ray continues through the water and marches
  the same octree to the solid lake bed. The bed is shaded with the solid path
  and attenuated by Beer-Lambert absorption plus the layer tint.
- **Reflection** — a mirror ray from the displaced surface marches the solid
  roots; a miss falls back to the procedural sky and clouds.
- **Composition** — the reflection/refraction lobes use the raster surface's
  Schlick Fresnel and reflection-strength mix. Per-layer gates
  (`enableReflection`, `enableRefraction`, `reflectionSkipWeight`) remove the
  secondary march entirely when disabled.
- **Lighting** — the SDF sun shadow darkens the water surface; the refracted
  bed carries its own shadow.

Per-layer parameters live in the `WaterParams` SSBO (set 0 binding 7); the
shared `WaterRenderUBO` (binding 10) carries time and the global lobe gates.
The droplets above are an independent particle effect drawn over this surface.

Rain-driven ripples and lightning specular/reflection on existing water layers are implemented in `shaders/includes/octree/RaymarchShadeBody.glsl` and `RaymarchWaterReflection.glsl` using `waterLayerRainRipple()` / `lightningWaterSpecular()` / `lightningSkyRadiance()` from `shaders/includes/weather/SurfaceWater.glsl` and `Lightning.glsl`.
