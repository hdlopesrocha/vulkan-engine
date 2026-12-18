# `server/web/src/`

Front-end source for the chunk viewer: Vue application shell, shared reactive state, the CHK1 binary protocol codec, a WebGL renderer, and a camera/math layer that mirrors the Vulkan engine's controls.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `main.js` | Creates the Vue application from `App.vue` and imports the global stylesheet. |
| `App.vue` | Root layout: header, viewport, layer filters, selected-chunk panel, chunk table and status footer. |
| `store.js` | Shared Vue state: chunk map, selection, column filters, layer visibility, mesh cache, WebSocket lifecycle, FPS/culling counters and protocol requests. |
| `proto.js` | CHK1 protocol implementation: gzip encode/decode via browser streams, little-endian record parsing, message constants, scene metadata and mesh entry parsing, brush palette. |
| `gl.js` | WebGL renderer (`webgl` context, `OES_element_index_uint` when available): depth pre-pass for mesh triangles, frustum-culled chunk boxes and wireframes, picking, and a read-only debug snapshot for tests. |
| `camera.js` | Quaternion camera matching the Vulkan defaults and key bindings, with pose persistence in `localStorage`. |
| `math3d.js` | Quaternion/vector helpers, `lookAt`, perspective and matrix inversion, frustum plane extraction. |
| `style.css` | Global viewer layout, table, viewport and status styles. |
| `components/` | Vue single-file components for the header, canvas, selected-chunk details and chunk table (see `components/README.md`). |

## Notes

`proto.js` must stay in sync with `src/world/scenes/remote/protocol/ChunkProtocol.hpp` (magic `CHK1`, 76-byte records and message ids `0x10`–`0x16`). The renderer intentionally draws SDF chunk cubes and wireframes from record corner samples rather than server-side tessellated vertices. Camera and navigation conventions follow `src/core/math/Camera` in the engine.
