# `shaders/renderer/volumetric/` API

### `VolumetricSunlight.frag` — fragment stage, `#version 460`

- Includes: `octree/RaymarchPrelude.glsl`, `octree/RaymarchField.glsl`, `octree/RaymarchRootSchedule.glsl`, `octree/RaymarchShadow.glsl`, `weather/Atmosphere.glsl`, `weather/Clouds.glsl`, `ubo/VolumetricSunlightUniform.glsl`.
- Descriptor layout: sets 0/1/2 shared scene/brush/octree layouts; set 3 bindings 0 `sceneDepthTex`, 1 `historyColorTex`, 2 `historyDepthTex`, 3/4 readonly dummy visibility/stats buffers, 5 `VolumetricBlock { VolumetricSunlightUniform v; }`.
- Push constants: shared `OctreeRaymarchPush` 72-byte base block (`pc.viewport.xy` = volumetric target extent; `pc.visibilityFlags` zero).
- Outputs: `layout(location=0) out vec4 outVolumetric` (RGB exposure-calibrated linear in-scatter or debug colour, A luminance transmittance in normal mode), `layout(location=1) out float outDepth` (positive opaque ray limit or `-1` sky sentinel for next-frame disocclusion).
- Functions: `vmHash12`, `vmLuma`, `vmIsFinite`, `vmRayleighPhase`, `vmMieHG`, `vmDualLobeMie`, `vmFogDensity`, `vmSkyRadiance`, `vmShadowVisibility` (reuses `rmShadowMarchRoot` + `rmDynamicOccluded` at explicit volume-sample LOD/budget; automatic cell snapped to an octree power-of-two cell), `vmHeatRamp`.
- Debug view IDs: 1 Final Volumetric Output, 2 Density, 3 Sunlight Visibility, 4 Shadow Visibility, 5 Scattering Contribution, 6 Accumulated Transmittance.
- Compilation: `make shaders` compiles this source with `-DOCTREE_NO_LEGACY_PROCEDURAL=1` to `bin/shaders/renderer/volumetric/VolumetricSunlight.frag.spv`; vertex stage is `../Fullscreen.vert`.
