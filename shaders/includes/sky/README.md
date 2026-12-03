# `shaders/includes/sky/`

Shared sky and atmosphere model. The same analytic functions drive the on-screen sky, the equirectangular reflection probe, the post-process composite and the fog/scattering applied by terrain, vegetation and water, so the horizon always agrees between geometry, sky and reflections.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `SkyView.glsl` | Pulls the canonical `SkyUniform` type for stages that read the sky block (set 0 binding 6). Include `SceneBindings.glsl` (and the matching `shaders/ubo/` block) first. |
| `Atmosphere.glsl` | Exponential height fog, aerial perspective, Rayleigh/Mie in-scatter, sun transmittance and the `applyAtmosphere()` entry used by the composite and shading paths. |
| `Clouds.glsl` | Three-tier SDF volumetric clouds (low stratus/cumulus, mid altocumulus, high cirrus): tier parameters, puff SDF, slab density, cheap shadow field and the `cloudShadowAt()` query used by grass and terrain. The final cloud radiance is multiplied by `sky.cloudTint` (weather/season cloud colour). |
| `Stars.glsl` | Direction-space star field (`starField`), so stars stay pinned to the celestial sphere while the camera moves. |
| `CelestialSphere.glsl` | Real Milky Way panorama plus a physically lit moon: galactic-to-world rotation, airmass and transmittance helpers shared by both sky passes, and the real lunar albedo/normal/packed-surface maps (bindings 30/31/32) with a procedural fallback. |

## Notes

- Consumers: [`renderer/sky/SkyRenderer.frag`](../../renderer/sky/SkyRenderer.frag), [`renderer/sky/SkyRendererEquirect.frag`](../../renderer/sky/SkyRendererEquirect.frag), [`renderer/post/PostProcessRenderer.frag`](../../renderer/post/PostProcessRenderer.frag) and the solid/vegetation/octree shading paths.
- `Stars.glsl` and `CelestialSphere.glsl` exist so the sky dome and the reflection probe place a star at the same direction; do not hash screen-space positions for celestial features.
- All sky parameters arrive in the shared `SkyUniform` block; the type is declared in [`../../ubo/SkyUniform.glsl`](../../ubo/SkyUniform.glsl) and mirrored by `vulkan/ubo/SkyUniform.hpp`.
- Model and parameter details: [`docs/atmosphere.tex`](../../../docs/atmosphere.tex) and [`docs/celestial-sky.md`](../../../docs/celestial-sky.md).
