# `vulkan/renderer/brush/` API

SDF brush-preview renderer: uploads the selected brush into a per-frame params
UBO and ray-marches it into offscreen color/front-depth targets for the
composite and the solid PAINT/REMOVE test.

## Classes

### `BrushSdfRenderer` (`BrushSdfRenderer.hpp`) — public `Renderer`

Owns the per-frame brush params buffers/descriptor sets, the raymarch pipeline
and the offscreen color+depth targets.

- `static constexpr uint32_t BRUSH_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT` — target/params slot count.
- `static constexpr uint32_t kCompositeCapacity = 256` — fixed instruction/parameter/primitive capacity per frame slot (matches `kMaxCompositeSlots`).
- `BrushSdfRenderer()` / `~BrushSdfRenderer()`
- `void init(VulkanApp* app, uint32_t width, uint32_t height)` — create targets, params buffers/sets and the raymarch pipeline.
- `void cleanup(VulkanApp* app) override` — release all GPU objects.
- `void createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height)` / `void destroyRenderTargets(VulkanApp* app)` — build/tear down the offscreen color+front-depth pair per frame.
- `void onSwapchainResized(VulkanApp* app, uint32_t width, uint32_t height)` — recreate the targets at the new size.
- `VkImageView getColorView(uint32_t i) const` — color view for frame `i % BRUSH_FRAMES`.
- `VkImageView getDepthView(uint32_t i) const` — front-depth view for frame `i % BRUSH_FRAMES`.
- `void updateParams(uint32_t frameIndex, const BrushEntry& entry, const glm::vec3& sweepStart, const glm::vec3& boundsCenter, float boundsRadius, uint32_t width, uint32_t height, const glm::vec3& targetSweepStart = glm::vec3(0.0f))` — fill the frame's `BrushSdfUBO`; main thread, during frame recording, before the brush pass and the solid draw. Packs per-`sdfType` primitive parameters identically for the source entry and its interpolation target (prism `sdfType` 12 writes `params0 = sides, circumradius, half depth, 0`), and clamps both `sdfType` words to `0..12`. `boundsRadius <= 0` disables the preview and the PAINT/REMOVE intersection test.
- `void setCompositeProgram(uint32_t frameIndex, const CompiledCompositeBrush* program)` — upload a compiled recursive program into the frame's set=1 bindings 1..3 and patch the `xComposite` control word; `nullptr` restores the single-primitive path. Call after `updateParams()` (either order is safe).
- `VkBuffer compositeInstructionBuffer(uint32_t)`, `compositeParameterBuffer(uint32_t)`, `compositePrimitiveBuffer(uint32_t)` — non-owning handles used by `CompositeBrushCompute`.
- `VkDescriptorSet getParamsDescriptorSet(uint32_t frameIndex) const` — the set=1 params set shared with `SolidRenderer`'s draws and the compute evaluator.
- `void recordPass(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex, VkDescriptorSet mainDs, VkBuffer mainUboBuffer)` — transition/clear the targets, record the HOST→shader barriers for the main and brush UBOs, draw the fullscreen triangle and transition the targets to `SHADER_READ_ONLY_OPTIMAL`.
- `void setCmdState(CommandBufferState* state) override` — forwards to `Renderer::setCmdState`.

## Structs and enums

This folder declares no new structs or enums. `BrushSdfUBO` lives in
`../../ubo/BrushSdfUBO.hpp`; `BrushEntry` in `../../../types/BrushEntry.hpp`
and its GLSL twin in `../../../shaders/includes/brush/BrushSdf.glsl`.

## Free functions

None.

## Contracts

- **Ownership** — the renderer owns the per-frame color/depth images, views, params buffers and descriptor sets; `getColorView()`/`getDepthView()`/`getParamsDescriptorSet()` are non-owning per-frame handles.
- **Frame lifetime** — color and front-depth views are exposed per frame in flight, so recording a new preview never races a frame still sampling the previous target. The params set is per frame: set=1 binding 0 is the UBO, bindings 1..3 are the fixed-capacity composite storage buffers written once at init and updated in place. A HOST→shader-read barrier is recorded only on frames that received a composite upload.
- **Recording order** — `updateParams()` runs on the main thread during frame recording, before the brush pass and the solid draw. `recordPass()` must be recorded outside any dynamic-rendering scope; it owns the target transitions and the host-write barriers.
- **Shared description** — `BrushSdfUBO` is the single brush description consumed by both the preview and the solid shader. The CPU apply path is unchanged; radius `<= 0` disables the preview and the solid intersection test for that frame.
- **Related API** — [`../API.md`](../API.md), [`../sdf/API.md`](../sdf/API.md), [`../post/API.md`](../post/API.md), [`../solid/README.md`](../solid/README.md); overview in [`README.md`](README.md).
