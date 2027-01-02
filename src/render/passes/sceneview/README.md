# `src/render/passes/sceneview/`

Per-scene-window render path. The main `SceneRenderer` is a single-scene stack, so each tiled scene pane gets a `SceneViewRenderer` with a shared immutable CPU terrain table, its own per-view uniform buffer, descriptor-set copies, GPU revision and offscreen targets. It records a private `OctreeRaymarchRenderer` terrain pass and a small fullscreen composite that fills misses with the shared sky image.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SceneViewState.hpp` | Header-only per-pane state: renderer, ImGui target ids, desired/target sizes, table-ready flag and source table version; extracted from `MyApp`. |
| `SceneViewRenderer.hpp`, `.cpp` | Owns the per-view `OctreeRaymarchRenderer`, table revisions, three frame-slot color/depth/final target sets, per-view set-0 copies and the sky composite pipeline. Forwards the active procedural shader-variant request, the compact stadium/vehicle/character module requests and the per-view camera to its raymarch renderer. |

## Notes

- Not a `Renderer` subclass: `init()` / `resize()` / `uploadTable()` / `record()` / `cleanup()` are called directly by the scene-window manager, and `cleanup()` waits for the device because it destroys per-view images.
- `resize()` recreates targets, forwards the pane extent to the per-view `OctreeRaymarchRenderer::onSwapchainResized()` (so its per-frame hit-record and visibility buffers match the pane) and requires the caller to republish the ImGui texture ids returned by `finalView()`. Targets are seeded in `SHADER_READ_ONLY_OPTIMAL` before the first frame; no per-frame set-0 descriptor rewrites are needed on resize.
- Per-view set-0 copies redirect only binding 0 (main UBO); the other static scene bindings — including material groups 15, terrain mixers 16, brush resolution 17, explicit Texture Mixers 18, brush map 28, surface-mapping tables 42–44, the procedural profile/Lab tables 45/46, the Surface Effects sidecar buffers 47/48 and the Phase 9 atmosphere LUTs 49/50 — are copied from the application sets. Removed global set-0 bindings 10 (water render UBO) and 19/20 (SSR colour/depth) are not copied or rewritten; no scene-view or octree shader reads them.
- Shaders: `../../../shaders/renderer/Fullscreen.vert` and `../../../shaders/renderer/sceneview/SceneViewComposite.frag`; design and lifetime notes in `../../../docs/specs/scene-windows.md`.
