# `shaders/renderer/sky/`

Draws the procedural sky: an on-screen gradient with sun flare, clouds and celestial sphere, a debug grid mode, and an equirectangular environment-map variant used as the reflection probe.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `SkyRendererFullscreen.vert` | Vertex | Three-vertex fullscreen triangle that reconstructs a world-space position (and an up normal) from the inverse view-projection; the fragment uses only the view direction. |
| `SkyRenderer.frag` | Fragment | Atmosphere gradient from the sky UBO, sun warmth and flare, cloud ray-cast shading, stars/moon from the celestial-sphere include, IFS aurora curtains, and debug modes. |
| `SkyRendererGrid.frag` | Fragment | Debug direction grid drawn instead of the shaded sky when `SkySettings::Mode::Grid` is selected. |
| `SkyRendererEquirect.frag` | Fragment | Renders the same procedural sky, aurora and celestial sphere into an equirectangular 2D target (longitude/latitude mapping); push constant carries the target resolution. |

## Notes

- `SkyRenderer.frag` and `SkyRendererGrid.frag` use `SkyRendererFullscreen.vert`; `SkyRendererEquirect.frag` uses the shared [`../Fullscreen.vert`](../Fullscreen.vert).
- The sun disc/glow colour is `ubo.lightColor` (weather/season sun colour × intensity), and cloud radiance is scaled by `sky.cloudTint`; see [`docs/weather.md`](../../../docs/weather.md).
- Shared sky code: [`SkyView.glsl`](../../includes/weather/SkyView.glsl), [`Clouds.glsl`](../../includes/weather/Clouds.glsl), [`CelestialSphere.glsl`](../../includes/weather/CelestialSphere.glsl), [`Aurora.glsl`](../../includes/weather/Aurora.glsl) and [`noise/Perlin.glsl`](../../includes/noise/Perlin.glsl).
- The aurora is added to the sky background in both variants (between the stars and the moon) and before the cloud march, so clouds occlude it and the reflection probe matches the visible sky; it is night-only and returns zero when disabled. See [`../../includes/weather/README.md`](../../includes/weather/README.md#aurora).
- Water, post-process and scene-view shaders sample the equirect target with the inverse of the forward mapping used here; height fog and atmosphere are composed later by the terrain shading and the post-process pass.
- CPU owner: [`SkyRenderer`](../../../vulkan/renderer/sky/SkyRenderer.hpp); background stars and moon: [`docs/celestial-sky.md`](../../../docs/celestial-sky.md).
