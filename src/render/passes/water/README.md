# `src/render/passes/water/`

Water parameters and droplet rendering. Water surfaces are shaded by the octree SDF raymarch, so there is no water geometry pass; `WaterRenderer` is the small service that owns the per-layer `WaterParams` SSBO contents. `DropletRenderer` draws the simulated droplets as camera-facing billboards whose SDF spheres are ray-marched in the fragment stage.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `WaterRenderer.hpp`, `.cpp` | Per-layer `WaterParams` uploads, music-reactive audio update and a zeroed 1x1 dummy view for the composite's unused water inputs. |
| `DropletRenderer.hpp`, `.cpp` | Instanced billboard pass inside the solid scope: droplet state SSBO at set 1 binding 0, sky/environment at binding 1, ray-marched refraction/reflection, depth test on and depth write off. |

## Notes

- Water hits write the solid color/depth targets; the post-process water inputs therefore point at the dummy view and the water blur path can be disabled.
- Droplets are simulations independent of the render pass; the draw returns false and records nothing when the state buffer or sky view is unavailable.
- Shaders: `../../../shaders/renderer/water/DropletRenderer.vert` and `.frag`.
- Simulation, collision reuse and tuning are documented in `../../../docs/specs/water_droplets.md`.

## Water rendering overhaul (2026)

The water path now consumes environment profiles (14 presets + 23 sub-profile
characteristics in `src/world/weather/WaterProfiles.*`), a 4-band analytic
spectral Gerstner field with cross-swell/wave groups/phase variation,
depth-driven shoreline shoaling/refraction/breaking/run-up/backwash, distinct
whitecap/breaking/shore/turbulence/rain-splash foam, depth/turbidity optics
with caustics/glitter/roughness helpers, flow environments (river, rapids,
waterfall sheet flow, estuary/lagoon blending), shared wind/rain coupling and
profile-aware reflection/refraction quality. Wave LOD reuses the former dead
tessellation fields as SDF-path detail LOD. `WaterWidget` exposes Environment
Profile + Sub-Profile selectors and organized Environment/Waves/Shoreline/
Surface Detail/Foam/Optical/Flow/Weather Response/Quality sections. Exact
integration hook snippets for `RaymarchShadeBody.glsl`/`RaymarchHitAccept.glsl`
(displaced-surface re-intersection, measured-depth surface update, caustic bed
column, roughness reflection ray + budget, glitter specular, per-water-layer
brush index, optionally accepting steep waterfall faces) are documented in
`shaders/includes/octree/API.md` and `docs/water_rendering_overhaul.tex`.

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
former shared `WaterRenderUBO` descriptor binding 10 was removed because no
shader read it. The droplets above are an independent particle effect drawn
over this surface.

Rain-driven ripples and lightning specular/reflection on existing water layers are implemented in `shaders/includes/octree/RaymarchShadeBody.glsl` and `RaymarchWaterReflection.glsl` using `waterLayerRainRipple()` / `lightningWaterSpecular()` / `lightningSkyRadiance()` from `shaders/includes/weather/SurfaceWater.glsl` and `Lightning.glsl`.
