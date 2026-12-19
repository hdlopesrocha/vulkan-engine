# `src/render/passes/debug/` API

Debug overlay renderers for octree visualization: wireframe chunk cubes and
SDF-sign leaf cubes, each with an offscreen color+depth path composited by the
post-process pass.

## Classes

### `DebugCubeRenderer` (`DebugCubeRenderer.hpp`) — public `Renderer`

Renders wireframe chunk cubes with per-cube color; also draws the octree
explorer's widget cubes directly into the solid scope.

- `struct CubeWithColor` — see the structs table.
- `explicit DebugCubeRenderer()` / `~DebugCubeRenderer()`
- `void init(VulkanApp* app)` — create the pipeline and load the grid texture.
- `void setCubes(const std::vector<CubeWithColor>& cubes)` — replace the cubes drawn this frame.
- `void setIndirectRenderer(IndirectRenderer* ir)` — point at the solid `IndirectRenderer` that performs the folded bbox cull.
- `void setCullFrame(uint32_t frame)` — select the cull slot as `frame % 3`; must match the upload frame.
- `void render(VulkanApp* app, VkCommandBuffer& cmd, VkDescriptorSet descriptorSet)` — draw the active cubes inside the caller's rendering scope.
- `static constexpr uint32_t BBOX_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT` — offscreen target count.
- `void createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height)` / `void destroyRenderTargets(VulkanApp* app)`
- `VkImageView getBboxColorView(uint32_t frameIndex) const` / `VkImageView getBboxDepthView(uint32_t frameIndex) const` — null for an out-of-range frame.
- `VkImage getBboxColorImage(uint32_t frameIndex) const` / `VkImage getBboxDepthImage(uint32_t frameIndex) const`
- `VkImageLayout getBboxColorLayout(uint32_t frameIndex) const` / `VkImageLayout getBboxDepthLayout(uint32_t frameIndex) const`
- `void setBboxColorLayout(uint32_t frameIndex, VkImageLayout l)` / `void setBboxDepthLayout(uint32_t frameIndex, VkImageLayout l)` — update the tracked layout after external transitions.
- `void renderToOffscreen(VulkanApp* app, VkCommandBuffer& cmd, VkDescriptorSet descriptorSet, uint32_t frameIdx, bool enabled)` — draw into the offscreen target; when `enabled` is false the target is cleared only.
- `void cleanup(VulkanApp* app) override`
- `void removeCubeForNode(NodeID id)` / `void clearCubes()` — scene-change hooks.
- `void renderOverlay(VulkanApp* app, VkCommandBuffer& cmd, VkDescriptorSet ds, const std::vector<CubeWithColor>& widgetCubes)` — draw the explorer's cubes inline.
- `void setEnabled(bool enabled)` / `bool isEnabled() const` — atomic collection gate; only the per-chunk subtree walk is gated, the draw still checks `Settings::showBoundingBoxes`.
- `void setBoundingBoxesForChunk(NodeID id, const std::vector<CubeWithColor>& cubes)` — replace one chunk's cached boxes; writes are dropped while disabled.
- `void registerBoundingBoxesToIndirect()` — upload the cached boxes and fold their AABBs into the solid renderer's cull; call outside a render pass before its `prepareCull`.
- `void clearBoundingBoxesToIndirect()` — drop the active bbox inputs.

### `DebugSDFRenderer` (`DebugSDFRenderer.hpp`) — public `Renderer`

Renders leaf-node cube faces colored by the sign and magnitude of their eight
SDF corner samples.

