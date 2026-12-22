# `shaders/renderer/` API

Index of the graphics-stage interfaces exposed by the per-subsystem renderer shader folders, plus the shared fullscreen vertex entry point.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `Fullscreen.vert` | Vertex | none | No vertex attributes or descriptors; reads `gl_VertexIndex` and writes `gl_Position` for a three-vertex triangle covering the clip volume. |

### Subfolder APIs

| Folder | API | Interface summary |
|--------|-----|-------------------|
| `brush/` | [brush/API.md](brush/API.md) | Fullscreen SDF brush-preview raymarch into an offscreen colour+depth pair. |
| `debug/` | [debug/API.md](debug/API.md) | Instanced wireframe/leaf debug cubes into offscreen colour+depth targets. |
| `foliage/` | [foliage/API.md](foliage/API.md) | Instanced leaf cards with atlas-array sampling, wind and alpha cutout. |
| `octree/` | [octree/API.md](octree/API.md) | Octree SDF terrain/water raymarch, split into traversal and shading passes. |
| `post/` | [post/API.md](post/API.md) | Final scene/sky/overlay composite to the swapchain colour target. |
| `sceneview/` | [sceneview/API.md](sceneview/API.md) | Per-window terrain+sky composite for tiled scene windows. |
| `src/geometry/sdf/` | [src/geometry/sdf/API.md](src/geometry/sdf/API.md) | Generic SDF raymarch (fire, smoke, text and SDF-repetition vegetation, surface modes). |
| `sky/` | [sky/API.md](sky/API.md) | Procedural sky, debug grid and equirectangular reflection probe. |
| `solid/` | [solid/API.md](solid/API.md) | Solid terrain vertex/TCS/TES family and the non-tessellated vertex variant. |
| `tree/` | [tree/API.md](tree/API.md) | Far-distance tree impostor billboards. |
| `src/world/vegetation/` | [src/world/vegetation/API.md](src/world/vegetation/API.md) | Legacy/selectable bladed grass, grass/impostor depth prepasses and impostor capture (default grass/leaves use the SDF renderer). |
| `video/` | [video/API.md](video/API.md) | Video-material layer shading with the Albedo-derived bump/carving normal and the blend mode packed in alpha. |
| `volumetric/` | [volumetric/API.md](volumetric/API.md) | Shadow-aware volumetric sunlight/crepuscular-ray integration with SDF/cloud shadows, temporal history and debug views. |
| `water/` | [water/API.md](water/API.md) | Analytic water-droplet lens pass. |
| `wind/` | [wind/API.md](wind/API.md) | Wind trail ribbons and wind-speed isosurface raymarch. |

## Parameters

- `Fullscreen.vert` declares no push constants, UBOs, SSBOs or attachments. Consumers supply every parameter through their fragment stages and descriptor sets.
- Shared block and element layouts live in [`../ubo/`](../ubo/), [`../ssbo/`](../ssbo/) and [`../types/`](../types/); per-folder bindings are listed in each subfolder `API.md`.

## Contracts

- The fullscreen triangle is drawn with three vertices and no vertex buffer bound; `gl_Position` is `(-1,-1)`, `(3,-1)`, `(-1,3)` with `z = 0`, `w = 1`.
- Pipelines that use it must declare an empty vertex-input state; the fragment stage rebuilds rays from the scene UBO inverse view-projection or from `gl_FragCoord` and an explicit target-size parameter.
- Per-subsystem attachment formats, depth/blend state and pass ordering are documented in the subfolder API files. Folder overviews: [`README.md`](README.md); CPU ownership map: [`../../vulkan/renderer/`](../../vulkan/renderer/).
