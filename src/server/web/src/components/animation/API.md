# `server/web/src/components/animation/` API

Vue SFCs for the Animation Graph Editor workspace. Components read shared refs
and call actions from `../../animation/animationStore.js`.

## `AnimationEditor.vue`

Root editor workspace. Emits `back` (return to 3D viewer). Owns project/save
dialog and render panel visibility, keyboard Ctrl/Cmd+Z / Ctrl/Cmd+Shift+Z /
Ctrl/Cmd+Y undo/redo shortcuts (ignored inside inputs), and installs the
read-only `window.__animationGraph()` snapshot hook while mounted. On mount
calls `initEditor()`; on unmount removes listeners, pauses playback and removes
the hook.

## `AnimationToolbar.vue`

Top toolbar. Emits `back`, `open-project`, `save-as`, `show-validation`,
`render`, `show-render`. Binds project name (`setProjectName`), dirty/path,
open/new/save/save-as, undo/redo, validation status/error/warning counts,
transport controls (`goToStart`, `stepFrames`, `togglePlayback`, `goToEnd`),
current time/frame/FPS, graph zoom/fit/selection/organization/auto-layout/
collapse/expand/search/temporal edges and Render/video buttons.

## `GraphCanvas.vue`

Vue Flow canvas (`@vue-flow/core` + `@vue-flow/background` + `@vue-flow/minimap`). Registers custom node types `editor` (`AnimationNode.vue`) and `group` (`AnimationGroupNode.vue`) and edge type `editor` (`AnimationEdge.vue`).
- Builds flow nodes/edges from `selectableGraph`/`layoutResult`, filters
  collapsed-group children/edges, applies search highlight/dim and node
  validation metadata from `issuesByNode`.
- Events: `connect` adds an explicit dependency between command nodes only;
  `node-click` updates selection (Shift/Ctrl/Meta additive); `edge-click`
  selects semantic edge; `pane-click` clears; `node-drag-stop` persists
  relative/absolute positions through `setNodePositions` (layout only);
  `selection-end` syncs box-selected nodes; `drop` adds a command from the
  node library.
- Registers store `graphActions`: `fitView()`, `zoomIn()`, `zoomOut()`,
  `zoomToSelection()`, `focusNode(nodeId)`. Watches `focusRequest` to center
  nodes. Keyboard Escape clears selection; Delete removes a selected explicit
  dependency edge or deletes a selected command/keyframe subject to the store's
  validation guard.
- Renders `<Background variant="dots">`, `<MiniMap pannable zoomable>`,
  semantic-edge arrow marker defs, canvas legend/counts and empty-state card.

## Node / edge components

- `AnimationNode.vue` — props `id`, `data` (node data incl. `kind`, `label`,
  `summary`, category/command fields, `issues`, `validationState`,
  `searchMatch`, `searchDim`), `selected`. Renders target/source dependency
  `Handle`s (`id="in"`/`"out"`; hidden for non-command nodes) and the node card.
- `AnimationGroupNode.vue` — props `id`, `data` (`label`, `childCount`,
  `collapsed`, `groupKind`), `selected`; collapse button calls `toggleGroup(id)`.
- `AnimationEdge.vue` — Vue Flow custom edge props (`id`, path endpoints,
  `selected`, `data:{kind,label,semantic,dependencySource?,dependencyTarget?}`);
  renders kind-styled path, hit target, arrow marker for dependency/target and
  label pill; click calls `selectEdge(id)`.

## `NodeLibrary.vue`

Searchable library from `registry.commands` grouped by registry category.
Command item click/drag (`application/x-vulkan-command` dataTransfer) calls
`addCommandFromLibrary(type)`; collapsible "Animation Tracks" section lists
`registry.properties` and adds tracks to the active sequence via
`addTrackAction(activeSequence, propertyId)`.

## `AnimationInspector.vue`

