# `src/render/passes/water/` API

Public surface of the water parameter service and the ray-marched droplet billboard renderer.

## Classes

### `WaterRenderer` (`WaterRenderer.hpp`)

Parameter service for the raymarched water shading: owns per-layer `WaterParams` uploads; derives from `Renderer`.
- `WaterRenderer()` / `~WaterRenderer()` — constructs/destroys the service (no pass resources).
- `void init(VulkanApp* app, Buffer& waterParamsBuffer, const std::vector<WaterSettings>& waterParams, uint32_t layerCount)` — stores the scene-owned per-layer params buffer, uploads the supplied layers and creates the dummy 1x1 view.
- `void cleanup(VulkanApp* app) override` — releases the dummy view/image.
- `void updateGPUParamsForLayer(uint32_t layer, const WaterSettings& params)` — converts and writes one layer's `WaterParams` into the SSBO; ignored when the layer or buffer is invalid.
- `void updateMusicAudio(float amplitude, float bass, float mid, float high, float beat, bool enabled)` — writes the music-reactive audio block into every layer for `MUSIC_REACTIVE_WATER`; values are clamped to `[0,1]` and zeroed when disabled.
- `VkImageView getDummyWaterColorView() const` — zeroed 1x1 color view for the composite's unused water input.
- `VkImageView getWaterDepthView(uint32_t) const` / `VkImageView getWaterGeomDepthView(uint32_t) const` — historical accessors that return the dummy view.
- `VkImage getWaterGeomDepthImage(uint32_t) const` — historical accessor that returns the dummy image.
- `VkImageLayout getWaterGeomDepthLayout(uint32_t) const` — always `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`.
- `void setWaterGeomDepthLayout(uint32_t, VkImageLayout)` — no-op kept for signature compatibility.
- `void createRenderTargets(VulkanApp*, uint32_t, uint32_t)` / `void destroyRenderTargets(VulkanApp*)` — no-ops; there is no water offscreen target pair.

### `WaterParamsPacking` (`WaterParamsPacking.hpp`)

Vulkan-free CPU packing helper used by `WaterRenderer::updateGPUParamsForLayer` and standalone tests.
- `static WaterParams pack(const WaterSettings& settings)` — packs one layer into the 69-`vec4` (1104 B) `WaterParams` record (legacy + profile/flow/quality, 4 spectral band pairs, shoreline, surface, foam, optics, weather response).
- `static void convertPeriodsToScales(WaterParams& gpu)` — converts authored periods to shader spatial scales exactly once (`params2.y`, `waveComponent1.x`, `waveComponent2.x`, `foamNoise.x`); keeps `waveMask.x` (`shoreWaveFade`) in metres (fixing the legacy inversion bug).

### `DropletRenderer` (`DropletRenderer.hpp`)

Ray-marched water-droplet billboards drawn inside the solid color pass; not a `Renderer` subclass.
- `void init(VulkanApp* app)` — creates the pipeline, set-1 layout, pool, sampler and descriptor sets through `VulkanResourceManager`; idempotent (returns when the pipeline already exists).
- `void destroy(VulkanApp* app)` — drops the tracked handles and descriptor slots; the underlying pipeline, layout, pool and sampler are reclaimed by `VulkanResourceManager`.
- `bool draw(VkCommandBuffer cmd, uint32_t frameIndex, VkDescriptorSet mainSet, VkBuffer dropletState, uint32_t count, float radiusScale, float ior, float debugMode, VkImageView skyView)` — records one 6-vertex billboard instanced over `count` droplets; returns false and records nothing when the pipeline, state buffer, count, sky view or main set is missing.
- `bool ready() const` — true once the pipeline exists.

## Structs and enums

None declared in this folder. `WaterSettings` comes from [`../../../types/WaterSettings.hpp`](../../../types/WaterSettings.hpp); `WaterParams` from [`../../ssbo/WaterParams.hpp`](../../ssbo/WaterParams.hpp).

## Free functions

None declared in this folder.

## Contracts

- There is no water geometry pass: water is shaded by `OctreeRaymarchRenderer` inside the solid color/depth targets. `WaterRenderer` only feeds the `WaterParams` SSBO (set 0 binding 7); the former shared `WaterRenderUBO` binding 10 is retired.
- `WaterRenderer::init()` uploads `min(waterParams.size(), layerCount)` layers; `updateGPUParamsForLayer()` is the live-edit path used by the water widget and `updateMusicAudio()` updates all layers in place.
- `DropletRenderer::draw()` requires an active solid rendering scope after solid geometry, with depth test on and depth write off; set 0 is the shared scene set, set 1 is owned by this renderer (binding 0 droplet state SSBO, binding 1 sky/environment texture), push constant `vec4(particleCount, radiusScale, ior, debugMode)`.
- The droplet simulation is independent of this pass; `draw()` only presents the state buffer and never advances it.
- See [`README.md`](README.md), [`../solid/API.md`](../solid/API.md), [`../../ssbo/WaterParams.hpp`](../../ssbo/WaterParams.hpp) and [`../../../docs/specs/water_droplets.md`](../../../docs/specs/water_droplets.md).

Rain-driven ripples and lightning specular/reflection on existing water layers are implemented in `shaders/includes/octree/RaymarchShadeBody.glsl` and `RaymarchWaterReflection.glsl` using `waterLayerRainRipple()` / `lightningWaterSpecular()` / `lightningSkyRadiance()` from `shaders/includes/weather/SurfaceWater.glsl` and `Lightning.glsl`.
