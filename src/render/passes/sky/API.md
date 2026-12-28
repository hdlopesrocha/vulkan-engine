# `src/render/passes/sky/` API

Public surface of the sky renderer: fullscreen sky pipelines, the shared sky uniform owner and the offscreen equirectangular sky probe.

## Classes

### `SkyRenderer` (`SkyRenderer.hpp`)

Fullscreen sky pass with procedural gradient/grid modes, clouds, atmosphere, the all-sky photograph and the selectable aurora (IFS density compute chain or procedural sky-shader types); derives from `Renderer`.
- `explicit SkyRenderer()` — constructs an empty renderer; call `init()` before use.
- `~SkyRenderer()` — calls `cleanup(nullptr)`; GPU objects are released by the app's resource registry.
- `void init(VulkanApp* app)` — creates the fullscreen gradient and grid pipelines; loads the star map (`assets/textures/sky/milkyway.jpg`) and the lunar albedo/normal/surface maps (`assets/textures/sky/moon/`) with procedural/neutral fallbacks when missing; creates the aurora resources: a 256x256 RGBA32F 3-layer 2D-array texture (cleared and left in `VK_IMAGE_LAYOUT_GENERAL`), linear clamp sampler, 512 KiB device-local bins SSBO (256*256*8 bytes), compute descriptor set layout/pool/set and the `AuroraAccumulate.comp`/`AuroraResolve.comp` compute pipelines; creates the Phase 9 atmosphere LUT resources (64×32 RGBA32F transmittance LUT, 32×24×24 RGBA32F 3D sky-view LUT, both linear-sampled R32G32B32A32_SFLOAT with transfer-dst+sampled usage) and the 64×64 RGBA32F fog map, bakes/uploads default Medium LUTs and uploads a zero fallback fog map. Throws `std::runtime_error` on creation failure and is idempotent for the aurora/LUT resources.
- `void init(VulkanApp* app, SkySettings& skySettings, VkDescriptorSet descriptorSet)` — stores the live `SkySettings` pointer used by `recordAuroraCompute()`, and creates (or rewires) the internal `SkySphere` uniform owner for the given descriptor set, forwarding any pending cloud/atmosphere/snow/dust settings and wind drifts; no sky-sphere geometry is built.
- `void render(VulkanApp* app, VkCommandBuffer &cmd, VkDescriptorSet descriptorSet, SkySettings::Mode skyMode)` — draws the sky into the active rendering scope with the gradient or grid pipeline.
- `void renderOffscreen(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex, VkDescriptorSet descriptorSet)` — records the equirectangular sky probe into the target for `frameIndex`, reading the scene UBO already bound in `descriptorSet` read-only (`lightDirection`, `lightElevation`, `lightColor`, `viewPosition`, `debugMode`); it never uploads a sky-specific `UniformObject` copy into the shared per-frame main UBO.
- `void update(VulkanApp* app)` — re-bakes and uploads the atmospheric LUTs in place when `atmosphereLutSignature()` over the active `AtmosphereSettings` (model, quality, absorption, multiScattering, skyExposure, scatteringScale, Rayleigh, Mie, mieAnisotropy, atmosphereHeight) changes, uploads the fog map when dirty and refreshes `SkySphere`'s fog-map pointer, then advances `SkySphere` animation/uniform state.
- `void cleanup(VulkanApp* app) override` — destroys the atmosphere LUT/fog-map textures, samplers and views (`destroyAtmosphereLutResources`), the aurora texture/sampler/bins and the star map and the internal `SkySphere` and drops the tracked pipeline/module handles; `destroyAuroraResources(nullptr)`/`destroyStarMap(nullptr)` only clear handles because destruction is deferred by the app registry. Registered aurora pipelines/layouts/pool/set are released by the manager.
- `void recordAuroraCompute(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex)` — records the per-frame aurora compute pass only when `SkySettings::aurora.type == AuroraType::Ifs`, `enabled` is true, `intensity > 0` and the resources are ready; types 1..4 (Ridged Noise, Plasma Curtain, Plasma Vortex, Vertical Volumetric) are procedural in `shaders/includes/weather/Aurora.glsl`/`AuroraVariants.glsl` and skip compute entirely, and the texture layout/binding 33 remains unchanged for the IFS path. Zero-fills the bins SSBO, dispatches `AuroraAccumulate.comp` (4 chaos-game sample chains per bin, 64-thread groups, 4096 groups for 256x256) then `AuroraResolve.comp` (16x16 thread groups, 16x16 groups in x/y; 3x3 density smoothing + 5x5 glow resolve) into layer `frameIndex % 3` of the RGBA32F storage image. Push constants are the fixed 48-byte block (`width=256`, `height=256`, clamped `iterations` 8..48, `burnIn = max(1, iterations/4)`, clamped `twist` 0..4, `time = pendingCloudTime * max(speed,0)`, clamped `coverage`/`glow` 0..1, `frameLayer = frameIndex % 3`, three padding words). Records: fill→compute barrier (transfer write→storage read/write), accumulate dispatch, compute→compute storage-barrier (bins write→read), resolve dispatch, compute→fragment sampled-read barrier. No-op when disabled, non-IFS, or resources are missing.
- `void createOffscreenTargets(VulkanApp* app)` — creates the per-frame 2048x1024 equirectangular color targets and builds the equirect pipeline.
- `void destroyOffscreenTargets(VulkanApp* app)` — destroys the offscreen targets, resets their tracked layouts and drops the equirect pipeline handles.
- `void setCloudSettings(CloudSettings* clouds)` — attaches cloud settings (shared sky UBO); forwarded to `SkySphere` when it exists.
- `void setAtmosphereSettings(AtmosphereSettings* atmosphere)` — attaches depth/height fog, Phase 9 physical scattering model/lighting/local-fog and quality settings; the atmosphere block shares the sky UBO and drives the LUT re-bake signature (UBO fields are live each frame and LUT changes are re-uploaded on the next `update()`).
- `void setAtmosphereFogMap(const AtmosphereFogMap& map)` — copies the 64×64 climate terrain/fog-potential map into the renderer, marks the GPU fog-map texture dirty for the next `update()`, and forwards `&fogMap_` (or null when invalid) to `SkySphere::setAtmosphereFogMap()`.
- `void setSnowSettings(weather::SnowSettings* snow)` — attaches the dynamic ground-snow block; shares the sky UBO (no extra binding).
- `void setWeatherEffects(const weather::PrecipitationSettings* precip, const weather::LightningRuntime* lightning)` — attaches live thunderstorm/rain/lightning blocks packed into the SkyUniform tail.
- `void setSurfaceWaterParams(const glm::vec4& grid, const glm::vec4& layout, const glm::vec4& visual, const glm::vec4& weather)` — attaches controller surface-water uniforms (grid/layout/visual/weather).
- `void setDustSettings(weather::DustSettings* dust)` — attaches the procedural ground flying-dust block; shares the sky UBO (no extra binding); stored as `pendingDust` until `SkySphere` exists, then forwarded.
- `void setCloudTime(float t)` — sets the cloud animation clock.
- `void setCloudWindDrift(const glm::vec2& drift)` — sets the host-integrated cloud wind drift in world metres.
- `void setDustWindDrift(const glm::vec2& drift)` — sets the host-integrated dust wind drift in world metres; stored as `pendingDustWindDrift` until `SkySphere` exists, then forwarded into `SkyUniform::dustWind`.
- `void setCloudsEnabled(bool e)` — toggles cloud ray marching.
- `void setRaycastPixelSize(int px)` — sets the cloud ray-cast block size (one ray per NxN screen pixels).
- `VkImageView getSkyView(uint32_t frameIndex) const` — returns the offscreen sky color view for the slot, falling back to any allocated target, or `VK_NULL_HANDLE`.
- `Buffer getSkyUniformBuffer() const` — returns the current frame's sky uniform buffer (set 0 binding 6), or an empty `Buffer` before `SkySphere` exists. The SkyUniform block is triple-buffered per frame slot (`getSkyUniformBufferForFrame(i)` / `writeSkyDescriptorSetForFrame(...)`) so offline frames in flight never read a later frame's clock, weather, moon or cloud state.
- `VkImageView getStarMapView() const` — all-sky photo view bound at set 0 binding 29.
- `VkSampler getStarMapSampler() const` — sampler for the all-sky photo.
- `VkImageView getMoonAlbedoView() const` / `VkSampler getMoonAlbedoSampler() const` — lunar albedo map at binding 30.
- `VkImageView getMoonNormalView() const` / `VkSampler getMoonNormalSampler() const` — lunar normal map at binding 31.
- `VkImageView getMoonSurfaceView() const` / `VkSampler getMoonSurfaceSampler() const` — packed lunar surface (roughness/AO/height) at binding 32.
- `VkImageView getAuroraView() const` / `VkSampler getAuroraSampler() const` — 256x256 RGBA32F 3-layer 2D-array IFS aurora density texture at binding 33 (same view used as the compute storage image; sampled only by the `Ifs` path at `VK_IMAGE_LAYOUT_GENERAL`) and its linear clamp sampler.
- `VkImageView getAtmosphereTransmittanceView() const` / `VkSampler getAtmosphereTransmittanceSampler() const` — 64×32 RGBA32F transmittance LUT at scene set binding 49 (linear clamp sampler); valid after `init()` and updated in place.
- `VkImageView getAtmosphereSkyView() const` / `VkSampler getAtmosphereSkySampler() const` — 32×24×24 RGBA32F 3D sky-view LUT at scene set binding 50 (linear repeat-U/clamp-V-W sampler); valid after `init()` and updated in place.
- `VkImageView getAtmosphereFogMapView() const` / `VkSampler getAtmosphereFogMapSampler() const` — 64×64 RGBA32F climate terrain/fog map at post set binding 44 (linear clamp sampler); zero fallback when no valid map is attached.
- `bool moonTexturesAvailable() const` — true when all three lunar maps loaded (not 1x1 fallbacks).
- `bool starMapAvailable() const` — true when a real photo (not the 1x1 fallback) is loaded.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `SkySettings::Mode` | `../../../weather/SkySettings.hpp` | `Gradient = 0`, `Grid = 1` | Selects the on-screen sky pipeline in `render()`. |

