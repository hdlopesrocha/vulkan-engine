# `src/render/passes/matrix/` API

## Classes

### `MatrixSphereRenderer` (`MatrixSphereRenderer.hpp`)

Owns the Matrix cinematic scene pass resources (pipelines, per-frame buffers,
descriptors, shadow maps and source masks). Not a `Renderer` subclass because
it is lazily initialized/recorded by `MyApp` only while the matrix scene is
active.

- `static constexpr uint32_t FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT`
- `static constexpr uint32_t kMaxStreams = 512`
- `static constexpr uint32_t kShadowFaces = 6`
- `static constexpr VkFormat kSourceMaskFormat = VK_FORMAT_R8G8B8A8_UNORM`
- `MatrixSphereRenderer()` / `~MatrixSphereRenderer()`
- `void init(VulkanApp* app)` — create shader sampler (nearest clamp), the
  three-binding descriptor set layout/pool/sets (0 `MatrixSphereUniform` UBO,
  1 stream SSBO, 2 glyph shadow `sampler2DArray`), pipeline layout (16 B
  vertex/fragment push constants) and five graphics pipelines.
- `void cleanup(VulkanApp* app)` — destroy owned shadow/source-mask images,
  views and per-slot buffers, then release handles owned by the central
  resource manager.
- `bool ready() const`, `const MatrixSphereSettings& settings() const`
- `void prepareFrame(VulkanApp* app, uint32_t frameIndex, const MatrixSphereSettings& settings, const MatrixSphereRain& rain, const glm::mat4& viewProjection, const glm::mat4& invViewProjection, const glm::vec3& cameraPosition, float timeSeconds, uint32_t width, uint32_t height)` — main-thread preparation; idle-recreates targets if extent/shadow resolution changed; fills and uploads `MatrixSphereUniform`; uploads stream descriptors only when `rain.revision()` changes for the slot.
- `void recordPrepass(VkCommandBuffer cmd, uint32_t frameIndex, uint32_t width, uint32_t height)` — records the host-write barrier, six shadow-map depth faces and the sphere-only source mask into the command buffer before the solid rendering scope.
- `void drawScene(VkCommandBuffer cmd, uint32_t frameIndex, uint32_t width, uint32_t height)` — records back shell/background, visible glyphs and front translucent shell inside the open solid colour+depth scope.
- `VkImageView sourceMaskView(uint32_t frameIndex) const` — sphere-only source mask view for the PostProcessRenderer binding 43.

## Pipeline stages

| Pipeline | Stages | Attachments | State |
|---|---|---|---|
| Source mask | `Fullscreen.vert` + `MatrixSourceMask.frag` | RGBA8_UNORM colour, no depth | depth off, no blend |
| Glyph shadow | `MatrixGlyphShadow.vert/.frag` | depth-only `D32_SFLOAT` cube layer | depth test/write LESS, no colour |
| Shell back | `Fullscreen.vert` + `MatrixSphere.frag` (push mode 0) | solid colour + `D32_SFLOAT` | depth ALWAYS write, opaque |
| Glyph visible | `MatrixGlyph.vert/.frag` | solid colour + `D32_SFLOAT` | depth LESS_OR_EQUAL no write, additive emission |
| Shell front | `Fullscreen.vert` + `MatrixSphere.frag` (push mode 1) | solid colour + `D32_SFLOAT` | depth off, premultiplied OVER |

## Contracts

- The solid/shadow/source-mask flash formats and depth layout follow the
  existing `SolidRenderer`/`PostProcessRenderer` targets.
- No legacy render pass, dynamic rendering only; all image/depth access
  transitions are explicit Synchronization2 barriers with comments.
- Shadow resolution changes and render-target extent changes wait for device
  idle before recreating owned images and rewriting descriptors.
