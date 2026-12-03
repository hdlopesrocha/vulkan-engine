# `vulkan/renderer/tree/` API

Public surface of the far-distance tree impostor renderer: per-layer atlas upload and the instanced billboard draw inside the solid pass.

## Classes

### `TreeImpostorRenderer` (`TreeImpostorRenderer.hpp`)

Uploads each tree layer's CPU impostor atlas once and draws it as instanced billboards; derives from `Renderer`.
- `TreeImpostorRenderer() = default` / `~TreeImpostorRenderer() override = default` — no owned GPU state outside the tracked assets.
- `void cleanup(VulkanApp* app) override` — releases the pipeline, quad buffers and every uploaded asset.
- `void setLayerImpostor(VulkanApp* app, Layer::Id layer, std::shared_ptr<const LayerImpostor> impostor, bool enabled)` — publishes or replaces one layer's asset; a null asset or invalid atlas clears the layer.
- `void clearLayerImpostor(VulkanApp* app, Layer::Id layer)` — removes one layer's asset.
- `void clearAll(VulkanApp* app)` — drops every uploaded asset while keeping the pipeline alive.
- `void retainLayers(VulkanApp* app, const std::vector<Layer::Id>& live)` — drops assets whose layer is no longer in `live`.
- `bool hasContent() const` — true when at least one enabled asset carries instances.
- `float nearestDistance(const glm::vec3& cameraPos) const` — nearest instance distance to `cameraPos`, ignoring disabled assets; `+infinity` when no instanced impostor exists.
- `void draw(VulkanApp* app, VkCommandBuffer commandBuffer, uint32_t frameIndex, VkDescriptorSet mainSet, float impostorDistance)` — records the billboards into an already-begun solid color+depth scope; instances closer than `impostorDistance` are culled in the vertex shader.

## Structs and enums

None declared in this folder. `Layer::Id` and `LayerImpostor` come from [`../../../utils/Layer.hpp`](../../../utils/Layer.hpp) and [`../../../utils/LayerImpostor.hpp`](../../../utils/LayerImpostor.hpp).

## Free functions

None declared in this folder.

## Contracts

- `setLayerImpostor()`/`clearLayerImpostor()`/`clearAll()`/`retainLayers()` are main-thread operations and must run outside frame recording; call `clearAll()` after a device wait when scene content is replaced.
- `draw()` requires an active solid color+depth dynamic-rendering scope and the shared scene descriptor set (`mainSet`); it issues one instanced quad draw per asset and no per-tree indirect draw.
- Assets keep their atlas image, sampler and descriptor set until replaced or removed; `cleanup()` must run while the device is valid.
- See [`README.md`](README.md), [`../solid/API.md`](../solid/API.md) and [`../../../docs/procedural_tree.md`](../../../docs/procedural_tree.md).
