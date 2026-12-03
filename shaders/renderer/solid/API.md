# `shaders/renderer/solid/` API

Solid terrain stage interface: a vertex stage with tessellated and non-tessellated compile paths, a patch-compressing tessellation control stage, and a displacement tessellation evaluation stage.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `SolidRenderer.vert` | Vertex | default tessellated path; `SOLID_NO_TESS` builds `SolidRendererNoTess.vert.spv` | Attributes: `ATTR_POS` (0, vec3), `ATTR_COLOR` (1, vec3), `ATTR_UV` (2, vec2), `ATTR_NORMAL` (3, vec3), `ATTR_BRUSH_INDEX` (4, int), `ATTR_TEXTURE_TYPE` (9, int), `ATTR_HSV` (6, vec3). Set 0 scene layout (`SolidParamsBlock` binding 0, `Materials` binding 5). Default outputs: `VARY_COLOR` (22), `VARY_UV` (7), `VARY_NORMAL` (8), `VARY_POSWORLD` (9), `VARY_BRUSHPATCH` (10, int), `VARY_TEXTURETYPE` (24, int), `VARY_LOCALPOS` (20), `VARY_LOCALNORMAL` (15), `VARY_SHARPNORMAL` (6), `VARY_POSCLIP` (17), `VARY_HSV` (23). `SOLID_NO_TESS` outputs: `VARY_UV`, `VARY_NORMAL`, `VARY_POSWORLD`, `VARY_BRUSHPATCH` (flat `ivec3`), `VARY_TEXTURETYPE` (flat `ivec3`), `VARY_LOCALPOS`, `VARY_TEXWEIGHTS` (16), `VARY_SHARPNORMAL`, `VARY_HSV`, `VARY_DEBUG` (18, `vec3` tess level). |
| `SolidRenderer.tesc` | Tessellation control | none | `layout(vertices = 3) out`; inputs from the default vertex path (`VARY_UV`, `VARY_NORMAL`, `VARY_POSWORLD`, `VARY_BRUSHPATCH` int, `VARY_TEXTURETYPE` int, `VARY_LOCALPOS`, `VARY_LOCALNORMAL`, `VARY_HSV`). Outputs per patch: `gl_TessLevelOuter[3]` and `gl_TessLevelInner[0]` (float levels); `VARY_UV`, `VARY_NORMAL`, `VARY_POSWORLD`, flat `ivec3` `VARY_BRUSHPATCH`, flat `ivec3` `VARY_TEXTURETYPE`, `VARY_LOCALPOS`, `VARY_LOCALNORMAL`, `VARY_TEXWEIGHTS` (`vec3`), `VARY_HSV`. |
| `SolidRenderer.tese` | Tessellation evaluation | none | `layout(triangles, equal_spacing, cw) in`; inputs are the TCS arrays above; reads `gl_TessCoord`, `gl_TessLevelOuter/Inner`, scene UBO, materials and texture arrays. Outputs to the fragment stage: `VARY_UV`, `VARY_NORMAL`, `VARY_POSWORLD`, flat `ivec3` `VARY_BRUSHPATCH`, flat `ivec3` `VARY_TEXTURETYPE`, `VARY_LOCALPOS`, `VARY_SHARPNORMAL`, `VARY_TEXWEIGHTS`, `VARY_HSV`, `VARY_DEBUG` (tess heat), plus `gl_Position`. |

## Parameters

- Scene block and material arrays: [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl), [`../../ssbo/Material.glsl`](../../ssbo/Material.glsl), [`../../includes/SceneBindings.glsl`](../../includes/SceneBindings.glsl). Tessellation control reads `ubo.tessNearDist`, `ubo.tessFarDist`, `ubo.tessellationFactor`, `ubo.tessellationEnabled` and the material `mappingEnabled`/`minLevel`/`maxLevel`/`tessLevel` fields; TES reads `ubo.tessellationEnabled`, `ubo.viewProjection` and the texture arrays.
- Vertex attribute locations and fragment/varying locations: [`../../includes/Locations.glsl`](../../includes/Locations.glsl). Texture arrays: [`../../includes/Textures.glsl`](../../includes/Textures.glsl).
- Shared stage bodies: [`../../includes/solid/SolidTesc.glsl`](../../includes/solid/SolidTesc.glsl), [`../../includes/solid/SolidTese.glsl`](../../includes/solid/SolidTese.glsl), displacement in [`../../includes/solid/Displacement.glsl`](../../includes/solid/Displacement.glsl). No push constants are declared in this folder.

## Contracts

- `SolidRenderer.tesc` compresses the three corner material indices into up to three unique slots (`-1` = underground/empty) and parallel texture types; outer levels are computed per edge from the edge's own two vertices/materials so adjacent patches sharing an edge produce identical levels (crack-free LOD). `gl_TessLevelInner[0] = max(outer)`.
- `SolidRenderer.tese` interpolates with `gl_TessCoord`, applies per-material displacement when `ubo.tessellationEnabled` and the material mapping gate are set, and `gl_Position = ubo.viewProjection * vec4(displacedPosition, 1)`. The `SHADOW_PASS` interface in `SolidTese.glsl` is not used by a live pipeline; the live interface is the regular solid graph.
- `SOLID_NO_TESS` emits the fragment interface directly and is intended for triangle-list pipelines whose fragment shaders sample no materials (the TES displacement collapses to the undisplaced position when tessellation is off). The Makefile compiles it as `SolidRendererNoTess.vert.spv`; [`../video/VideoRenderer.frag`](../video/VideoRenderer.frag) is the live consumer.
- No C++ pipeline currently loads the tessellated vertex/TCS/TES trio; the octree SDF raymarch replaced the raster terrain pass. [`../../../vulkan/renderer/solid/SolidRenderer.hpp`](../../../vulkan/renderer/solid/SolidRenderer.hpp) now owns only the solid targets and the embedded cull resources. Related: [`../octree/API.md`](../octree/API.md), [`../video/API.md`](../video/API.md).
