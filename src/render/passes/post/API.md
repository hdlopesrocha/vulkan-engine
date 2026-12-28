# `src/render/passes/post/` API

Final scene composite: one fullscreen pass resolving solid color/depth,
vegetation, SDF, debug, video and brush layers into the swapchain image.

## Classes

### `PostProcessRenderer` (`PostProcessRenderer.hpp`) — public `Renderer`

Owns the composite pipeline, sampler, per-frame `WaterUBO`, descriptor
sets/buffers and the per-slot descriptor write cache.

- `PostProcessRenderer()` / `~PostProcessRenderer()`
- `void init(VulkanApp* app)` — create sampler, pipeline and descriptors.
- `void cleanup(VulkanApp* app) override`
- `void render(VulkanApp* app, VkCommandBuffer cmd, VkImageView sceneColorView, VkImageView sceneDepthView, VkImageView waterColorView, VkImageView waterBodyView, VkImageView waterColumnView, VkImageView brushColorView, VkImageView brushDepthView, VkImageView waterGeomDepthView, VkImageView vegColorView, VkImageView vegDepthView, VkImageView sdfColorView, VkImageView sdfDepthView, VkImageView bboxColorView, VkImageView bboxDepthView, VkImageView fireColorView, VkImageView fireDepthView, VkImageView videoColorView, VkImageView videoDepthView, float brushAlpha, float brushMode, const glm::mat4& viewProj, const glm::mat4& invViewProj, const glm::vec3& viewPos, uint32_t frameIdx, VkImageView skyView = VK_NULL_HANDLE, bool waterBlurEnabled = true, bool vegetationScaled = false, VkBuffer windFieldBuffer = VK_NULL_HANDLE, float windTime = 0.0f, VkBuffer skyBuffer = VK_NULL_HANDLE, const PostProcessSurfaceResources& surfaceResources = PostProcessSurfaceResources{}, const glm::vec3& sunDirection = glm::vec3(0.0f, 1.0f, 0.0f), float dayFactor = 1.0f, float rainIntensity = 0.0f, float snowIntensity = 0.0f, float lightningFlash = 0.0f, VkImageView volumetricView = VK_NULL_HANDLE, bool volumetricActive = false, bool volumetricDebugView = false, const MatrixLensFlareUniform& matrixFlare = MatrixLensFlareUniform{}, VkImageView matrixSourceMaskView = VK_NULL_HANDLE, float lightningBoltWidth = 1.0f, VkImageView atmosphereFogMapView = VK_NULL_HANDLE)` — composite every layer into the swapchain; the optional precipitation/lightning arguments feed the GPU-procedural step-8.5 overlay through the 96 B push-constant block (clamped to 0..4; `precipitation.w` carries `lightningBoltWidth` for the procedural branching bolt; rain density/velocity/turbulence, drop size/wind/visibility/wind direction and strike direction/seed come from the SkyUniform tail). `atmosphereFogMapView` is bound at descriptor binding 44 (falling back to `skyView` when null); step 8.25 uses `TerrainFog.glsl` to add depth-occluded terrain-aware local/valley fog on top of the global atmosphere. `volumetricView` is bound at descriptor binding 22; when `volumetricActive` is true the shader samples it, returns its RGB when `volumetricDebugView` is true, or replaces step 8's analytic atmosphere with `finalColor * vol.a + vol.rgb`; inactive preserves the existing atmosphere path. `brushMode`: 0 = overlay, 2 = PAINT; `brushAlpha` is the overlay opacity. `waterBlurEnabled = false` skips water-body/column fetches; `vegetationScaled` selects the 2×2 closest-tap vegetation depth resolve. `surfaceResources` feeds the atmospheric-SDF solid/water shading at bindings 34-41. `matrixFlare` is streamed to the dedicated post UBO (binding 42) and `matrixSourceMaskView` is bound at binding 43; when `matrixFlare.flareFlags.z > 0.5` the shader adds the sphere-sourced lens flare (threshold/halo/streak/ghosts/chromatic/starburst/occlusion) and skips the general atmosphere so the isolated Matrix stage has no sky/horizon/fog.
- `VkSampler getLinearSampler() const`
- `void setRenderSize(uint32_t width, uint32_t height)` — target size used by the composite.
- `void setCinematicToneMapping(bool enabled, float exposure = 1.0f)` — opt-in Narkowicz ACES-style filmic exposure/tonemap applied at the end of the composite for scenes authoring `initialEnvironment.cinematicToneMapping`; pushed in the existing 96 B push block (`volumetricParams.z` enabled, `.w` exposure clamped 0.1..4.0). Disabled by default.

