# `vulkan/renderer/video/` API

Public surface of the video-material layer renderer and its offscreen color/depth targets.

## Classes

### `VideoRenderer` (`VideoRenderer.hpp`)

Draws every video shape as an analytic-SDF true-displacement surface into its own offscreen targets for post-process blending; derives from `Renderer`. There is no raster video mesh, indirect cull or base-depth fallback.
- `static constexpr uint32_t VIDEO_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT`.
- `VideoRenderer()` / `~VideoRenderer() override` — constructs/destroys the renderer; teardown expects `cleanup(app)`.
- `void init(VulkanApp* app)` — retained for the renderer lifecycle; pipelines are created separately by `createPipelines()`.
- `void createPipelines(VulkanApp* app)` — creates the `VideoTestShape.frag`/`VideoTestCube.frag` raymarch pipelines (sharing a 48-byte push-constant layout) and the descriptor resources.
- `void createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height)` — creates the per-frame color and depth images, starting both in `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL` when possible.
- `void destroyRenderTargets(VulkanApp* app)` — destroys the per-frame images.
- `void onSwapchainResized(VulkanApp* app, uint32_t width, uint32_t height)` — recreates the targets at the new size.
- `void cleanup(VulkanApp* app) override` — destroys the targets; no-op when `app` is null.
- `void setVideoTexture(VulkanApp* app, VideoTextureService* service)` — binds the video texture array (set 1); `nullptr` keeps the 1x1 black dummy and clears the layer to "no video".
- `void setTestShape(VideoTestShapeKind kind, int materialIndex, int slot, const glm::vec3& center = glm::vec3(0.0f), float extent = 40.0f)` — configures the analytic pass. `kind` is `None`, `Sphere` or `Cube`; `materialIndex` is the video material and `slot` its video-array layer; `center`/`extent` are the sphere centre/radius or cube centre/half extent. Disabled for `None`, negative indices or non-positive extent.
- `void draw(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex, VkDescriptorSet sceneSet)` — clears the target, binds the active displaced-shape pipeline and records one fullscreen triangle, then transitions back to `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`.
- `VkImageView colorView(uint32_t frameIndex) const` / `VkImageView depthView(uint32_t frameIndex) const` — per-frame target views, `VK_NULL_HANDLE` when out of range.

## Structs and enums

`VideoTestShapeKind { None, Sphere, Cube }` selects the active analytic displaced shape.

## Free functions

None declared in this folder.

## Contracts

- Pass order is solid -> water -> video; the layer must be composited by `PostProcessRenderer`, because a forward draw cannot read the destination it blends with.
- The color target stores material albedo in RGB and the blend mode in alpha as `(mode + 1) / 32`, with `0` meaning "no video"; the composite decodes it and applies the blend mode from `../../../shaders/includes/BlendModes.glsl`.
- All video shapes use the analytic-SDF true-displacement path: `VideoTestShape.frag` intersects `F(p) = length(p - centre) - radius - H(dir(p))` and `VideoTestCube.frag` intersects `F(p) = sdBox(p - centre, halfExtent) - H(dir(p))`. Both anchor `H` to the undisplaced base surface, march it at a stable `log2(0.10 * textureSize)` LOD, derive the tangent-plane normal from the colour's queried screen-space mip and write colour plus the true hit depth. `VideoTestShapePushConstants` carries the viewport, centre/extent and slot/material; colour and height share the material Spatial Scale.
- The original `VideoCube` uses the cube pipeline with half extent 64, centre at the origin, video slot 0 and its Screen-blended material; `VideoCube1/2/3` use half extent 40 and their reserved Normal-blended materials. The Test scene stamps no octree geometry for any video shape, so this pass is their only draw.
- `draw()` leaves both targets in `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`; `cleanup()` must run while the device is valid.
- See [`README.md`](README.md), [`../post/README.md`](../post/README.md), [`../../../services/README.md`](../../../services/README.md) and [`../../../docs/videos.md`](../../../docs/videos.md).