- `struct CubeSDF` — see the structs table.
- `DebugSDFRenderer()` / `~DebugSDFRenderer()`
- `void init(VulkanApp* app)`
- `void setIndirectRenderer(IndirectRenderer* ir)` — point at the solid `IndirectRenderer` owning the merged SDF cull.
- `void prepareCull(VkCommandBuffer cmd)` — upload the frame's per-cube SDF instance payload; call outside a render pass and before `render()`, with `setCullFrame()` already applied.
- `void render(VulkanApp* app, VkCommandBuffer& cmd, VkDescriptorSet descriptorSet, uint32_t frameIdx, bool enabled = true)` — draw from the terrain renderer's SDF output buffers.
- `void setCullFrame(uint32_t frame)` — select the cull slot as `frame % 3`.
- `void cleanup(VulkanApp* app) override`
- `static constexpr uint32_t SDF_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT`
- `void createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height)` / `void destroyRenderTargets(VulkanApp* app)`
- `VkImageView getSdfColorView(uint32_t frameIndex) const` / `VkImageView getSdfDepthView(uint32_t frameIndex) const`
- `VkImage getSdfColorImage(uint32_t frameIndex) const` / `VkImage getSdfDepthImage(uint32_t frameIndex) const`
- `VkImageLayout getSdfColorLayout(uint32_t frameIndex) const` / `VkImageLayout getSdfDepthLayout(uint32_t frameIndex) const`
- `void setSdfColorLayout(uint32_t frameIndex, VkImageLayout l)` / `void setSdfDepthLayout(uint32_t frameIndex, VkImageLayout l)`
- `void setEnabled(bool enabled)` / `bool isEnabled() const` — atomic collection gate; draw gating stays on `Settings::showSDFDebug`.
- `void updateCubesForChunk(NodeID nid, const std::vector<CubeSDF>& cubes)` — replace one chunk's cached SDF cubes; dropped while disabled.
- `void removeCubesForNode(NodeID id)` / `void clearCubes()`
- `void registerToIndirect()` — upload the cached cubes and fold their AABBs into the solid renderer's cull; requires `setIndirectRenderer()`, and runs outside a render pass before its `prepareCull`.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `DebugCubeRenderer::CubeWithColor` | `DebugCubeRenderer.hpp` | `BoundingBox cube`, `glm::vec3 color`, `float cellSize`, `int level`, `glm::vec3 base` | LoD metadata feeds the clipmap band gate in the folded bbox cull. |
| `DebugSDFRenderer::CubeSDF` | `DebugSDFRenderer.hpp` | `BoundingCube cube`, `std::array<float, 8> sdf`, `int brushIndex`, `float cellSize`, `int level`, `glm::vec3 base` | Corner samples drive sign/magnitude shading; LoD metadata feeds the SDF cull gate. |

## Free functions

None.

## Contracts

- **Cull ownership** — both renderers do not own a cull dispatch. `setIndirectRenderer()` must point them at the solid `IndirectRenderer`, whose `IndirectRenderer.comp` dispatch frustum-culls and compacts the bbox and SDF streams; the draw reads the resulting compact/count buffers.
- **Frame matching** — `setCullFrame()` must match the frame used for the upload so the draw reads the same cull slot. The cull output layout is triple-buffered (3 slots).
- **Collection vs draw** — `setEnabled()` gates only the per-chunk collection walk and retained records; the draw path still checks `Settings::showBoundingBoxes` / `Settings::showSDFDebug`, so toggling the gate never changes what is drawn.
- **Registration order** — `registerBoundingBoxesToIndirect()` / `registerToIndirect()` run on the main thread outside a render pass, before the solid renderer's `prepareCull`.
- **Targets** — offscreen color+depth pairs are per frame in flight and exposed by the getters; layouts are tracked by the setters when another pass transitions them. `createRenderTargets()` clears every slot color/depth pair to transparent black/depth 1.0 and leaves both in `SHADER_READ_ONLY_OPTIMAL`; `renderToOffscreen()`/`render()` clear their selected slot every submitted frame (including disabled clear-only frames).
- **Related API** — [`../API.md`](../API.md), [`../indirect/API.md`](../indirect/API.md), [`../post/API.md`](../post/API.md); overview in [`README.md`](README.md).
