# `shaders/` API

Index of the GLSL API surface exposed by the shader tree, plus the two root-level ImGui widget shaders.

## Entry points / bindings

The root folder has no shared declarations. It holds two entry-point families and two widget shaders:

| Folder / file | Entry points |
|---------------|--------------|
| `renderer/<subsystem>/` | Per-renderer stages, mirrored by [`src/render/scene/<subsystem>/`](../vulkan/renderer/); see [`renderer/README.md`](renderer/README.md) and the per-renderer READMEs. |
| `computation/<subsystem>/` | Compute passes (indirect culling, octree topology, particle physics, vegetation, video, wind, procedural generator/validation, compressed-SDF probes/validation); see [`computation/README.md`](computation/README.md). |
| `RenderTargetsWidget.vert` | Fullscreen triangle: positions `(-1,-1)`, `(3,-1)`, `(-1,3)` from `gl_VertexIndex`; writes `gl_Position` and `layout(location = VARY_UV) out vec2 uv`. No bindings. Includes [`includes/Locations.glsl`](includes/Locations.glsl). |
| `RenderTargetsWidget.frag` | `layout(binding = 0) uniform sampler2D depthTex`; `layout(push_constant)` block with `float zNear`, `float zFar`, `float mode`; `layout(location = VARY_UV) in vec2 uv`; `layout(location = FRAG_OUT_COLOR) out vec4 outColor`. `mode >= 0.5` is passthrough, otherwise perspective linearize and divide by `zFar`. |

## Functions

The widget shaders define only their stage entry points and one local helper:

- `void main()` — `RenderTargetsWidget.vert` and `RenderTargetsWidget.frag`.
- `float LinearizeDepth(float d, float near, float far)` — `RenderTargetsWidget.frag`; returns `near * far / (far - d * (far - near))`.

No shared function is declared at the shader root.

## Types

None at the root. Shared types live in [`src/core/types/API.md`](src/core/types/API.md), uniform blocks in [`ubo/API.md`](ubo/API.md) and storage records in [`ssbo/API.md`](ssbo/API.md).

## Contracts

- Include paths are relative to the including file (`../ssbo/...`, `../../ubo/...`); `make shaders` also passes `-Ishaders/includes`.
- Every library header has an include guard except `includes/SceneBindings.glsl`, `includes/Common.glsl`, `includes/Textures.glsl`, `includes/DebugModes.glsl` and `includes/Hsv.glsl`, which must be included exactly once per module.
- Stage location ids come from [`includes/Locations.glsl`](includes/Locations.glsl); do not hard-code attribute/varying/output numbers.
- Shader API subfolders:
  - [`includes/API.md`](includes/API.md) — shared bindings and helper library, with [`brush/`](includes/brush/API.md), [`noise/`](includes/noise/API.md), [`octree/`](includes/octree/API.md), [`physics/`](includes/physics/API.md), [`src/geometry/sdf/`](includes/sdf/API.md) ([`effects/`](includes/sdf/effects/API.md), [`operations/`](includes/sdf/operations/API.md), [`primitives/`](includes/sdf/primitives/API.md)), [`solid/`](includes/solid/API.md), [`src/world/vegetation/`](includes/vegetation/API.md), [`src/world/weather/`](includes/weather/API.md) and [`wind/`](includes/wind/API.md).
  - [`src/core/types/API.md`](src/core/types/API.md) — SDF/smoke/water structs and enum ids.
  - [`ubo/API.md`](ubo/API.md) — std140 blocks and their CPU twins.
  - [`ssbo/API.md`](ssbo/API.md) — std430 material/water/draw records.
- Build rules and per-variant defines (`VEG_CAPTURE`, `SDF_VARIANT`, `OCTREE_NO_PROCEDURAL_SDF`, `OCTREE_SDF_COMPRESSION`) live in the [Makefile](../Makefile); the API files do not repeat them. Compressed octree variants (`OctreeRaymarch*Compressed*`) are built from the same four octree renderer sources with `OCTREE_SDF_COMPRESSION=1` (`*CompressedFlat` also defines `OCTREE_NO_PROCEDURAL_SDF=1`); base/flat SPIR-V size guards (352,000/612,000 B as of the 19 December exact-traversal pass; current sizes 346,412/611,716 B after the 20 December per-subtype material/water-lobe split) still apply to the base/flat trace modules.
