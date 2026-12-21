# `server/web/src/components/` API

Vue single-file components for the existing viewer (header, WebGL viewport, chunk table, selected-chunk details) and the Animation Graph Editor (`animation/` subfolder, documented in [animation/API.md](animation/API.md)).

## Modules / components

### `HeaderBar.vue`

Top bar with the connection indicator, chunk/layer/FPS/culling pills and the global actions.

- Props: none. Emits: none. Slots: none. Exposed instance API: none (`script setup`, no `defineProps`/`defineEmits`/`defineExpose`).
- Store bindings: `chunks`, `connected`, `layerList`, `layerCounts`, `layerName`, `fps`, `culled`, `showWireframe`, `renderAll`.
- Actions: `requestAll()` (`Request all`), `clearAll()` (`Clear`), `resetCamera()` from `camera.js` (`Reset camera`), `toggleRenderAll()` on the `render all` checkbox change, and `setViewMode('animation')` from `../viewMode.js` for the **Animation Graph** button.

### `ViewportCanvas.vue`

Hosts the WebGL canvas, the animation frame, keyboard/mouse navigation, camera updates and click picking.

- Props: none. Emits: none. Slots: none. Exposed instance API: none.
- Template: a single `<canvas id="gl">` inside `.viewport`, plus the control help text.
- Lifecycle: `onMounted` calls `initGL(canvas)` and `loadCamera()`, registers key/blur/mousemove/mouseup/resize/pagehide listeners on `window`, `mousedown` on the canvas, and starts the `requestAnimationFrame` loop; `onUnmounted` cancels the frame, removes the window listeners and removes the canvas `mousedown` listener.
- Frame loop: `updateCamera(dt)` (dt capped at 0.1 s), lazy canvas resize to the parent box, `perspective(60, aspect, 0.1, 8092)` + `lookAt` + `matMul` + `extractPlanes`, then `renderFrame(vp, planes, aspect, rendererOf, poseKey)`.
- Input: `W/S/A/D/Q/E` move, `H/F` yaw, `G/T` pitch, `R/Y` roll, drag yaw/pitch at 0.15°/px, click (movement < 5 px) unprojects through the inverse VP and calls `pick(nx, ny, unproj)`.
- Counters: updates `fps` every 500 ms; saves the camera when `camFlags.dirty` and more than 1 s elapsed; saves on `pagehide`.

### `ChunkTable.vue`

Sortable table of all chunks with one search filter per column.

- Props: none. Emits: none. Slots: none. Exposed instance API: none.
- Store bindings: `chunks`, `filtered`, `colFilter`, `selectedId`; calls `select(id)` on row click and `sortBy(key)` on header click.
- Columns/sort keys: `id`, `layer`, `level`, `size`, `version`, `lod`, `chunkLod`, `brushIndex`.
- Filter fields bound to `colFilter`: `id`, `layer`, `level`, `size`, `version`, `lod`, `chunkLod`, `brush`.
- Rendering: shows `filtered.length` of `chunks.size` and caps the rendered rows at the first 2000.

### `SelectedPanel.vue`

Details of the selected chunk, including its brush colour swatch and mesh status.

- Props: none. Emits: none. Slots: none. Exposed instance API: none.
- Store bindings: `selected`, `layerName`, `fmt3`, `fmtF`, `spaceName`, `meshStatus`, `rendererOf`.
- Local computed: `brushSwatch` — `proto.brushColor(selected.brushIndex, rendererOf(selected.layer))` converted to an `rgb(...)` CSS colour.
- Fields shown: id, layer, level, min, size, max, `lod`/`chunkLod`, leaf, type, version, brush, eight SDF samples and mesh status.

## Contracts

- **No component props/events:** every component reads and mutates the shared state in `../store.js` directly. Adding a prop or emit would break the single-store design.
- **Presentation only:** components contain layout and local input handling; protocol encoding/decoding stays in `../proto.js`, WebSocket handling in `../store.js` and GPU drawing in `../gl.js`.
- **GPU ownership:** `ViewportCanvas.vue` is the only component that creates a GL context; `gl.js` owns and evicts the buffers.
- **Filter invariant:** `ChunkTable.vue`'s per-column filters also gate the boxes, picking and wireframes drawn by the viewport, so the table and 3D view always show the same chunk set.
- **Selection:** a table row click and a canvas click both go through `store.select()`, which keeps the wireframe, detail panel and mesh request in sync.
- **Camera:** `ViewportCanvas.vue` owns the frame loop and pose saving; `resetCamera()` in the header restores the Vulkan start pose and persists it.
- **Test hook:** `App.vue` exposes the read-only `window.__wire()` snapshot; editor components expose `window.__animationGraph()` while the editor is mounted. Viewer components do not add other globals.
- **Editor isolation:** Animation Graph Editor components live under `animation/` and use `../../animation/animationStore.js`; the viewer's `store.js` and CHK1 protocol remain independent.
- See [README.md](README.md) for the folder map and [../API.md](../API.md) for the store, protocol, renderer and camera modules.
