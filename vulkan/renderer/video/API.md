# `vulkan/renderer/video/` API

Public surface of the video-material layer renderer and its offscreen color/depth targets.

## Classes

### `VideoRenderer` (`VideoRenderer.hpp`)

Draws octree geometry whose materials are `MaterialKind::Video` into its own offscreen targets for post-process blending; derives from `Renderer`.
- `static constexpr uint32_t VIDEO_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT`.
- `VideoRenderer()` / `~VideoRenderer() override` — constructs/destroys the renderer; teardown expects `cleanup(app)`.
- `void init(VulkanApp* app)` — initializes the embedded `IndirectRenderer` (pipelines are created separately by `createPipelines()`).
- `void createPipelines(VulkanApp* app)` — creates the video pipeline, layout and descriptor resources.
- `void createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height)` — creates the per-frame color and depth images, starting both in `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL` when possible.
- `void destroyRenderTargets(VulkanApp* app)` — destroys the per-frame images.
- `void onSwapchainResized(VulkanApp* app, uint32_t width, uint32_t height)` — recreates the targets at the new size.
- `void cleanup(VulkanApp* app) override` — destroys the targets and cleans up the embedded `IndirectRenderer`; no-op when `app` is null.
- `void setVideoTexture(VulkanApp* app, VideoTextureService* service)` — binds the video texture array (set 1); `nullptr` keeps the 1x1 black dummy and clears the layer to "no video".
- `void draw(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex, VkDescriptorSet sceneSet, const glm::mat4& viewProjection, const glm::vec3& cameraPos, float lodBias, int maxTargetLod)` — records cull, target clear, visible draws and the transition back to `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`.
- `IndirectRenderer& getIndirectRenderer()` — embedded cull/draw owner.
- `VkImageView colorView(uint32_t frameIndex) const` / `VkImageView depthView(uint32_t frameIndex) const` — per-frame target views, `VK_NULL_HANDLE` when out of range.

## Structs and enums

None declared in this folder.

## Free functions

None declared in this folder.

## Contracts

- Pass order is solid → water → video; the layer must be composited by `PostProcessRenderer`, because a forward draw cannot read the destination it blends with.
- The color target stores material albedo in RGB and the blend mode in alpha as `(mode + 1) / 32`, with `0` meaning "no video"; the composite decodes it and applies the blend mode from `../../../shaders/includes/BlendModes.glsl`.
- Geometry uses the standard octree mesh format and the non-tessellated solid vertex stage; set 1 carries the video texture array (sampled through the material's `textureIndex`) and the derived map array. Only its roughness channel feeds lighting; the Albedo-derived height field (packed `videoBump*` Material parameters edited in the Video Textures widget) is ray-marched in the fragment stage for geometric displacement/depth and is the sole source of additional normal variation.
- `draw()` leaves both targets in `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`; `cleanup()` must run while the device is valid.
- See [`README.md`](README.md), [`../post/README.md`](../post/README.md), [`../../../services/README.md`](../../../services/README.md) and [`../../../docs/videos.md`](../../../docs/videos.md).