Context-sensitive inspector driven by `selectedNode`/`selectedEdge`/`selectedNodes`.
- Command: metadata/id/type/enabled/time/frame/order/target/group/description,
  dependency chips + add select, brush lifecycle list/hub navigation,
  schema-driven parameter `FieldEditor`s with missing-required initialization,
  optional parameter add/remove, unknown-field preservation note, raw command
  JSON advanced editor (`replaceCommandObject`), duplicate/delete.
- Brush hub: lifecycle operations and navigation.
- Sequence: name/duration/transition (cut/crossfade)/wall-destruction toggle,
  camera rig fields, render settings editor, tracks list, duplicate/delete.
- Track: property/target/name/enabled/value type/default interpolation/
  extrapolation, keyframe list + add-at-playhead, ordered modifiers (add/remove/
  reorder + all modifier fields), constraints (add/remove/type/enabled/JSON
  parameters), delete.
- Keyframe: time, typed value components, interpolation override, custom
  tangents, Bézier handles, duplicate/delete.
- Render node: project/sequence `RenderSettingsEditor`.
- Simulation node: fixed step/seed/deterministic/checkpoints + JSON blocks.
- Recipe node: typed core fields + JSON configuration blocks and unknown-field
  note.
- Resource/property/project nodes and edge details; explicit dependency edge
  removal.

## `FieldEditor.vue`

Props `field` (schema descriptor `{key,label,type,group,required,min,max,step,
options,default,help}`), `modelValue`, `brushEntrySchema`, `depth`; emits
`change(value)`. Supports `number`, `integer`, `boolean`, `string`, `textarea`,
`enum`, `vec2/vec3/vec4/quat/color`, `json/object`, nested `brushEntry`
(collapsible groups, unknown-field note). JSON fields parse on change/apply and
display errors without emitting invalid data.

## `RenderSettingsEditor.vue`

Props `settings` (object), `scope`, `sequenceIndex`; emits `change(key, value)`.
Renders grouped `registry.renderSettingsFields` via `FieldEditor`.

## `AnimationTimeline.vue`

Binds `timelineModel`, playhead/transport refs and selection. Draws ruler ticks
(major second+frame labels, optional frame ticks), sequence bars (CrossFade
overlap overlay), command markers (category colour/icon + dedicated brush/
environment/camera rows), simulation markers, track lanes with keyframe
diamonds, playhead line. Interactions:
- Ruler pointer drag scrubs playhead via `setPlayheadTime` (snap-aware).
- Command marker drag previews then commits via `moveCommandTime(id,time,snap)`
  (preserves ID/params/dependencies; right validation feedback); click navigates
  to `command:<id>`.
- Keyframe diamond drag previews local time then commits via
  `moveKeyframeAction(seq,track,key,localTime)` (preserves value; collision/
  negative rejection surfaces `actionError`); click navigates to keyframe node.
- Track label click navigates to track; timeline zoom input/buttons/fit.

## `GraphValidationPanel.vue`

Shows validating/stale state, error/warning counts and issues from engine
validation; issue click calls `navigateToIssue(issue)` (navigates to mapped
command node when available). Revalidate calls `validateCurrentProject()`.

## `ProjectDialog.vue`

Props `open`, `mode` (`open|save`); emits `close`, `opened`, `saved`. Lists
server projects (the server prefers `assets/animations` and lists legacy
`output/animations` as a fallback), allows path input/load/open, New Project,
and save-as path with `saveProject` (default path
`assets/animations/<name>.vkanim`). Shows errors from failed load/save.

## `RenderPanel.vue`

Props `open`; emits `close`, `show-validation`. Shows validation-rejection
banner when `validation.valid === false`, render state badge/progress/frame
counts/stats/error, Render/Cancel/Clear actions, and only when
`renderState.videoAvailable && renderState.videoUrl` a `<video controls>` plus
Download MP4 link using the same URL. `<video @error>` calls
`handleRenderVideoError`; `loadeddata`/`loadedmetadata` calls
`handleRenderVideoLoaded`.
