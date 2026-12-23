# `src/render/passes/tree/` API

Public surface of the far-distance tree impostor renderer: per-layer albedo/shading atlas upload, the instanced billboard draw inside the solid pass, and the read-only inspection/wind controls used by the Impostor widget.

## Classes

### `TreeImpostorRenderer` (`TreeImpostorRenderer.hpp`)

Uploads each tree layer's CPU impostor atlases (unlit albedo + premultiplied mip chain, plus the packed shading atlas) once and draws them as instanced billboards; derives from `Renderer`.
- `using LayerNameResolver = std::function<std::string(Layer::Id)>` — display-name callback used by `layerLabel()`.
- `TreeImpostorRenderer() = default` / `~TreeImpostorRenderer() override = default` — no owned GPU state outside the tracked assets.
- `void cleanup(VulkanApp* app) override` — releases the pipeline, quad buffers and every uploaded asset.
- `void setLayerImpostor(VulkanApp* app, Layer::Id layer, std::shared_ptr<const LayerImpostor> impostor, bool impostorEnabled, bool renderEnabled)` — publishes or replaces one layer's asset; a null asset or invalid atlas clears the layer. `impostorEnabled` gates the draw and `renderEnabled` selects the distance mode: Render off marks the asset as a full impostor (near-zero cull distance, billboards at every distance), Render on keeps the normal hand-off cull.
- `void clearAll(VulkanApp* app)` — drops every uploaded asset while keeping the pipeline alive.
- `void retainLayers(VulkanApp* app, const std::vector<Layer::Id>& live)` — drops assets whose layer is no longer in `live`.
- `bool hasContent() const` — true when at least one enabled asset carries instances.
- `std::vector<Layer::Id> treeLayers() const` — every layer with an uploaded atlas, in publish order. Disabled assets stay listed so a widget can preview a family that is currently culled.
- `bool hasTreeImpostor(Layer::Id layer) const` — true when the layer owns an uploaded atlas with instances.
- `VkDescriptorSet getAtlasImGuiDescSet(Layer::Id layer) const` — dedicated ImGui backend descriptor set (`ImGui_ImplVulkan_AddTexture`, one-binding `SAMPLED_IMAGE` layout) wrapping the layer's albedo atlas, suitable for `ImGui::Image` / `ImDrawList::AddImageQuad`. This is separate from the asset's two-binding render descriptor set (`asset.descSet`), which stays bound by `draw()`; `VK_NULL_HANDLE` when absent.
- `void setLayerNameResolver(LayerNameResolver resolver)` — optional display-name source; an empty callback falls back to `layerLabel()`'s built-in name.
- `std::string layerLabel(Layer::Id layer) const` — resolver name, or `"Tree layer <id>"`.
- `void setWind(const glm::vec2& directionXZ, float strength)` — conservative renderer-wide billboard sway pushed as a constant; direction is normalized, strength clamped to `[0, 1]`, `0` disables the motion.
- `glm::vec2 windDirection() const` / `float windStrength() const` — current wind state.
- `void draw(VulkanApp* app, VkCommandBuffer commandBuffer, uint32_t frameIndex, VkDescriptorSet mainSet, float impostorDistance)` — records the billboards into an already-begun solid color+depth scope. It pushes the effective near-cull distance per asset: the asset's baked distance when set, otherwise `impostorDistance`, or a near-zero epsilon for a full-impostor asset (Render off, Impostor on) so instances are not culled near the camera. A zero `impostorDistance` still skips normal hand-off assets, but a full-impostor layer draws because its gate is the explicit Impostor toggle.

## Structs and enums

None declared in this folder. `Layer::Id`, `LayerImpostor` and `LayerImpostorInstance` come from [`../../../utils/Layer.hpp`](../../../utils/Layer.hpp), [`../../../utils/LayerImpostor.hpp`](../../../utils/LayerImpostor.hpp) and [`../../../utils/LayerImpostorInstance.hpp`](../../../utils/LayerImpostorInstance.hpp).

## Free functions

None declared in this folder.

## Contracts

- `setLayerImpostor()`/`clearAll()`/`retainLayers()` are main-thread operations and must run outside frame recording; call `clearAll()` after a device wait when scene content is replaced.
- The uploaded albedo image carries the CPU mip chain when `LayerImpostor::hasMipChain()` is true (12 levels for the tree atlas); a base-only asset still uploads as one level. Sampling uses linear min/mag/mip filtering, and the CPU chain is premultiplied so transparent leaf texels do not darken minified colour.
- The shading atlas (`LayerImpostor::normalAtlas`) is uploaded at level 0 only and bound at set 1 binding 1. A missing/legacy shading atlas is replaced by a neutral view-facing normal so the pipeline always has both bindings. Its RG channels are an octahedral tree-space normal, B is the foliage mask and A is the baked AO.
- `draw()` requires an active solid color+depth dynamic-rendering scope and the shared scene descriptor set (`mainSet`); it issues one instanced quad draw per asset and no per-tree indirect draw.
- The vertex stage culls instances closer than the per-asset hand-off distance (or `impostorDistance` when the asset leaves its own distance at 0) and farther than 20 km; a full-impostor asset receives a near-zero hand-off and is therefore drawn at every distance. The column blend uses the tree's stamp yaw (`cameraYaw + yaw`) so the billboard shows the same side as the SDF tree, and the pitch rows include the 90-degree top-down canopy. The quad is camera-facing (world up projected onto the view plane), so it stands upright for horizontal views and lies flat overhead. Wind sway only affects upper quad vertices and is scaled by the instance `sway` (0 for static landmarks), so the trunk/bridge base and the cull distance are unchanged.
- Assets keep both atlas images, the shared sampler, the two-binding render descriptor set and the dedicated ImGui descriptor set until replaced or removed; `destroyAsset()` releases the ImGui set via `ImGui_ImplVulkan_RemoveTexture` before destroying the asset's pool, sampler, views and images, and `cleanup()` must run while the device and ImGui backend are valid.
- The inspection accessors are read-only snapshots and must be called on the main thread while the asset is alive. The integrator wires `setTreeImpostorRenderer()` on `ImpostorWidget` and may call `setLayerNameResolver()` once.
- See [`README.md`](README.md), [`../solid/API.md`](../solid/API.md) and [`../../../docs/specs/procedural_tree.md`](../../../docs/specs/procedural_tree.md).