## Structs and enums

### `PostProcessSurfaceResources` (`PostProcessSurfaceResources.hpp`)

Handle bundle for the atmospheric-SDF surface shading copied into the post
descriptor set: `VkBuffer sceneUbo` + `VkDeviceSize sceneUboSize`,
`materials`/`materialsSize`, `brushMap`/`brushMapSize`,
`waterParams`/`waterParamsSize`, and the four
`albedoSampler`/`albedoView`, `normalSampler`/`normalView`,
`roughnessSampler`/`roughnessView`, `aoSampler`/`aoView` pairs. Filled by
`SceneRenderer::postProcessSurfaceResources(frameIdx)`; all sizes are exact
bytes (the descriptor-buffer path forbids `VK_WHOLE_SIZE`).

`WaterSettings` and `WaterUBO` are forward-declared and defined by
[`../water/WaterRenderer.hpp`](../water/WaterRenderer.hpp) and
`../../ubo/WaterUBO.hpp`.

## Free functions

None.

## Contracts

- **Composite contract** — the pass adds no bloom and leaves tonemapping disabled for ordinary scenes; it resolves and blends layers directly into the sRGB swapchain image, and it is the last scene pass before ImGui and the wind overlays. When `setCinematicToneMapping(true, exposure)` is active it applies exposure + ACES-style filmic shoulder/contrast before output.
- **Depth layering** — vegetation and effect layers are depth-tested against the solid depth. Water is already opaque in the solid target, so the legacy water inputs collapse to a dummy view and the depth-guided water blur can be disabled.
- **Video encoding** — video color stores material albedo in RGB and the encoded blend mode in A; the composite decodes it with `../../../shaders/includes/BlendModes.glsl`. A video layer the caller reports as inactive is passed as the 1×1 alpha-0 dummy for both video inputs (`VideoRenderer::dummyColorView()`), so the decode yields "no video" and no stale target is sampled.
- **Matrix lens flare** — binding 42 carries `MatrixLensFlareUniform` and binding 43 the sphere-only emissive source mask (glyphs never contribute). The complete flare is evaluated inside this existing composite shader with source projection, occlusion, halo/streak/ghost/chromatic/starburst terms and deterministic outputs; no separate post engine is introduced.
- **Volumetric binding** — binding 22 carries the `VolumetricSunlightRenderer` output/history view (linear in-scatter RGB, luminance transmittance A, or debug colour). It is part of the same set and both descriptor paths; the post pass keeps the disabled branch cost at one push-constant compare.
- **Descriptors** — set data goes through a descriptor-buffer set when the device supports it, with a per-frame-slot write cache that skips unchanged writes; the classic path falls back to `vkUpdateDescriptorSets`. Per-frame UBO contents stream via mapped `memcpy` into the already-bound buffer. Atmospheric-SDF surface resources occupy bindings 34-41 in the same set, so the layout keeps a single classic-or-descriptor-buffer mode (VUID-08008). Binding 44 carries the Phase 9 terrain/fog map (`atmosphereFogMapTex`, fallback `skyView`), with descriptor-buffer offset/stride arrays sized to 45 bindings and a 28-image per-slot pool. The binding-34 scene UBO also supplies `rayTransport`/`rayTransportParams` for the adaptive-medium path and debug view 136.
- **Phase 9 fog/precipitation/debug** — step 8.25 applies `TerrainFog.glsl` local/valley fog between atmosphere and precipitation for finite-depth pixels when `sky.atmosphereEnabled != 0u`, `sky.atmosphereFogMap.x > 0.5` and `sky.atmosphereFog.x > 0.0`; step 8.5 uses the Phase 9 depth-layered perspective-correct rain/snow (2..8 layers by `atmosphereQualityParams.x`, density scale `atmosphereQualityParams.z`, depth occlusion, wind tilt, drop size/wind/visibility from `precipitationParams`, atmospheric fade) plus lightning; debug IDs 168–171 (`AtmosphereScattering`, `AtmosphereFogDensity`, `AtmosphereExtinction`, `PrecipitationDensity`) are handled in the same shader before the Moon diagnostics.
- **Related API** — [`../API.md`](../API.md), [`../brush/API.md`](../brush/API.md), [`../sdf/API.md`](../sdf/API.md), [`../vegetation/API.md`](../vegetation/API.md), [`../video/API.md`](../video/API.md); overview in [`README.md`](README.md).
