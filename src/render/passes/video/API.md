# `src/render/passes/video/` API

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
- `void setVideoTexture(VulkanApp* app, VideoTextureService* service)` — binds the video texture array (set 1); `nullptr` keeps the 1x1 black dummy, so the pass (when a shape is active) draws against black rather than a real clip.
- `void setTestShape(VideoTestShapeKind kind, int materialIndex, int slot, const glm::vec3& center = glm::vec3(0.0f), float extent = 40.0f)` — configures the analytic pass. `kind` is `None`, `Sphere` or `Cube`; `materialIndex` is the video material's logical index and `slot` the **physical video-array layer to sample** (`VideoTextureService::sampleLayer()`); `center`/`extent` are the sphere centre/radius or cube centre/half extent. Disabled for `None`, negative indices or non-positive extent.
- `bool hasActiveShape() const` — true only while `setTestShape()` has an enabled shape. `MyApp` records the pass only in that case; when false, the full-resolution clear, the target transitions and the draw are skipped.
- `void draw(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex, VkDescriptorSet sceneSet)` — clears the target, binds the active displaced-shape pipeline and records one fullscreen triangle, then transitions back to `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`. Only call it while `hasActiveShape()` is true.
- `VkImageView colorView(uint32_t frameIndex) const` / `VkImageView depthView(uint32_t frameIndex) const` — per-frame target views, `VK_NULL_HANDLE` when out of range.
- `VkImageView dummyColorView() const` — the 1×1 black, alpha-0 layer kept in `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`, used for both composite video inputs while `hasActiveShape()` is false (alpha 0 decodes as "no video"). Valid after `createPipelines()`/`setVideoTexture()` created the descriptor set.

### `VideoTextureService` (`VideoTextureService.hpp`)

Dedicated video texture array, decode workers and upload ring (see [`../../../docs/specs/videos.md`](../../../docs/specs/videos.md)).
- `void update(float dt)` — advances clips and pumps async requests/uploads; in deterministic mode it synchronously decodes, uploads, waits the upload fence, retires the upload command buffer and publishes the ring layer for the current fixed step.
- `void beginDeterministicPlayback()` — stops async worker requests, waits for prior GPU work, resets every clip clock/ring to 0, saves the live clock/playing/looping/rate state and switches `update(dt)` to deterministic software decode/upload.
- `void endDeterministicPlayback()` — restores saved playback state/clocks, clears decoded materialization state and re-arms one async request per visible clip; no-op outside deterministic mode or without FFmpeg.

## Structs and enums

`VideoTestShapeKind { None, Sphere, Cube }` selects the active analytic displaced shape.

## Free functions

None declared in this folder.

## Contracts

- Pass order is solid -> water -> video; the layer must be composited by `PostProcessRenderer`, because a forward draw cannot read the destination it blends with.
- The color target stores material albedo in RGB and the blend mode in alpha as `(mode + 1) / 32`, with `0` meaning "no video"; the composite decodes it and applies the blend mode from `../../../shaders/includes/BlendModes.glsl`.
- All video shapes use the analytic-SDF true-displacement path: `VideoTestShape.frag` intersects `F(p) = length(p - centre) - radius - H(dir(p))` and `VideoTestCube.frag` intersects `F(p) = sdBox(p - centre, halfExtent) - H(dir(p))`. Both anchor `H` to the undisplaced base surface, march it at a stable `log2(0.10 * textureSize)` LOD, derive the tangent-plane normal from the colour's queried screen-space mip and write colour plus the true hit depth. `VideoTestShapePushConstants` carries the viewport, centre/extent and physical layer/material; colour and height share the material Spatial Scale.
- The original `VideoCube` uses the cube pipeline with half extent 64, centre at the origin, physical ring layer selected from logical video slot 0 and its Screen-blended material; `VideoCube1/2/3` use half extent 40 and their reserved Normal-blended materials. The Test scene stamps no octree geometry for any video shape, so this pass is their only draw.
- `draw()` leaves both targets in `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`; `cleanup()` must run while the device is valid.
- Visibility gating (R2): `MyApp` records `draw()` only while `hasActiveShape()` is true. With no active shape the pass is skipped entirely (no clear, no transitions, no draw), its profiler slot is reset without timestamps (bench reports `video=0`) and the composite binds `dummyColorView()` for both video inputs, so a target left over from a previous scene can never reach the composite. The skipped frame leaves the real targets in their last tracked layouts, which is what the next active frame transitions from.
- See [`README.md`](README.md), [`../post/README.md`](../post/README.md), [`../../../services/README.md`](../../../services/README.md) and [`../../../docs/specs/videos.md`](../../../docs/specs/videos.md).
