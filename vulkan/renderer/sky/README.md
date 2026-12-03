# `vulkan/renderer/sky/`

Sky, cloud and atmosphere pass. `SkyRenderer` draws a procedural sky with volumetric clouds, an atmosphere block and a celestial sphere (star photograph and moon) as a fullscreen pass; a grid debug view and an equirectangular photo variant share the same pipeline setup. The sky is rendered to its own per-frame color target so the composite and the solid pass can sample it; `SkySphere` in `../../resources/` packs the shared uniform block.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SkyRenderer.hpp`, `.cpp` | Owns the fullscreen gradient, grid and equirect sky pipelines, the star-map texture/sampler, offscreen sky color targets and the cloud/atmosphere settings hooks; `render()` draws the sky into an active scope, `renderOffscreen()` fills its own target. |

## Notes

- `SkyUniform` (`../../ubo/SkyUniform.hpp`) is bound at set 0 binding 6 and shared with the post-process pass, so fog, sky, clouds, celestial and snow read one upload.
- The 3-vertex fullscreen triangle reconstructs world position from `invViewProjection`; no sky-sphere geometry is built.
- Star/moon and cloud helpers live under `../../../shaders/includes/weather/`; the fragment sources are `../../../shaders/renderer/sky/SkyRenderer.frag`, `SkyRendererGrid.frag`, `SkyRendererEquirect.frag` and the shared `Fullscreen.vert` / `SkyRendererFullscreen.vert`.
- The sun disc/glow is tinted by `UniformObject::lightColor` (the same `Light` colour × intensity every lit surface uses), clouds are tinted by `SkyUniform::cloudTint`, and the dynamic ground-snow block rides in the same `SkyUniform`; all are authored by `weather/` and editable in the Weather panel. See `../../../docs/weather.md`.
- Sky color targets are indexed by frame in flight; `getSkyView()` falls back to any allocated target if the requested slot is missing.
- Design notes: `../../../docs/celestial-sky.md` and `../../../docs/atmosphere.tex`.

## Environment probe

- Every frame renders the sky into a **2048x1024 equirectangular** color target.
  With clouds disabled the probe is view-independent and cached; with clouds
  active it re-renders every frame because the cloud field is camera- and
  time-dependent.
- The composite uses the probe as the background and the water/solid shading
  samples it as the environment fallback for reflection misses.
- The on-screen sky is a fullscreen draw inside the solid color pass; the probe
  is recorded on the sky queue in parallel with the solid pass.
- Sky, cloud and atmosphere parameters share the `SkyUniform` block at set 0
  binding 6; the all-sky photograph is binding 29 and the lunar
  albedo/normal/packed-surface maps are bindings 30/31/32.
