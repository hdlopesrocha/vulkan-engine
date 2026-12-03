# `shaders/renderer/debug/` API

Instanced debug-overlay interface for octree bounding cubes and leaf SDF cubes, rendered into dedicated offscreen colour+depth targets.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `DebugCubeRenderer.vert` | Vertex | none | Attributes: `ATTR_POS` (0, vec3), `ATTR_NORMAL` (3, vec3), `ATTR_UV` (2, vec3). Set 0 scene UBO (binding 0); set 1 `InstanceBuffer` (binding 2, `DebugCubeInstanceData`). Outputs: `VARY_UV` (7, vec3), `VARY_COLOR` (22, vec3). |
| `DebugCubeRenderer.frag` | Fragment | none | Inputs: `VARY_UV`, `VARY_COLOR`; set 1 `gridTexture` (binding 1, `sampler2D`). Output: `FRAG_OUT_COLOR` (0, vec4). |
| `DebugSDFRenderer.vert` | Vertex | none | Attributes: `ATTR_POS` (0, vec3), `ATTR_COLOR` (1, `uint` corner index). Set 0 scene UBO (binding 0); set 1 `InstanceBuffer` (binding 0, `DebugSdfInstanceData`). Outputs: `VARY_SDF` (21, float), `VARY_BRUSHPATCH` (10, flat int brush index). |
| `DebugSDFRenderer.frag` | Fragment | none | Inputs: `VARY_SDF`, `VARY_BRUSHPATCH`. Output: `FRAG_OUT_COLOR` (0, vec4); `discard`s when the interpolated corner SDF exceeds 10. |

## Parameters

- Instance layouts: [`../../types/DebugCubeInstanceData.glsl`](../../types/DebugCubeInstanceData.glsl) (`mat4 model`, `vec4 color`) and [`../../types/DebugSdfInstanceData.glsl`](../../types/DebugSdfInstanceData.glsl) (`mat4 model`, `vec4 sdf0`, `vec4 sdf1`, `vec4 meta` with `meta.x` = brush index as float). Both are read at `gl_InstanceIndex`.
- Scene block: [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl) via [`../../includes/SceneBindings.glsl`](../../includes/SceneBindings.glsl); `ubo.viewProjection` transforms the instance-space vertex.
- `DebugCubeRenderer.frag` binding 1 samples the grid texture with `fragTexCoord.xy`; the per-instance colour is forwarded as a flat-free `vec3` varying.
- `DebugSDFRenderer.vert` selects one of eight stored corner SDF values by the `ATTR_COLOR` index and forwards the instance brush index flat.
- No push constants.

## Contracts

- Both overlays render into their own dynamic-rendering colour+depth targets; `DebugCubeRenderer` is drawn with a line-list pipeline (`VK_POLYGON_MODE_LINE`), `DebugSDFRenderer` with triangles whose corner SDF values interpolate across the face.
- `DebugSDFRenderer.frag` maps negative SDF to grey, non-negative to a 16-entry palette selected by brush index (fallback green when no brush index exists), and highlights the zero crossing; samples above 10 are discarded.
- The post-process pass resolves both overlays against scene/vegetation/water depth: [`../post/API.md`](../post/API.md). CPU owners: [`../../../vulkan/renderer/debug/DebugCubeRenderer.hpp`](../../../vulkan/renderer/debug/DebugCubeRenderer.hpp) and [`../../../vulkan/renderer/debug/DebugSDFRenderer.hpp`](../../../vulkan/renderer/debug/DebugSDFRenderer.hpp).
