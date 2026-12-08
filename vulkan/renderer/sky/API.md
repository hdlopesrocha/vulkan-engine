# `vulkan/renderer/sky/` API

Public surface of the sky renderer: fullscreen sky pipelines, the shared sky uniform owner and the offscreen equirectangular sky probe.

## Classes

### `SkyRenderer` (`SkyRenderer.hpp`)

Fullscreen sky pass with procedural gradient/grid modes, clouds, atmosphere and the all-sky photograph; derives from `Renderer`.
- `explicit SkyRenderer()` — constructs an empty renderer; call `init()` before use.
- `~SkyRenderer()` — calls `cleanup(nullptr)`; GPU objects are released by the app's resource registry.
- `void init(VulkanApp* app)` — creates the fullscreen gradient and grid pipelines, loads the star map (`assets/textures/sky/milkyway.jpg`) and the lunar albedo/normal/surface maps (`assets/textures/sky/moon/`), with procedural/neutral fallbacks when missing.
- `void init(VulkanApp* app, SkySettings& skySettings, VkDescriptorSet descriptorSet)` — creates (or rewires) the internal `SkySphere` uniform owner for the given descriptor set; no sky-sphere geometry is built.
- `void render(VulkanApp* app, VkCommandBuffer &cmd, VkDescriptorSet descriptorSet, SkySettings::Mode skyMode)` — draws the sky into the active rendering scope with the gradient or grid pipeline.
- `void renderOffscreen(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex, VkDescriptorSet descriptorSet, Buffer &uniformBuffer, const UniformObject &ubo)` — records the equirectangular sky probe into the target for `frameIndex`, updating `uniformBuffer` with a sky-specific `UniformObject` copy.
- `void update(VulkanApp* app)` — advances `SkySphere` animation/uniform state.
- `void cleanup(VulkanApp* app) override` — destroys the star map and the internal `SkySphere` and drops the tracked pipeline/module handles; `destroyStarMap(nullptr)` only clears handles because destruction is deferred by the app registry.
- `void createOffscreenTargets(VulkanApp* app)` — creates the per-frame 2048x1024 equirectangular color targets and builds the equirect pipeline.
- `void destroyOffscreenTargets(VulkanApp* app)` — destroys the offscreen targets, resets their tracked layouts and drops the equirect pipeline handles.
- `void setCloudSettings(CloudSettings* clouds)` — attaches cloud settings (shared sky UBO); forwarded to `SkySphere` when it exists.
- `void setAtmosphereSettings(AtmosphereSettings* atmosphere)` — attaches depth/height fog and scattering settings; the atmosphere block shares the sky UBO.
- `void setSnowSettings(weather::SnowSettings* snow)` — attaches the dynamic ground-snow block; shares the sky UBO (no extra binding).
- `void setCloudTime(float t)` — sets the cloud animation clock.
- `void setCloudWindDrift(const glm::vec2& drift)` — sets the host-integrated cloud wind drift in world metres.
- `void setCloudsEnabled(bool e)` — toggles cloud ray marching.
- `void setRaycastPixelSize(int px)` — sets the cloud ray-cast block size (one ray per NxN screen pixels).
- `VkImageView getSkyView(uint32_t frameIndex) const` — returns the offscreen sky color view for the slot, falling back to any allocated target, or `VK_NULL_HANDLE`.
- `Buffer getSkyUniformBuffer() const` — returns the sky uniform buffer (set 0 binding 6), or an empty `Buffer` before `SkySphere` exists.
- `VkImageView getStarMapView() const` — all-sky photo view bound at set 0 binding 29.
- `VkSampler getStarMapSampler() const` — sampler for the all-sky photo.
- `VkImageView getMoonAlbedoView() const` / `VkSampler getMoonAlbedoSampler() const` — lunar albedo map at binding 30.
- `VkImageView getMoonNormalView() const` / `VkSampler getMoonNormalSampler() const` — lunar normal map at binding 31.
- `VkImageView getMoonSurfaceView() const` / `VkSampler getMoonSurfaceSampler() const` — packed lunar surface (roughness/AO/height) at binding 32.
- `bool moonTexturesAvailable() const` — true when all three lunar maps loaded (not 1x1 fallbacks).
- `bool starMapAvailable() const` — true when a real photo (not the 1x1 fallback) is loaded.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `SkySettings::Mode` | `../../../weather/SkySettings.hpp` | `Gradient = 0`, `Grid = 1` | Selects the on-screen sky pipeline in `render()`. |

## Free functions

None declared in this folder.

## Contracts

- `cleanup()` must run while the device is valid and exactly once during teardown; `init()` must have created the on-screen pipelines, and `createOffscreenTargets()` the equirect pipeline, before the matching draw call.
- Sky color targets are indexed by frame in flight; `renderOffscreen()` returns without recording when the slot image or equirect pipeline is missing.
- Sky and cloud parameters share `SkyUniform` at set 0 binding 6; the all-sky photograph is binding 29 and the lunar albedo/normal/packed-surface maps are bindings 30/31/32. See [`../../ubo/SkyUniform.hpp`](../../ubo/SkyUniform.hpp) and [`../../resources/SkySphere.hpp`](../../resources/SkySphere.hpp).
- The offscreen probe is recorded on the sky queue and sampled by the composite and water/solid environment fallbacks; see [`README.md`](README.md), [`../solid/API.md`](../solid/API.md) and [`../../../docs/celestial-sky.md`](../../../docs/celestial-sky.md).
