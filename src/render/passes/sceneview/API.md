# `src/render/passes/sceneview/` API

Per-scene-window render path: a private octree terrain march plus a sky-filling
composite into per-view offscreen targets.

## Classes

### `SceneViewRenderer` (`SceneViewRenderer.hpp`)

Owns the per-view `OctreeRaymarchRenderer`, table revisions, three frame-slot
color/depth/final target sets, per-view set-0 copies and the sky composite
pipeline. Not a `Renderer` subclass; the scene-window manager calls it directly.

- `static constexpr uint32_t FRAMES = OctreeRaymarchRenderer::RAYMARCH_FRAMES`
- `SceneViewRenderer()` / `~SceneViewRenderer()` — default, non-owning of app/scene layout pointers.
- `SceneViewRenderer(const SceneViewRenderer&) = delete` / `SceneViewRenderer& operator=(const SceneViewRenderer&) = delete`
- `void init(VulkanApp* app, SceneDescriptorLayout* sceneLayout)` — build the per-view raymarch renderer, targets, set-0 copies and composite pipeline.
- `void resize(VulkanApp* app, uint32_t width, uint32_t height)` — recreate the per-view targets while the device is idle and call `raymarch_->onSwapchainResized(app, width, height)` so the per-pane hit-record and ray visibility buffers follow the pane size; the caller must republish the ImGui texture ids returned by `finalView()`. Awaits the device.
- `void refreshSceneBindings(VulkanApp* app)` — re-copy the static scene bindings from the application's main sets after texture arrays/material tables are rebuilt.
- `void setTable(std::shared_ptr<const OctreeRaymarchTable> table, uint64_t version)` — share an immutable CPU table revision with the pane and set its version; the caller keeps the table alive for every `uploadTable()` call.
- `void setProceduralShaderRequired(bool proceduralTrace, bool proceduralShade)` — forward the active procedural shader-variant request to the pane's private `OctreeRaymarchRenderer` (procedural pipelines are created lazily on first request).
- `void setStadiumCompactShader(bool enabled)` — forward the pane's scene-scope Football Stadium compact live-stadium request to the private `OctreeRaymarchRenderer` (selected only for RADV Mesa 25.2.8).
- `void setVehicleCompactFlatShader(bool enabled)` — forward the pane's Vehicle Lab compact flat automotive shading request to the private `OctreeRaymarchRenderer` (`OctreeRaymarchShadeFlatVehicle.frag.spv`).
- `void setCharacterCompactFlatShader(bool enabled)` — forward the pane's human/anatomy compact flat character shading request to the private `OctreeRaymarchRenderer` (`OctreeRaymarchShadeFlatCharacter.frag.spv`, full character field/hair retained, compact static background).
- `uint64_t tableVersion() const`
- `void uploadTable(uint32_t frameIndex)` — publish the CPU table into the frame slot; main thread, after the slot's fence wait, before `record()`.
- `uint32_t width() const` / `uint32_t height() const`
- `size_t maxNodes() const` — delegated to the private raymarch renderer (0 before init).
- `bool ready() const` — targets sized and per-view main sets allocated.
- `void writeFrameUbo(uint32_t frameIndex, const UniformObject& base, const glm::mat4& viewProjection, const glm::vec3& viewPosition)` — write the per-view camera UBO; the view projection/position override the base scene UBO.
- `void record(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex, VkImageView skyView, VkDescriptorSet brushSet)` — record terrain march then sky composite; call outside any dynamic-rendering scope. The brush set is forwarded only to the solid-shading entry of `OctreeRaymarchRenderer::drawShading()`; traversal, water shading and telemetry use their reduced descriptor bindings.
- `VkImageView finalView(uint32_t frameIndex) const`
- `VkSampler sampler() const`
- `void cleanup(VulkanApp* app)` — waits for the device, destroys the per-view images and registered objects.

## Structs and enums

| Type | Header | Fields | Notes |
|---|---|---|---|
| `SceneViewState` | `SceneViewState.hpp` | `const scene::SceneTab* tab`; `std::unique_ptr<SceneViewRenderer> renderer`; `std::array<ImTextureID, SceneViewRenderer::FRAMES> textures`; `targetW/H`, `desiredW/H`, `desiredSince`, `tableReady`, `sourceTableVersion` | One pane of the scene-window workspace; the app owns the vector of these. |

The private `SceneViewRenderer::TargetSet` is an implementation detail.

## Free functions

None.

## Contracts

- **Lifetime** — create on the main thread, call `resize()` after the source scene descriptor sets exist, `uploadTable()` when the CPU table changes, then `record()` per frame from the async scene-view command buffer. `cleanup()` waits for the device because it destroys per-view images.
- **Descriptor redirection** — the per-view set-0 copies duplicate the application's static scene bindings (including the material-mixing tables at 14–18, brush map at 28, surface-mapping tables at 42–44, procedural profile/Lab tables at 45/46, Surface Effects buffers at 47/48 and Phase 9 atmosphere LUTs 49/50) and redirect only binding 0 (main UBO). Removed global bindings 10 (water render UBO) and 19/20 (SSR colour/depth) are neither copied nor rewritten. The per-view pool reserves enough storage-buffer descriptors for all three frame sets. `refreshSceneBindings()` must follow any texture-array or material-table rebuild; it performs no target-image descriptor rewrites. `createMainDescriptorSets()` copies bindings `{1,2,3,5,6,7,12..18,27,28,42..50}` (including 49/50).
- **Resize** — `resize()` recreates targets and invalidates the previously returned `finalView()` ids; the caller must republish them to the UI.
- **Isolation** — each view has its own terrain table, UBO, descriptor copies and targets, so multiple visible windows can march in one frame; the main single-scene post-process chain is untouched.
- **Related API** — [`../API.md`](../API.md), [`../octree/API.md`](../octree/API.md), [`../sceneview/README.md`](README.md); design notes in [`../../../docs/specs/scene-windows.md`](../../../docs/specs/scene-windows.md).
