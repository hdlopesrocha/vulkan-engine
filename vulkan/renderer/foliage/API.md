# `vulkan/renderer/foliage/` API

Instanced alpha-cutout leaf cards for procedural trees.

## Classes

### `FoliageRenderer` (`FoliageRenderer.hpp`) — public `Renderer`

Owns the three leaf-atlas arrays, sampler, set-1 descriptor set, instanced quad
pipeline, one shared local-space card set per tree model and one compact
transform per tree instance.
- `FoliageRenderer() = default` / `~FoliageRenderer() override = default` — no GPU state in the destructor.
- `bool init(VulkanApp* app)` — loads `assets/textures/foliage/atlas/leaf_atlas_{color,normal,params}.png`, splits the six populated 512 px cells into 2D-array layers with full mip chains, creates the sampler, descriptor set, pipeline and quad; returns false and leaves the renderer clean on failure.
- `void cleanup(VulkanApp* app) override` — releases the shared card and tree buffers, descriptor pool/set/layout, sampler, atlas images/views, pipeline/layout and quad buffers.
- `void setSettings(const foliage::FoliageSettings& settings)` — stores the renderer copy; `settings.windStrength` is a user multiplier applied on top of the ambient strength passed to `update()`.
- `const foliage::FoliageSettings& settings() const` — current renderer copy.
- `struct CardLayer { std::span<const foliage::FoliageInstance> cards; std::span<const Transformation> trees; }` — one model's shared card set (local tree space) and the tree transforms that reuse it.
- `bool setForest(VulkanApp* app, std::span<const CardLayer> layers)` — copies each card set once and each tree transform once into two storage buffers; uploads are proportional to distinct models + trees, not cards × trees. Empty input clears.
- `void clearInstances(VulkanApp* app)` / `void clear(VulkanApp* app)` — drops the card/tree buffers, keeps atlas/pipeline.
- `void update(float timeSeconds, const glm::vec3& windDirection, float windStrength)` — stores the frame clock, normalizes the XZ wind direction and clamps the ambient strength; call before recording. `draw()` uses `windStrength * settings.windStrength`.
- `void draw(VulkanApp* app, VkCommandBuffer commandBuffer, uint32_t frameIndex, VkDescriptorSet mainSet)` — records the instanced draw into an active solid colour+depth scope using scene set 0; `frameIndex` is accepted for call symmetry and currently unused. Draws only `visibleInstanceCount()` cards.
- `bool ready() const` — pipeline, layout, descriptor set, quad buffers and `init()` are valid.
- `bool hasContent() const` / `uint32_t instanceCount() const` — total rendered card instances (`shared cards × trees` per layer).
- `void setVisibleInstanceCount(uint32_t count)` / `uint32_t visibleInstanceCount() const` — leading rendered card instances drawn this frame. `MyApp` trims the hidden forest tail to match the raymarch root visibility; `draw()` skips the draw entirely at 0.
- `uint32_t atlasPreviewWidth() const` / `uint32_t atlasPreviewHeight() const` — CPU colour-atlas preview size (normally 256x128, 64 px per cell).
- `glm::u8vec4 atlasPreviewPixel(uint32_t x, uint32_t y) const` — preview texel in sRGB bytes; out-of-range returns transparent black.

## GPU interface

Vertex binding 0 is the shared unit-quad template: 4 vertices of
`position.xy + uv` (16 B each = 64 B) plus 6 `uint32` indices (24 B), created
once per renderer. There is no per-card instance vertex stream. The shared
card set is a storage-buffer stream (`FoliageInstance` local-space data, 80 B
per card: `centerSize`, `axisXStiffness`, `axisYPhase`, `axisZCell`,
`tintFade`), and each tree is a 48 B transform (`position`, `scale`,
`rotation` quaternion). Both are uploaded once per layer/model in `setForest()`.
`axisZCell.w` is the packed atlas cell/rank; the vertex shader extracts cell and
rank and drops high ranks by projected card size.

Set 0 is the scene `UniformObject` UBO (`binding 0`). Set 1:

| Binding | Declaration |
|---|---|
| 0 | `sampler2DArray colorAtlas` |
| 1 | `sampler2DArray normalAtlas` |
| 2 | `sampler2DArray paramsAtlas` |
| 3 | `readonly buffer FoliageCards` |
| 4 | `readonly buffer FoliageTrees` |

Push constants (64 B, vertex + fragment): `vec4 wind` = `(time, windX, windZ,
strength)`, `vec4 flutter` = `(amplitude, frequency, branchSway, cullDistance)`,
`vec4 render` = `(alphaCutoff, 0, 0, 0)`, `uvec4 layer` = `(cardBase,
cardCount, treeBase, treeCount)`. `draw()` issues one indexed instanced draw per
shared card set, with `instanceCount = cardCount × treeCount`; the vertex shader
splits `gl_InstanceIndex` into card and tree indices and composes the world card
from the two streams.

## Integration

`MyApp::refreshTreeFoliageAssets()` builds one `CardLayer` per scene layer:
`cards` is the layer's shared template, `trees` is `LayerFoliage::transforms`.
`setForest()` uploads the concatenated card/tree buffers and replaces the whole
forest draw set; `draw()` records the per-model draws inside the solid
colour+depth scope after the tree impostors. No per-frame CPU expansion or
per-card card upload happens.

## Contracts

- `init()` and `setForest()` are main-thread, outside-frame-recording calls. `setForest()` destroys the previous buffers immediately; wait for the device to go idle if a prior frame can still read them.
- `draw()` requires an active solid colour+depth scope whose colour format is the swapchain format (the current solid target) and depth format `VK_FORMAT_D32_SFLOAT`.
- `atlasCell` is uploaded packed; the shader clamps it at 0, masks the cell out of the low three bits and clamps the cell to 0..5, so invalid cells never sample padding. A builder-side rank cap (`FoliageSettings::cardLod`) is applied to the shared template; `instanceCount()` is the reduced rendered-card count.
- The per-card LOD is evaluated in the vertex shader from the packed rank and the projected card height; the renderer does not reorder, sort or filter the shared card sets.
- The pipeline is two-sided (`VK_CULL_MODE_NONE`), depth test/write `LESS`, no blending. Alpha-to-coverage is intentionally omitted because the shared pipeline builder targets a single-sample attachment.
- `cleanup()` must run while the device is valid and may be called after a failed `init()`.
- See [README.md](README.md), [`../../../models/tree/foliage/API.md`](../../../models/tree/foliage/API.md) and [`../../../shaders/renderer/foliage/API.md`](../../../shaders/renderer/foliage/API.md).