## Free functions

None declared in this folder.

## Contracts

- `cleanup()` must run while the device is valid and exactly once during teardown; `init()` must have created the on-screen pipelines and the aurora resources, and `createOffscreenTargets()` the equirect pipeline, before the matching draw call.
- Sky color targets are indexed by frame in flight; `renderOffscreen()` returns without recording when the slot image or equirect pipeline is missing.
- The probe records asynchronously on the sky queue while the main pass shades the same frame's `mainUniformBuffers[frameIndex]`; that UBO is read-only from `renderOffscreen()`. Overwriting it from the sky task is a cross-queue host-write race and previously clobbered `farPlane`, `nearPlane` and `tessellationEnabled` mid-frame (`farPlane=0` collapsed the SDF shadow ray bound to 1 m and dropped cast shadows).
- Sky and cloud parameters share `SkyUniform` at set 0 binding 6; the all-sky photograph is binding 29, the lunar albedo/normal/packed-surface maps are bindings 30/31/32, the IFS aurora density array is binding 33 and the Phase 9 atmospheric LUTs are bindings 49 (transmittance `sampler2D`) and 50 (sky-view `sampler3D`), all `SHADER_READ_ONLY_OPTIMAL` and rewritten in place. Post set binding 44 carries the 64×64 terrain/fog map. The aurora texture is a 256x256 RGBA32F 3-layer 2D array that stays in `VK_IMAGE_LAYOUT_GENERAL` (compute storage writes and sampled reads use the same layout, no per-frame transition) and is read only by `AuroraType::Ifs`; the procedural types 1..4 evaluate in the sky shader without binding it. The IFS compute chain runs before the sky probe and solid sky draw in `MyApp` via timeline semaphore `tlAurora` only when the type is `Ifs` (accumulate: 4 chains/bin, 64-thread groups, 4096 groups; resolve: 16x16 groups, 3x3 density smoothing + 5x5 glow resolve; both 48-byte push constants). Layout, descriptor set and the push-constant block are unchanged by the selectable types. See [`../../ubo/SkyUniform.hpp`](../../ubo/SkyUniform.hpp) and [`../../resources/SkySphere.hpp`](../../resources/SkySphere.hpp).
- The offscreen probe is recorded on the sky queue and sampled by the composite and water/solid environment fallbacks; see [`README.md`](README.md), [`../solid/API.md`](../solid/API.md) and [`../../../docs/specs/celestial-sky.md`](../../../docs/specs/celestial-sky.md).
