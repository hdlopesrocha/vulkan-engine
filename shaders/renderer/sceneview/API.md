# `shaders/renderer/sceneview/` API

Per-window fullscreen composite interface that fills a tiled scene window's raymarch misses with the shared equirectangular sky.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `SceneViewComposite.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert)) | none | Inputs: set 0 `sceneColorTex` (0, `sampler2D`), `sceneSkyTex` (1, `sampler2D`), `ViewCompositeBlock` (2, `std140`). Output: `FRAG_OUT_COLOR` (0, vec4). |

## Parameters

- Set 0 binding 2, `layout(std140) ViewCompositeBlock`: `mat4 invViewProjection` (offset 0), `vec4 viewPosition` (offset 64), `vec4 screenSize` (offset 80, xy = target extent in pixels). Block size 96 B.
- Sky sampling is the equirectangular mapping also used by the sky probe and post-process: `u.x = atan(dir.z, dir.x) / 2π + 0.5`, `u.y = acos(clamp(dir.y, -1, 1)) / π`.
- No push constants, no other descriptor sets.

## Contracts

- `sceneColorTex` alpha is the raymarch hit mask: 1 = solid hit, 0 = miss. The pass writes `mix(skyColor, sceneColor.rgb, clamp(alpha, 0, 1))` with output alpha 1.
- The view ray is reconstructed at the far plane from `invViewProjection` and `viewPosition`; no depth texture is sampled.
- Deliberately bypasses the main post-process chain; the window's terrain, water raymarch and material shading are already in `sceneColorTex`. Workspace behaviour: [`../../../docs/specs/scene-windows.md`](../../../docs/specs/scene-windows.md).
- CPU owner: [`../../../vulkan/renderer/sceneview/SceneViewRenderer.hpp`](../../../vulkan/renderer/sceneview/SceneViewRenderer.hpp). Related: [`../octree/API.md`](../octree/API.md), [`../sky/API.md`](../sky/API.md), [`../post/API.md`](../post/API.md).
