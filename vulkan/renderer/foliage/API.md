# `vulkan/renderer/foliage/` API

Instanced alpha-cutout leaf cards for procedural trees.

## Classes

### `FoliageRenderer` (`FoliageRenderer.hpp`) — public `Renderer`

Owns the three leaf-atlas arrays, sampler, set-1 descriptor set, instanced quad
pipeline and one static instance buffer.
- `FoliageRenderer() = default` / `~FoliageRenderer() override = default` — no GPU state in the destructor.
- `bool init(VulkanApp* app)` — loads `assets/textures/foliage/atlas/leaf_atlas_{color,normal,params}.png`, splits the six populated 512 px cells into 2D-array layers with full mip chains, creates the sampler, descriptor set, pipeline and quad; returns false and leaves the renderer clean on failure.
- `void cleanup(VulkanApp* app) override` — releases the instance buffer, descriptor pool/set/layout, sampler, atlas images/views, pipeline/layout and quad buffers.
- `void setSettings(const foliage::FoliageSettings& settings)` — stores the renderer copy; `settings.windStrength` is a user multiplier applied on top of the ambient strength passed to `update()`.
- `const foliage::FoliageSettings& settings() const` — current renderer copy.
- `bool setInstances(VulkanApp* app, std::span<const foliage::FoliageInstance> instances)` — uploads the CPU cards verbatim: `FoliageInstance` is the 80-byte GPU instance layout, so no duplicate per-card buffer or repack is built. `atlasCell` stays packed (cell + per-cluster rank) so the vertex LOD can extract both; empty input clears.
- `void clearInstances(VulkanApp* app)` / `void clear(VulkanApp* app)` — drops the instance buffer, keeps atlas/pipeline.
- `void update(float timeSeconds, const glm::vec3& windDirection, float windStrength)` — stores the frame clock, normalizes the XZ wind direction and clamps the ambient strength; call before recording. `draw()` uses `windStrength * settings.windStrength`.
- `void draw(VulkanApp* app, VkCommandBuffer commandBuffer, uint32_t frameIndex, VkDescriptorSet mainSet)` — records the instanced draw into an active solid colour+depth scope using scene set 0; `frameIndex` is accepted for call symmetry and currently unused. Draws only `visibleInstanceCount()` cards.
- `bool ready() const` — pipeline, layout, descriptor set, quad buffers and `init()` are valid.
- `bool hasContent() const` / `uint32_t instanceCount() const` — uploaded card state.
- `void setVisibleInstanceCount(uint32_t count)` / `uint32_t visibleInstanceCount() const` — leading card instances drawn this frame. Scene forests upload their cards contiguously at the tail, so `MyApp` trims the hidden forest tail to match the raymarch root visibility; `draw()` skips the draw entirely at 0.
- `uint32_t atlasPreviewWidth() const` / `uint32_t atlasPreviewHeight() const` — CPU colour-atlas preview size (normally 256x128, 64 px per cell).
- `glm::u8vec4 atlasPreviewPixel(uint32_t x, uint32_t y) const` — preview texel in sRGB bytes; out-of-range returns transparent black.

## GPU interface

Vertex binding 0 is the shared unit-quad template: 4 vertices of
`position.xy + uv` (16 B each = 64 B) plus 6 `uint32` indices (24 B), created
once per renderer. Every tree instance references it; only the 80-byte
per-card instance stream grows with foliage.

