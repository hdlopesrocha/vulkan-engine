# `src/render/passes/volumetric/` API

### `VolumetricSunlightRenderer` (`VolumetricSunlightRenderer.hpp`) — public `Renderer`

Owns the shadow-aware volumetric sunlight pass, its pipeline/descriptors,
per-frame UBOs and per-frame-in-flight output/history targets.

- `static constexpr uint32_t FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT`
- `VolumetricSunlightRenderer()` / `~VolumetricSunlightRenderer() override`
- `void init(VulkanApp* app, uint32_t solidWidth, uint32_t solidHeight, VkDescriptorSetLayout octreeSetLayout, const std::array<VkImageView, FRAMES>& depthViews)` — create the set-3 layout/pool/sets, sampler, per-frame `VolumetricSunlightUniform` UBOs, zeroed visibility dummy SSBOs, pipeline layout (scene, shared empty set 1, octree and volumetric sets with a 72-byte push range) and the two-attachment `RGBA16F` + `R32F` pipeline, then create initial scaled targets at `resolutionScale = 0.5` and write per-slot descriptors. Failure logs once and leaves `ready() == false`.
- `void cleanup(VulkanApp* app) override` — destroy targets, UBOs and dummy buffer and clear handles (VulkanResourceManager owns created layouts/pools/pipelines/sampler).
- `void recreateTargets(VulkanApp* app, uint32_t solidWidth, uint32_t solidHeight, float resolutionScale, const std::array<VkImageView, FRAMES>& depthViews)` — clamp scale to 0.25..1.0, recreate scaled targets, rewrite descriptors and reset history. Caller must ensure the device is idle.
- `void onSwapchainResized(VulkanApp* app, uint32_t solidWidth, uint32_t solidHeight, const std::array<VkImageView, FRAMES>& depthViews)` — recreate at the current scale.
- `float resolutionScale() const` / `uint32_t width() const` / `uint32_t height() const` / `bool ready() const`
- `void prepareFrame(VulkanApp* app, uint32_t frameIndex, const VolumetricSunlightSettings& settings, const glm::mat4& viewProjection, const glm::vec3& viewPosition, const glm::vec3& sunDirection, const glm::vec3& sunColor, float dayFactor)` — sanitize settings, update temporal history state/sun-motion decay/reset rules, pack and upload the slot's `VolumetricSunlightUniform`, set the active flag. Disabled/unready frames deactivate the pass and clear history state.
- `bool recordPass(VkCommandBuffer cmd, uint32_t frameIndex, uint32_t solidWidth, uint32_t solidHeight, VkDescriptorSet mainSet, OctreeRaymarchRenderer& octree)` — publish the slot's targets to colour-attachment layout, record the full-screen draw with the octree auxiliary push block, binding set 0 (`mainSet`) and sets 2..3 (octree and renderer-owned) while leaving the statically unused set 1 unbound, transition output/history images back to shader-read layout, and publish history availability. Returns false and clears active/history state if the pipeline, descriptors or octree revision are unavailable.
- `VkImageView outputView(uint32_t frameIndex) const` — current slot's `RGBA16F` colour view (RGB linear in-scatter, A luminance transmittance; debug views write diagnostic colour).
- `bool isActive() const` / `void resetHistory()` — read the prepared/recorded activity flag; request a temporal history reset.

## Contracts

- `set 3` layout bindings: 0 scene depth sampler (`D32_SFLOAT`), 1 previous history colour sampler (`RGBA16F`), 2 previous history depth sampler (`R32F`), 3/4 readonly storage-buffer dummies (`RayVisibility` declarations), 5 `VolumetricSunlightUniform` UBO.
- Set 0 is the scene layout, set 1 a shared empty descriptor-set layout (statically unused by `VolumetricSunlight.frag.spv`, which references only sets `{0, 2, 3}`, and left unbound at draw time), set 2 the octree table layout. The pass never writes the ray-visibility map (`pc.visibilityFlags = 0`).
- Targets per slot: `R16G16B16A16_SFLOAT` colour/history and `R32_SFLOAT` history depth, both `COLOR_ATTACHMENT_BIT | SAMPLED_BIT`; slot `i` samples slot `(i + FRAMES - 1) % FRAMES` as history.
- Related: [`../../../world/weather/API.md`](../../../world/weather/API.md) (`VolumetricSunlightSettings`), [`../../gpu/ubo/API.md`](../../gpu/ubo/API.md) (`VolumetricSunlightUniform`), [`../../passes/post/API.md`](../post/API.md), [`../../passes/octree/API.md`](../octree/API.md).
