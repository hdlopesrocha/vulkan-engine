# `src/render/passes/post/`

Final scene composite. `PostProcessRenderer` records one fullscreen pass that resolves the solid color/depth, the vegetation color/depth at their (optionally downscaled) size, the SDF and debug-cube targets, the video layer, and the brush preview into the swapchain image. It is the last scene pass before ImGui and the wind overlays.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `PostProcessRenderer.hpp`, `.cpp` | Owns the composite pipeline, sampler, per-frame `WaterUBO` and descriptor sets/buffers; `render()` takes every layer view plus camera matrices and brush/blur settings. |
| `PostProcessSurfaceResources.hpp` | Handles for the atmospheric-SDF solid/water shading copied into the post descriptor set (scene UBO, materials/brush-map/water-params buffers and the albedo/normal/roughness/AO arrays), filled by `SceneRenderer::postProcessSurfaceResources()`. |

## Notes

- The pass depth-tests vegetation and effect layers against the solid depth; water is already composed into the solid target by the octree raymarch, so the water inputs collapse to a dummy view and the depth-guided water blur can be disabled.
- Video color stores the material albedo in RGB and the encoded blend mode in A; the composite decodes it and applies `../../../shaders/includes/BlendModes.glsl`. When the video pass is inactive (`VideoRenderer::hasActiveShape()` false) the video inputs are the renderer's 1x1 alpha-0 dummy, so the decode takes the "no video" branch and a stale target from a previous scene is never sampled.
- Shader: `../../../shaders/renderer/post/PostProcessRenderer.frag`; vertex stage is the shared `../../../shaders/renderer/Fullscreen.vert`. Opt-in ACES-style filmic exposure/tone mapping is selected per scene through `initialEnvironment.cinematicToneMapping` (`setCinematicToneMapping(enabled, exposure)`), pushed in `volumetricParams.z/w`; default disabled so unrelated scenes remain display-referred.
- `WaterUBO` (`../../ubo/WaterUBO.hpp`) carries screen size, brush mode/alpha, water-blur and vegetation-scale flags for the shader.
- The scene UBO copy at binding 34 (`PostProcessSurfaceResources::sceneUbo`) also carries `UniformObject::rayTransport` / `rayTransportParams`; the fragment shader uses them for the runtime-selectable adaptive atmosphere medium (unified transport bit 1, segment budget 2..16, contribution epsilon) and debug view 136. No extra descriptor is required.
- The post descriptor set also binds the Matrix lens-flare UBO at binding 42 (`MatrixLensFlareUniform`), the sphere-only emissive source mask at binding 43 (`matrixSourceMaskTex`) and the Phase 9 terrain-aware fog map at binding 44 (`atmosphereFogMapTex`, 64×64 RGBA32F from `SkyRenderer::getAtmosphereFogMapView()`, with a fallback to the sky view when omitted); the shader gates sampling on `matrixFlare.flareFlags.z` (matrix active) and `.x` (flare enabled), adds the deterministic optical flare at step 7.8, and skips the analytic/volumetric atmosphere for the isolated Matrix stage. The 96 B fragment push-constant block ends with `vec4 precipitation` at offset 64 (`rainIntensity`, `snowIntensity`, `lightningFlash`, `lightningBoltWidth`) and `vec4 volumetricParams` at offset 80 (x active, y debug output, z cinematic tone map enabled, w exposure). The fragment shader draws the GPU-procedural precipitation overlay at step 8.5: Phase 9 perspective-correct depth-layered rain/snow (2–8 layers scaled by quality tier, depth-occluded against the composed scene, wind-tilted from the shared wind field plus `precipitationParams.w`, drop/flake size from `precipitationParams.x`, density from `precipitationFx.y * atmosphereQualityParams.z`, atmospheric visibility fade from `precipitationParams.z` and local/global fog) plus the procedural branching lightning bolt/halo/flash, using the existing wind-time clock and strike parameters (seed/age/direction) from the SkyUniform tail. Phase 9 terrain-aware local/valley fog runs at step 8.25 after atmosphere and before precipitation (`TerrainFog.glsl`, bounded quality-scaled taps, no-op without a valid fog map). Debug mode IDs 168–171 (`AtmosphereScattering`, `AtmosphereFogDensity`, `AtmosphereExtinction`, `PrecipitationDensity`) return full-screen diagnostic channels; see `../../../src/render/gpu/includes/debug/API.md`. When `volumetricParams.x > 0.5`, the volumetric result is sampled from binding 22 (`volumetricTex`, shadow-aware linear in-scatter RGB + luminance transmittance from `VolumetricSunlightRenderer`): a debug view (`y > 0.5`) returns its diagnostic colour, otherwise step 8's analytic atmosphere is replaced by `finalColor = finalColor * clamp(vol.a,0,1) + max(vol.rgb,0)` so fog/scattering are not double counted. When inactive the existing analytic/adaptive atmosphere path runs unchanged. `render()` takes optional `rainIntensity`, `snowIntensity`, `lightningFlash`, `volumetricView`, `volumetricActive`, `volumetricDebugView` and `atmosphereFogMapView` arguments (zero/false/null by default).

## Composite contract

- The pass does not add tonemapping or bloom: it resolves and blends the layers
  directly into the sRGB swapchain image.
- Vegetation and effect layers are depth-tested against the solid depth; water is
  already opaque in the solid target, so its legacy inputs collapse to the
  dummy view.
- Set data goes through a descriptor-buffer set when the device supports it,
  with a per-slot write cache that skips unchanged descriptor writes.
- The atmospheric-SDF surface resources live in this pass's own set 0
  (bindings 34-41). They are copied from the scene set rather than binding the
  scene descriptor set at another set index: a pipeline layout cannot mix
  descriptor-buffer and classic set layouts (VUID-08008), and the post pass
  supports both descriptor paths.
- `setRenderSize()` invalidates that cache so a swapchain resize always rewrites
  the image bindings, even if the driver reuses a destroyed `VkImageView` handle
  value for a recreated offscreen target.
