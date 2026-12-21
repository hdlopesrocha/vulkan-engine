# `server/web/src/components/`

Vue single-file components that make up the existing viewer interface plus the `animation/` subfolder for the Animation Graph Editor. Viewer components read/update the shared reactive state in `../store.js`; editor components use `../animation/animationStore.js`. Components contain presentation and local input handling rather than protocol/business logic.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `HeaderBar.vue` | Title, connection indicator, chunk/layer/FPS/culling counters, controls for requesting all chunks, clearing the view, resetting the camera, wireframe, "render all" and the **Animation Graph** workspace switch. |
| `ViewportCanvas.vue` | Hosts the WebGL canvas, owns the animation frame, keyboard/mouse navigation and click picking; delegates rendering to `../gl.js` and camera updates to `../camera.js`. |
| `ChunkTable.vue` | Sortable table of all chunks with one search filter per column; selecting a row selects the chunk in the viewport and detail panel. |
| `SelectedPanel.vue` | Details of the selected chunk: id, layer, level, bounds, LoD values, leaf/type, version, brush colour and the eight SDF samples. |
| `animation/` | Animation Graph Editor components (`AnimationEditor`, toolbar, Vue Flow canvas/nodes/edges/groups, node library, inspector, field editor, render settings, timeline, validation panel, project dialog, render/video panel); see [animation/README.md](animation/README.md). |

## Notes

The column filters in `ChunkTable.vue` also gate what the 3D view draws, so the table and viewport always show the same filtered set. `ViewportCanvas.vue` is the only component that creates GPU resources; `gl.js` owns and evicts them. `ViewportCanvas.vue` removes its canvas mousedown listener on unmount so switching workspaces/remounting the viewer does not leak listeners.
