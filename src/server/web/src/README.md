# `server/web/src/`

Front-end source for the single-page app: the existing octree chunk viewer (Vue shell, shared reactive state, CHK1 binary codec, WebGL renderer, camera/math) plus the Animation Graph Editor workspace (pure adapter/history/layout/render-client modules, a reactive editor store and Vue Flow-based components).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `main.js` | Creates the Vue application from `App.vue` and imports Vue Flow/minimap CSS, `style.css` and `graph.css`. |
| `App.vue` | Workspace root: shows the existing viewer layout (header, viewport, filters, panel, table, footer) or `AnimationEditor` when `viewMode === 'animation'`; preserves `window.__wire()`. |
| `viewMode.js` | Reactive workspace switch (`viewer` default / `animation`) used by `App.vue` and `HeaderBar.vue`. |
| `store.js` | Shared Vue state: chunk map, selection, column filters, layer visibility, mesh cache, WebSocket lifecycle, FPS/culling counters and protocol requests. |
| `proto.js` | CHK1 protocol implementation: gzip encode/decode via browser streams, little-endian record parsing, message constants, scene metadata and mesh entry parsing, brush palette. |
| `gl.js` | WebGL renderer (`webgl` context, `OES_element_index_uint` when available): depth pre-pass for mesh triangles, frustum-culled chunk boxes and wireframes, picking, and a read-only debug snapshot for tests. |
| `camera.js` | Quaternion camera matching the Vulkan defaults and key bindings, with pose persistence in `localStorage`. |
| `math3d.js` | Quaternion/vector helpers, `lookAt`, perspective and matrix inversion, frustum plane extraction. |
| `style.css` | Global viewer layout, table, viewport and status styles. |
| `graph.css` | Dark Animation Graph Editor workspace styles (toolbar, Vue Flow nodes/edges/groups, library, inspector, timeline, validation, modals, video panel) scoped with `graphed-*` classes. |
| `components/` | Viewer components (header/canvas/panel/table) and `components/animation/` editor components (see `components/README.md`). |
| `animation/` | Pure-JS project adapter/graph/timeline/layout/history/render-client/socket/store modules (see `animation/README.md`). |

## Notes

`proto.js` must stay in sync with `src/world/scenes/remote/protocol/ChunkProtocol.hpp` (magic `CHK1`, 76-byte records and message ids `0x10`–`0x16`). The renderer intentionally draws SDF chunk cubes and wireframes from record corner samples rather than server-side tessellated vertices. Camera and navigation conventions follow `src/core/math/Camera` in the engine. The editor keeps its own JSON WebSocket client and reactive store so the chunk viewer's CHK1 socket/protocol and `window.__wire()` remain untouched; `window.__animationGraph()` exposes a read-only editor snapshot for browser diagnostics/tests.
