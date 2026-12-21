# `server/web/src/components/animation/`

Vue single-file components composing the Animation Graph Editor workspace.
They read/update the shared reactive state in `../../animation/animationStore.js`
and keep presentation/input handling out of the adapter modules.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `AnimationEditor.vue` | Root workspace: toolbar, node library, graph canvas, inspector + validation panel, timeline, project dialog, render panel, keyboard undo/redo and read-only `window.__animationGraph()` test hook. |
| `AnimationToolbar.vue` | Project name/open/new/save/save-as, undo/redo, validation pill, playback/time/FPS, graph zoom/fit/selection/organization/auto-layout/collapse/search/temporal toggles, Render and video buttons, viewer switch. |
| `GraphCanvas.vue` | Vue Flow canvas integration: custom node/edge types, background, minimap, node/edge syncing from `buildGraph`, collapse-aware visibility/hide edges, search highlighting, connect→dependency, node drag→layout-only positions, multi-select/selection sync, focus/fit/zoom actions, keyboard delete/escape, library drop. |
| `AnimationNode.vue` | Custom Vue Flow node renderer for project/recipe/resource/simulation/render/sequence/track/keyframe/property/brush/command kinds: category/kind colours+icons, labels, summary, command time/frame/order/target/brush role chips, enabled and validation/error indicators, dependency handles. |
| `AnimationGroupNode.vue` | Collapsible group container header/count/toggle button. |
| `AnimationEdge.vue` | Custom semantic edge renderer with distinct colour/dash/arrow/label per edge kind and dependency selection hit area. |
| `NodeLibrary.vue` | Searchable command library generated from the server registry (categories, display name/type/schema/reversible) plus property-track add list for the active sequence; click or drag-drop adds real commands. |
| `AnimationInspector.vue` | Context-sensitive inspector for command nodes (base fields, dependencies, lifecycle, registry-schema parameter fields including structured BrushEntry snapshots, raw JSON advanced view), brush hubs, sequences (name/duration/transition/camera/render settings/tracks), tracks (fields/keyframes/modifiers/constraints), keyframes (time/value/interpolation/tangents/bezier), render settings, simulation, scene recipe, resources, properties, project metadata and edges. |
| `FieldEditor.vue` | Recursive schema/field editor for number/integer/boolean/string/textarea/enum/vector/quat/color/JSON and nested `brushEntry` descriptors, preserving unknown fields and showing JSON parse errors. |
| `RenderSettingsEditor.vue` | Groups registry `renderSettingsFields` and emits field edits for project/sequence render settings. |
| `AnimationTimeline.vue` | Time/frame ruler, sequence bars/CrossFade overlap, command markers, dedicated brush/environment/camera/simulation rows, per-track keyframe diamonds, playhead scrubbing, zoom/snap, draggable command/keyframe markers with live preview and transactional commit. |
| `GraphValidationPanel.vue` | Engine validation status/errors/warnings, clickable issue navigation and revalidate action. |
| `ProjectDialog.vue` | Open project list/path loader and save-as path dialog using server project API; new project action. |
| `RenderPanel.vue` | Render state/progress/errors, validation-rejection banner, Render/Cancel/Clear actions, confirmed video `<video controls>` preview, download link using the existing GET URL, and playback-error display. |

## Notes

- No graph field state is written into `.vkanim`; layout positions/collapse
  live in `localStorage` via the store.
- Only `GraphCanvas.vue` imports Vue Flow; everything is mounted under
  `.graphed-root` and styled by `../../graph.css` with `graphed-*` classes.
- The existing chunk viewer components under `components/` remain unchanged
  except `HeaderBar.vue` gaining the workspace switch and
  `ViewportCanvas.vue` cleaning up its canvas listener on unmount.