Instance buffer stride is 80 bytes, matching `Foliage.vert` and the CPU
`FoliageInstance` byte-for-byte: `vec4 centerSize`, `vec4 axisXStiffness`,
`vec4 axisYPhase`, `vec4 axisZCell`, `vec4 tintFade`. `axisZCell.w` is the
packed `FoliageInstance::atlasCell`
(atlas array layer in the low three bits, deterministic 0..15 per-cluster card
rank above it) as a float; the vertex shader extracts cell and rank and drops
high ranks by projected card size (see
[`../../../shaders/renderer/foliage/API.md`](../../../shaders/renderer/foliage/API.md#per-card-lod)).

Set 0 is the scene `UniformObject` UBO (`binding 0`). Set 1:

| Binding | Declaration |
|---|---|
| 0 | `sampler2DArray colorAtlas` |
| 1 | `sampler2DArray normalAtlas` |
| 2 | `sampler2DArray paramsAtlas` |

Push constants (48 B, vertex + fragment): `vec4 wind` = `(time, windX, windZ,
strength)`, `vec4 flutter` = `(amplitude, frequency, branchSway, cullDistance)`,
`vec4 render` = `(alphaCutoff, 0, 0, 0)`.

## Integration contract

Exact wiring, kept outside this folder so other agents can land it:

1. **Makefile** — `foliage/*.cpp` is already in `SRCS`; `vulkan/renderer/*/*.cpp`
   and `widgets/*.cpp` already pick up this renderer and the widget.
2. **`SceneRenderer`** — add
   `std::unique_ptr<FoliageRenderer> foliageRenderer;` beside
   `treeImpostorRenderer`, construct it in the `SceneRenderer` constructor,
   call `cleanup(app)` from `SceneRenderer::cleanup`, and forward
   `setCmdState(state)` in `SceneRenderer::setCmdState`.
3. **Scene setup** — after renderer init and before the first frame:
   `foliageRenderer->init(app);`
   `foliageRenderer->setSettings(foliageSettings);`
   `foliageRenderer->setInstances(app, foliageSystem.instances());`
4. **Per frame** — before recording:
   `foliageRenderer->update(timeSeconds, windDirection, windStrength);`
   where the values come from the existing weather/wind state. Then, inside the
   solid dynamic-rendering scope in `MyApp::draw()` after
   `treeImpostorRenderer->draw(...)` and before the droplet pass:
   `foliageRenderer->draw(this, solidCmd, frameIdx, getMainDescriptorSet());`
5. **`MainSceneLoader`** — where the loader already builds one `TreeHandler`
   per tree layer and iterates the same `LayerImpostorInstance` transforms for
   the SDF stamp, also fill
   `std::vector<foliage::FoliageTreeInstance>` with
   `{&treeHandler, treeModel, family, -1, spotSeed, tint}` (family mapped from
   `treebiome::Family`), then call
   `foliage::FoliageSystem system; system.buildAll(spots, settings);` and retain
   `system.instances()` for the publish step in (3). The loader is CPU-only;
   the GPU upload belongs to the main thread after the content build.
6. **`FoliageWidget`** — construct with the renderer, the shared
   `FoliageSettings*` and (optionally) the `FoliageSystem*`, register it with
   `WidgetManager`, and use its changed callback to rebuild when a builder-only
   setting changes.

## Contracts

- `init()` and `setInstances()` are main-thread, outside-frame-recording calls. `setInstances()` destroys the previous buffer immediately; wait for the device to go idle if a prior frame can still read it.
- `draw()` requires an active solid colour+depth scope whose colour format is the swapchain format (the current solid target) and depth format `VK_FORMAT_D32_SFLOAT`.
- `atlasCell` is uploaded packed; the shader clamps it at 0, masks the cell out of the low three bits and clamps the cell to 0..5, so invalid cells never sample padding. A builder-side rank cap (`FoliageSettings::cardLod`) can reduce the uploaded card count before this call; `instanceCount()` is the reduced count.
- The per-card LOD is evaluated in the vertex shader from the packed rank and the projected card height; the renderer does not reorder, sort or filter the instance buffer.
- The pipeline is two-sided (`VK_CULL_MODE_NONE`), depth test/write `LESS`, no blending. Alpha-to-coverage is intentionally omitted because the shared pipeline builder targets a single-sample attachment.
- `cleanup()` must run while the device is valid and may be called after a failed `init()`.
- See [README.md](README.md), [`../../../models/tree/foliage/API.md`](../../../models/tree/foliage/API.md) and [`../../../shaders/renderer/foliage/API.md`](../../../shaders/renderer/foliage/API.md).
