# `vulkan/renderer/video/` API

Public surface of the video-material layer renderer and its offscreen color/depth targets.

## Classes

### `VideoRenderer` (`VideoRenderer.hpp`)

Draws octree geometry whose materials are `MaterialKind::Video` into its own offscreen targets for post-process blending, and ray-marches the three analytic VideoSphere and three VideoCube test shapes into the same targets; derives from `Renderer`.
- `static constexpr uint32_t VIDEO_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT`.
- `VideoRenderer()` / `~VideoRenderer() override` — constructs/destroys the renderer; teardown expects `cleanup(app)`.
- `void init(VulkanApp* app)` — initializes the embedded `IndirectRenderer` (pipelines are created separately by `createPipelines()`).
- `void createPipelines(VulkanApp* app)` — creates the raster video pipeline and the dedicated `VideoTestShape.frag`/`VideoTestCube.frag` raymarch pipelines (sharing a 48-byte push-constant layout), plus the descriptor resources.
- `void createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height)` — creates the per-frame color and depth images, starting both in `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL` when possible.
- `void destroyRenderTargets(VulkanApp* app)` — destroys the per-frame images.
- `void onSwapchainResized(VulkanApp* app, uint32_t width, uint32_t height)` — recreates the targets at the new size.
- `void cleanup(VulkanApp* app) override` — destroys the targets and cleans up the embedded `IndirectRenderer`; no-op when `app` is null.
- `void setVideoTexture(VulkanApp* app, VideoTextureService* service)` — binds the video texture array (set 1); `nullptr` keeps the 1x1 black dummy and clears the layer to "no video".
- `void setTestShape(VideoTestShapeKind kind, int materialIndex, int slot)` — configures the dedicated analytic pass from the active Test-scene shape. `kind` is `None`, `Sphere` or `Cube`; `materialIndex` is the reserved Normal-blended video material and `slot` its video-array layer. Disabled for `None` or negative indices.
- `void draw(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex, VkDescriptorSet sceneSet, const glm::mat4& viewProjection, const glm::vec3& cameraPos, float lodBias, int maxTargetLod)` — records cull, target clear, the visible raster draws, the optional test-shape raymarch draw and the transition back to `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`.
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
- The dedicated test-shape pass uses the shared `shaders/renderer/Fullscreen.vert`: `VideoTestShape.frag` intersects `F(p) = length(p - centre) - radius - H(dir(p))` and `VideoTestCube.frag` intersects `F(p) = sdBox(p - centre, halfExtent) - H(dir(p))`. Both anchor `H` to the undisplaced base surface, march it at a stable `log2(0.10 * textureSize)` LOD, derive the tangent-plane normal from the colour's queried screen-space mip and write colour plus the true hit depth. `VideoTestShapePushConstants` (`vulkan/pipeline/VideoTestShapePushConstants.hpp`) carries the viewport, centre/extent and slot/material; colour and height share the material Spatial Scale. The pass runs after the raster draws; TestScene's VideoSphere/VideoCube entries stamp no octree geometry, so it is their only draw.
- `draw()` leaves both targets in `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`; `cleanup()` must run while the device is valid.
- See [`README.md`](README.md), [`../post/README.md`](../post/README.md), [`../../../services/README.md`](../../../services/README.md) and [`../../../docs/videos.md`](../../../docs/videos.md).
