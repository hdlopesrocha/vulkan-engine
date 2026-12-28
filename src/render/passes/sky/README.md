# `src/render/passes/sky/`

Sky, cloud and atmosphere pass. `SkyRenderer` draws a procedural sky with volumetric clouds, an atmosphere block, a celestial sphere (star photograph and moon) and a selectable aurora (IFS compute texture or procedural sky-shader patterns); a grid debug view and an equirectangular photo variant share the same pipeline setup. The sky is rendered to its own per-frame color target so the composite and the solid pass can sample it; `SkySphere` in `../../resources/` packs the shared uniform block. `SkyRenderer` also owns and dispatches the IFS aurora density compute chain that fills the set 0 binding 33 texture array, and owns the Phase 9 atmospheric LUTs/fog map (scene bindings 49/50 and post binding 44) baked/uploaded in place when `AtmosphereSettings` change.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SkyRenderer.hpp`, `.cpp` | Owns the fullscreen gradient, grid and equirect sky pipelines, the star-map and lunar textures/samplers, the 3-layer RGBA32F IFS aurora density texture plus its accumulate/resolve compute pipelines and bins SSBO, the Phase 9 atmospheric LUT textures (64×32 RGBA32F transmittance, 32×24×24 RGBA32F 3D sky-view) and 64×64 RGBA32F terrain fog map, offscreen sky color targets and the cloud/atmosphere settings hooks; `render()` draws the sky into an active scope, `renderOffscreen()` fills its own target, `recordAuroraCompute()` records the per-frame aurora compute chain only when `AuroraType::Ifs` is selected. `createAtmosphereLutResources()`/`destroyAtmosphereLutResources()` own the LUT/fog-map images, views and samplers; `update()` re-bakes and uploads the LUTs in place when `atmosphereLutSignature(AtmosphereSettings)` changes (model, quality, absorption, multiScattering, skyExposure, scatteringScale, Rayleigh, Mie, mieAnisotropy, atmosphereHeight) and uploads the fog map when dirty, preserving descriptors; it logs `[Atmosphere] LUT baked ...` / `[Atmosphere] terrain fog map ...`. |

## Notes

- `SkyUniform` (`../../ubo/SkyUniform.hpp`) is bound at set 0 binding 6 and shared with the post-process pass, so fog, sky, clouds, celestial, snow and dust read one upload.
- The 3-vertex fullscreen triangle reconstructs world position from `invViewProjection`; no sky-sphere geometry is built.
- Star/moon and cloud helpers live under `../../../shaders/includes/weather/`; the fragment sources are `../../../shaders/renderer/sky/SkyRenderer.frag`, `SkyRendererGrid.frag`, `SkyRendererEquirect.frag` and the shared `Fullscreen.vert` / `SkyRendererFullscreen.vert`.
- The sun disc/glow is tinted by `UniformObject::lightColor` (the same `Light` colour × intensity every lit surface uses), clouds are tinted by `SkyUniform::cloudTint`, and the dynamic ground-snow and procedural flying-dust blocks ride in the same `SkyUniform`; `setDustSettings()` / `setDustWindDrift()` queue pending values for `SkySphere` and forward them live once it exists. Live precipitation/lightning (`setWeatherEffects`) and surface-water grid/visual parameters (`setSurfaceWaterParams`) are also packed into the SkyUniform tail for the cloud lightning glow, surface wetness/puddle shading and post-process bolt/rain overlay. All are authored by `src/world/weather/` and editable in the Weather panel. See `../../../docs/specs/weather.md`.
- Sky color targets are indexed by frame in flight; `getSkyView()` falls back to any allocated target if the requested slot is missing.
- GPU IFS aurora density: a 256x256 RGBA32F 2D-array texture with 3 layers (one per frame in flight, selected by `frameIndex % 3`) is kept in `VK_IMAGE_LAYOUT_GENERAL` for its whole lifetime: the resolve compute writes it as a storage image while the sky shaders sample it at binding 33. `AuroraAccumulate.comp` runs 4 chaos-game sample chains per bin (64-thread groups, 4096 groups for the 256x256 grid) into an 8-byte-per-bin `{density, address}` bins SSBO; `AuroraResolve.comp` runs 16x16 groups (16x16 groups in x/y) and reads the bins to produce the layer with 3x3 density smoothing plus a 5x5 glow resolve. Both pipelines share one 48-byte scalar push-constant block (`width`, `height`, `iterations`, `burnIn`, `twist`, `time`, `coverage`, `glow`, `frameLayer`, `pad0..2`) and one compute descriptor set (binding 0 bins SSBO, binding 1 storage image). The compute pass is skipped when `AuroraSettings::enabled` is false, `intensity <= 0`, or `type != AuroraType::Ifs`; types 1..4 (ridged noise, plasma curtain, plasma vortex, vertical volumetric) are procedural in `shaders/includes/weather/Aurora.glsl`/`AuroraVariants.glsl`, sharing the block's controls and night gate but reading no texture array. The texture layout, descriptors and binding 33 are unchanged by the selectable types and used only by the IFS path.
- Synchronization: `recordAuroraCompute()` is submitted on the sky queue and signals `tlAurora`; the sky probe and the solid sky draw wait on `tlAurora` before sampling binding 33, and the main composite waits on it through the registered persistent timeline signal. Inside the command buffer, the bins are zero-filled (`vkCmdFillBuffer`), published with a transfer→compute barrier, accumulated, published to the resolve with a compute→compute storage barrier, and the resolved image writes are published to fragment sampling with a compute→fragment barrier (no layout transition because the image stays in `GENERAL`).
- Design notes: `../../../docs/specs/celestial-sky.md` and `../../../docs/handbook/chapters/world/19-weather-sky-atmosphere-lighting.tex`.

## Environment probe

- Every frame renders the sky into a **2048x1024 equirectangular** color target.
  With clouds disabled the probe is view-independent and cached; with clouds
  active it re-renders every frame because the cloud field is camera- and
  time-dependent. After any sky-UBO signature change every
  `MAX_FRAMES_IN_FLIGHT` ring slot is refreshed over the next frames, so the
  composite/fog never samples a stale equirect target.
- The composite uses the probe as the background and the water/solid shading
  samples it as the environment fallback for reflection misses.
- The on-screen sky is a fullscreen draw inside the solid color pass; the probe
  is recorded on the sky queue in parallel with the solid pass. The equirect
  shader reads the frame's scene UBO (set 0 binding 0) read-only; `renderOffscreen()`
  never uploads a sky-specific copy into the shared per-frame
  `mainUniformBuffers[]` slot. That UBO is live in the main pass at the same
  time, and an upload from the async sky task raced it (clearing `farPlane` and
  `tessellationEnabled`, which intermittently collapsed the SDF shadow distance
  to 1 m and disabled terrain displacement).
- Sky, cloud and atmosphere parameters share the `SkyUniform` block at set 0
  binding 6; the all-sky photograph is binding 29, the lunar
  albedo/normal/packed-surface maps are bindings 30/31/32 and the 3-layer
  RGBA32F IFS aurora density array is binding 33 (sampled by the `Ifs` path at
  `VK_IMAGE_LAYOUT_GENERAL`; procedural aurora types do not sample it).
  Phase 9 resources: scene set binding 49 = 64×32 RGBA32F transmittance LUT
  (`sampler2D`), binding 50 = 32×24×24 RGBA32F sky-view LUT (`sampler3D`), both
  `SHADER_READ_ONLY_OPTIMAL` and rewritten in place (the views never change);
  post set binding 44 = 64×64 RGBA32F climate terrain/fog map (zero/fallback
  texture when no `AtmosphereFogMap` is attached). `setAtmosphereFogMap()`
  copies the CPU map into the renderer and marks it dirty for the next
  `update()`, then forwards the pointer to `SkySphere::setAtmosphereFogMap()`
  so `atmosphereFogMap*`/`atmosphereFogMapRect` unpack with the live map.
