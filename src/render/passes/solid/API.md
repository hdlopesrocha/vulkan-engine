# `src/render/passes/solid/` API

Public surface of the offscreen solid targets and the cull/upload resources shared with the vegetation and debug passes.

## Classes

### `SolidRenderer` (`SolidRenderer.hpp`)

Owns the per-frame solid color/depth images and the embedded `IndirectRenderer` used by the merged cull; derives from `Renderer`.
- `SolidRenderer()` — constructs the renderer with its embedded `IndirectRenderer`.
- `~SolidRenderer()` — destroys owned resources via `cleanup(nullptr)`.
- `void init()` — initializes the embedded `IndirectRenderer`.
- `void createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height)` — creates `MAX_FRAMES_IN_FLIGHT` color images in the swapchain format and `D32_SFLOAT` depth images at the requested size.
- `void destroyRenderTargets(VulkanApp* app)` — destroys the color/depth images and views.
- `void cleanup(VulkanApp* app) override` — destroys targets then cleans up the embedded `IndirectRenderer`; no-op when `app` is null.
- `IndirectRenderer& getIndirectRenderer()` — shared cull owner consumed by vegetation and debug renderers.
- `void setCmdState(CommandBufferState* state) override` — cascades the bind tracker to the embedded `IndirectRenderer`.
- `VkImageView getColorView(uint32_t frameIndex) const` — solid color view for `frameIndex % MAX_FRAMES_IN_FLIGHT`.
- `VkImage getColorImage(uint32_t frameIndex) const` — solid color image for the slot.
- `VkImageView getDepthView(uint32_t frameIndex) const` — solid depth view for the slot.
- `VkImage getDepthImage(uint32_t frameIndex) const` — solid depth image for the slot.
- `uint32_t getRenderWidth() const` / `uint32_t getRenderHeight() const` — target dimensions.
- `VkImageLayout getDepthLayout(uint32_t frameIndex) const` — tracked depth layout, or `VK_IMAGE_LAYOUT_UNDEFINED` when out of range.
- `void setDepthLayout(uint32_t frameIndex, VkImageLayout layout)` — updates the tracked depth layout; out-of-range slots are ignored.

## Structs and enums

None declared in this folder.

## Free functions

None declared in this folder.

## Contracts

- Targets are `VulkanApp::MAX_FRAMES_IN_FLIGHT` color images plus `D32_SFLOAT` depth images; both are sampled and must be transitioned back to `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL` after use. `setDepthLayout()` is the caller's way to keep that state visible to the next pass.
- The solid pass is recorded by `MyApp` into these targets; `OctreeRaymarchRenderer` writes terrain color/depth. `SolidRenderer` owns no terrain pipelines, vertex/index buffers or wireframe overlay.
- `getIndirectRenderer()` must outlive the vegetation/debug pointers configured with `setIndirectRenderer()`; the embedded renderer supplies the culling buffers those passes draw from.
- See [`README.md`](README.md), [`../indirect/README.md`](../indirect/README.md) and [`../vegetation/API.md`](../vegetation/API.md).
