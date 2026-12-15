# `shaders/renderer/post/` API

Single fullscreen composite interface that resolves sky, solid, vegetation, brush, water, video, SDF/fire, debug and wind overlays into the swapchain colour target.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `PostProcessRenderer.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert)) | defines `CLOUDS_NO_SCENE_UBO` before including the cloud helpers | Includes `Atmosphere.glsl`, `Clouds.glsl` and `AtmosphericSdf.glsl`. Inputs: push constant `WindDebugPush`; set 0 bindings 0-7, 9-21 and 27. Output: `FRAG_OUT_COLOR` (0, vec4). |

## Parameters

- Push constant `WindDebugPush` (32 B): `float windTime` (offset 0), `vec3 sunDirection` (offset 16, unit vector toward the sun), `float dayFactor` (offset 28, 0 at night, 1 in full day).
- Set 0 bindings: 0 `sceneColorTex`, 1 `sceneDepthTex`, 2 `waterColorTex`, 3 `brushColorTex`, 4 `brushDepthTex`, 5 `WaterFrameBlock` (`WaterUBO`), 6 `sceneSkyTex`, 7 `waterGeomDepthTex`, 9 `vegColorTex`, 10 `vegDepthTex`, 11 `sdfColorTex`, 12 `sdfDepthTex`, 13 `bboxColorTex`, 14 `bboxDepthTex`, 15 `waterBodyTex`, 16 `waterColumnTex`, 17 `fireColorTex`, 18 `fireDepthTex`, 19 `videoColorTex`, 20 `videoDepthTex`, 21 `AtmosphereBlock` (`SkyUniform`), 27 `WindFieldBlock`.
- `WaterFrameBlock` fields: [`../../ubo/WaterUBO.glsl`](../../ubo/WaterUBO.glsl) (`viewProjection`, `invViewProjection`, `viewPosition`, `brushAlpha`, `screenSize`, `invScreenSize`, `brushMode`, `waterBlurEnabled`, `vegetationScaled`). Sky/atmosphere/celestial fields: [`../../ubo/SkyUniform.glsl`](../../ubo/SkyUniform.glsl). Wind field: [`../../includes/weather/WindField.glsl`](../../includes/weather/WindField.glsl). Blend modes: [`../../includes/BlendModes.glsl`](../../includes/BlendModes.glsl).
- Water body/column contract: `waterBodyTex` rgb = refraction+tint body, a = body weight; `waterColumnTex` r = measured water depth (m), g = per-material blur radius (pixels). Video alpha contract: `(blendMode + 1) / 32`, 0 = no video.

## Contracts

- No depth attachment: depth is read from `sceneDepthTex` / the overlay depth textures; the pass writes only `FRAG_OUT_COLOR`. All depth comparisons are resolved in-shader.
- Composite order is sky background → solid → vegetation → brush → water → video → generic SDF volume → debug SDF/bbox → wind debug overlay → atmospheric SDF (step 7.5) → atmosphere. Water is depth-tested against solid/vegetation/brush; the SDF volume also tests the visible water surface.
- Step 7.5 (`if (sky.atmSdfMode.x > 0.5)`) calls `raymarchAtmosphericSdf(ubo.viewPosition, normalized viewDir, sdfMaxT, skyColor, normalized windPush.sunDirection, clamp(windPush.dayFactor, 0, 1), windPush.windTime)` and `mix()`es the result when alpha > 0. Repetition positioning is configurable through `sky.atmSdfExtras` (Fibonacci, procedural blue-noise IGN or Perlin FBM; `AtmosphericSdf.glsl` includes the Perlin noise helper itself). `sdfMaxT` starts at `max(sky.atmSdfLayout.z, 0)` and is clamped to the world distance of `sdfObstacleDepth` (`min(obstacleDepth, waterSurfaceDepth, brushDepth)`) when that depth is < 1, so foreground solid/vegetation/water/brush occlude the shapes while sky rays reach `maxDistance`. Disabled mode costs one uniform compare. Step 8 atmosphere/fog then runs on the composited result (finite-depth pixels only).
- The pass is the only place atmosphere is applied to the final composed colour; sky pixels at finite depth are skipped. `CLOUDS_NO_SCENE_UBO` selects the atmosphere/cloud helpers that take the sky UBO rather than the scene UBO.
- Must run on the swapchain image after all offscreen overlay passes. CPU owner: [`../../../vulkan/renderer/post/PostProcessRenderer.hpp`](../../../vulkan/renderer/post/PostProcessRenderer.hpp). Related: [`../video/API.md`](../video/API.md), [`../sceneview/API.md`](../sceneview/API.md), [`../sky/API.md`](../sky/API.md), [`../wind/API.md`](../wind/API.md), [`../../includes/weather/API.md`](../../includes/weather/API.md).
