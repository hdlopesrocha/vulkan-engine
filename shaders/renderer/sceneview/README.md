# `shaders/renderer/sceneview/`

Per-window composite for the tiled scene workspace. Each window's terrain pass writes colour whose alpha is 1 on a raymarch hit and 0 on a miss; this pass replaces the miss pixels with the shared equirectangular sky.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `SceneViewComposite.frag` | Fragment | Reconstructs the view ray from the window's inverse view-projection, samples the terrain colour and the shared sky texture, and writes sky where the terrain missed. |

## Notes

- Vertex stage: the shared [`../Fullscreen.vert`](../Fullscreen.vert); one 96 B UBO per frame slot carries the inverse view-projection, camera position and target extent in pixels.
- The pass deliberately bypasses the main post-process chain: water, brush, vegetation and video overlays belong to the single-scene tab, while the window's terrain, water and material shading are already in the terrain colour.
- CPU owner: [`SceneViewRenderer`](../../../vulkan/renderer/sceneview/SceneViewRenderer.hpp), which also owns the window's [`OctreeRaymarchRenderer`](../../../vulkan/renderer/octree/OctreeRaymarchRenderer.hpp) instance.
- Workspace behaviour: [`docs/specs/scene-windows.md`](../../../docs/specs/scene-windows.md).
