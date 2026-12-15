# `shaders/renderer/sky/` API

Procedural sky interface exposing the on-screen gradient/sun/cloud/celestial pass, its debug grid variant, and the equirectangular environment probe used for reflections.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `SkyRendererFullscreen.vert` | Vertex | none | No vertex attributes. Set 0 scene UBO (binding 0). Outputs: `VARY_POSWORLD` (9, vec3 reconstructed near-plane world position), `VARY_NORMAL` (8, vec3 = `(0,1,0)`). Writes `gl_Position` from `gl_VertexIndex`. |
| `SkyRenderer.frag` | Fragment | none | Inputs: `VARY_POSWORLD`, `VARY_NORMAL`; set 0 scene layout (`SolidParamsBlock` binding 0, `SkyUBOBlock` binding 6, `skyStarMap` binding 29, lunar maps 30/31/32). Output: `FRAG_OUT_COLOR` (0, vec4). |
| `SkyRendererGrid.frag` | Fragment | none | Inputs: `VARY_POSWORLD`, `VARY_NORMAL`; set 0 scene layout (only `SolidParamsBlock` binding 0 is read). Output: `FRAG_OUT_COLOR` (0, vec4). |
| `SkyRendererEquirect.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert)) | none | Inputs: push constant `PushConstants`; set 0 scene layout (`SolidParamsBlock` binding 0, `SkyUBOBlock` binding 6, `skyStarMap` binding 29, lunar maps 30/31/32). Output: `FRAG_OUT_COLOR` (0, vec4). Uses `gl_FragCoord` instead of a world-position varying. |

## Parameters

- Push constant in `SkyRendererEquirect.frag`: `vec2 resolution` (equirect target width, height); no push constants in the on-screen sky or grid variants.
- `SkyUBOBlock` (set 0 binding 6) is the canonical [`../../ubo/SkyUniform.glsl`](../../ubo/SkyUniform.glsl) struct: horizon/zenith/night colours, warmth, exponent, sun flare, night/star intensities, `skyMode`, cloud tier parameters, `cloudTint`, `cloudRaycastPixelSize`, `invScreenSize`, atmosphere/fog/scatter fields, the celestial (moon/star-map) fields, dynamic snow fields and the aurora block (`vec3 auroraColorLow`/`auroraColorHigh`, `auroraIntensity`, `auroraCoverage`, `auroraHeight`, `auroraSpeed`, `auroraTwist`, `auroraIterations`, `auroraGlow`, `auroraTime`, `uint auroraEnabled`; 560 B block).
- Scene UBO fields read: `ubo.viewPosition`, `ubo.invViewProjection`, `ubo.viewProjection`, `ubo.lightDirection`, `ubo.lightElevation`, `ubo.lightColor`, `ubo.debugMode`. The sun disc/glow is tinted by `ubo.lightColor` (the authored sun colour × intensity that every lit surface uses). Canonical layout: [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl); bindings: [`../../includes/SceneBindings.glsl`](../../includes/SceneBindings.glsl). The sky passes sample the star photo at binding 29 and the lunar albedo/normal/packed-surface maps at bindings 30/31/32.
- Shared sky code: [`../../includes/weather/SkyView.glsl`](../../includes/weather/SkyView.glsl), [`Clouds.glsl`](../../includes/weather/Clouds.glsl), [`CelestialSphere.glsl`](../../includes/weather/CelestialSphere.glsl), [`Aurora.glsl`](../../includes/weather/Aurora.glsl) and [`../../includes/noise/Perlin.glsl`](../../includes/noise/Perlin.glsl).

## Contracts

- The on-screen variants and the equirect variant share the same gradient, sun, star and moon formulas; the equirect forward mapping is `theta = uv.y * π`, `phi = (uv.x - 0.5) * 2π`, the exact inverse of the direction-to-UV mapping used by post/scene-view/water sampling. The equirect probe always renders the final image (no debug cloud replacement).
- Night dome: `nightColor = mix(sky.nightHorizonColor, sky.nightZenithColor, tt)` is scaled by `sky.nightIntensity` (1 = full authored colour, 0 = black) and then mixed with the day gradient by `smoothstep(-0.2, 0.2, sunElev)`, so the default intensity preserves the night sky instead of removing it.
- Both variants add the aurora (`auroraRadiance(dir, 1.0 - dayFactor)`) to the sky background between the stars and the moon, before the cloud march: `baseColor + stars + aurora + moon + sunColor * flare`. It is night-only and returns zero when `sky.auroraEnabled == 0`, so disabled aurora leaves the image unchanged. The model is an IFS chaos game over four affine transforms with a nonlinear twist, address colouring and anisotropic vertical-streak splats; keep the transform sequence pixel-independent.
- `SkyRenderer.frag` applies cloud ray-casting after the gradient, with `sky.cloudRaycastPixelSize > 1.5` quantizing the cloud ray to an N×N pixel block; cloud debug modes from `ubo.debugMode` replace the final colour. `SkyRendererGrid.frag` is selected when `SkySettings::Mode::Grid` is active and draws a direction grid instead of the shaded sky.
- No depth attachment or `gl_FragDepth`; the sky is composed behind geometry by the consuming pass. Equirect probe generation and reflection composition: [`../post/API.md`](../post/API.md), [`../water/API.md`](../water/API.md), [`../sceneview/API.md`](../sceneview/API.md).
- CPU owner: [`../../../vulkan/renderer/sky/SkyRenderer.hpp`](../../../vulkan/renderer/sky/SkyRenderer.hpp); celestial details: [`../../../docs/celestial-sky.md`](../../../docs/celestial-sky.md).
