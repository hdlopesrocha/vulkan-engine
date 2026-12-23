# `server/web/src/animation/` API

Pure JavaScript modules and the shared Animation Graph Editor store.

## `projectAdapter.js`

### Serialization / project helpers

- `cloneJson(value)` / `deepClone(value)` — JSON deep clone.
- `isObject(v)`, `getPath(obj, path)`, `setPath(obj, path, value)`, `deletePath(obj, path)`, `clonePath(obj, path)` — nested raw-JSON access.
- `rationalFps(project) -> { numerator, denominator }`, `getFps(project)`, `frameToTime(project, frame)`, `timeToFrame(project, time)`, `snapTimeToFrame(project, time) -> { frame, time }` — project rational frame conversion.
- `sequenceLayout(project) -> { sequences: [{ index, name, start, duration, end, overlapToNext }], combinedDuration }`, `combinedDuration(project)`, `sequenceAtGlobalTime(project, globalTime)` — effective CrossFade overlap/combined timeline matching the engine.
- `serializeProject(project) -> string`, `parseProject(jsonText) -> object`, `projectIdentity(project, path) -> string`, `preserveUnknownFields(project) -> object`.
- `defaultOverlayLayers()`, `defaultWallDestruction()`, `defaultCameraConfig()` — engine-compatible new-sequence defaults; `defaultOverlayLayers()` returns the single looping, green-keyed `branding-banner` video layer at `(0,0)` with `width=0`, `height=480` (853.333 px proportional width from the 1280x720 intrinsic video), `assets/branding/developed-by-banner.mp4`, chroma key similarity 0.60/smoothness 0.20.

### Command model helpers

- `commandLog(project)`, `findCommand(project, id) -> { index, command }`, `sortCommands(project)`, `allocateCommandId(project, prefix)`, `allocateCommandSequence(project)`, `deriveCommandTarget(type, parameters)`, `effectiveCommandTarget(command)`, `commandOrderKey(command)`.
- `createCommand(project, type, meta, { frame, parameters }) -> command`, `duplicateCommand(project, commandId) -> { ok, commandId?, error? }`, `commandDependents(project, commandId)`, `deleteCommand(project, commandId) -> { ok, error? }` (blocked while dependents exist), `setCommandTime(project, commandId, timeSeconds, { snapFrames }) -> { ok, time, frame, error? }`, `setCommandField(project, commandId, path, value)`.
- `addDependency(project, sourceId, targetId) -> { ok, unchanged?, error? }`, `removeDependency(project, sourceId, targetId)`, `wouldCreateDependencyCycle(project, sourceId, targetId)`.

### Values / keyframes / sequences / tracks

- `valueComponentCount(type)`, `makeAnimationValueJson(type, components)`, `valueComponents(value)`, `setAnimationValueComponents(valueJson, components)`, `formatAnimationValue(value)`.
- `ensureTrackShape(track)`, `addKeyframe(project, seqIndex, trackIndex, timeSeconds, valueJson, interpolation)`, `removeKeyframe(project, seqIndex, trackIndex, keyIndex)`, `moveKeyframe(project, seqIndex, trackIndex, keyIndex, newTimeSeconds)`, `duplicateKeyframe(project, seqIndex, trackIndex, keyIndex)` — keyframe move preserves value, rejects negative/colliding times, re-sorts.
- `addSequence(project, name?)`, `duplicateSequence(project, index)`, `removeSequence(project, index)`, `moveSequence(project, index, newIndex)`.
- `addTrack(project, seqIndex, propertyId, descriptor)`, `removeTrack(project, seqIndex, trackIndex)`, `addModifier(project, seqIndex, trackIndex)`, `removeModifier(project, seqIndex, trackIndex, modIndex)`, `moveModifier(project, seqIndex, trackIndex, modIndex, newIndex)`, `addConstraint(project, seqIndex, trackIndex)`, `removeConstraint(project, seqIndex, trackIndex, constraintIndex)`.

### Graph / timeline derivation

- `buildGraph(project, { registry, organization }) -> { nodes, edges, groups }` — `nodes` carry `{ id, kind, type, label, data, parent? }`; `edges` carry `{ id, source, target, kind, label, semantic }`; groups include `childIds`. Node kinds: `project`, `recipe`, `resource`, `simulation`, `render`, `sequence`, `track`, `keyframe`, `property`, `command`, `brush`, `group`. Edge kinds: `dependency` (`semantic=true`), `temporal`, `sequence-membership`, `contains`, `property`, `keyframe`, `brush-lifecycle`, `target`, `structure`. `organization`: `category|sequence|brush|target|temporal`. Does not mutate the project.
- `buildTimeline(project) -> { layout, commands, tracks, marks: { commands, brushCommands, environmentCommands, cameraCommands, simulation } }`.
- `summarizeJson(value) -> string`.

## `history.js`

- `diffPath(root, path)`, `applyHistoryPatch(roots, patch, side)` — `roots = { project, layout }`, patch `{ root, path, before, after }`.
- `class EditHistory(limit = 100)` — `undoStack`, `redoStack`, `canUndo`, `canRedo`, `undoLabel`, `redoLabel`, `record(label, patches)`, `undo(roots)`, `redo(roots)`, `clear()`.
- `createTransaction(roots, pathsByRoot, label, mutator) -> { result, patches, label }`.

## `graphLayout.js`

- `NODE_SIZE`, `nodeSize(node) -> { width, height }`.
- `computeAutoLayout(graph) -> { positions, groupSizes }` (group positions absolute, child positions relative).
- `layoutGraph(graph, savedPositions, savedGroupSizes?) -> { positions, groupSizes }` — overlays saved positions on auto layout.

## `animationSocket.js`

- `class AnimationSocket({ urlProvider, onStatus })` — `connect() -> Promise`, `request(payload, timeoutMs = 60000) -> Promise<response>`, `close()`, `connected`, `wsFactory` (overridable for tests). Assigns and matches JSON request `id`; sends one JSON text frame per request.

## `renderClient.js`

- `initialRenderState()` — `{ status, jobId, progress, currentFrame, totalFrames, submittedFrames, encodedFrames, failedFrames, mp4Progress, mp4Total, elapsedSeconds, estimatedRemainingSeconds, statusMessage, error, videoAvailable, videoUrl, videoError, validation, lastResponse }`.
- `class AnimationRenderClient({ sendCommand, onUpdate, pollIntervalMs, setTimeoutFn, clearTimeoutFn })`:
  - `snapshot()`, `reset()`, `applyJobResponse(response)`.
  - `start({ project, path, validate }) -> Promise<{ ok, job?, error?, validation? }>` — validation happens before submission; invalid projects never send `animation.render.start`.
  - `pollOnce(expectedGeneration?)`, `cancel()`, `handleVideoError(message)`, `handleVideoLoaded()`.
  - `videoAvailable`/`videoUrl` are set only for `state=completed` + `videoAvailable=true` + non-empty `videoUrl`; status/request errors transition to `failed` and stop polling.

## `animationStore.js`

Reactive refs (`project`, `projectPath`, `projects`, `projectRoot`, `registry`, `registryLoaded`, `dirty`, `connectionStatus`, `connectionError`, `globalError`, `actionError`, `validation`, `validating`, `validationStale`, `selectedNodeIds`, `selectedEdgeId`, `organization`, `searchQuery`, `snapFrames`, `showTemporalEdges`, `currentFrame`, `playing`, `layout`, `focusRequest`, `graphActions`, `renderState`, `historyVersion`), computed views (`commandMetaByType`, `propertyMetaById`, `graphModel`, `selectableGraph`, `layoutResult`, `timelineModel`, `totalFrames`, `currentTimeSeconds`, `graphNodeById`, `selectedNode(s)`, `selectedEdge`, `canUndo/canRedo`, `issuesByNode`, `validationIssueCount`) and actions:

- Lifecycle/socket: `sendCommand`, `initEditor`, `resetEditorInit`, `reconnectEditor`, `loadRegistry`, `refreshProjects`, `openProject`, `newProject`, `saveProject`, `validateCurrentProject`, `layoutStorageKey`.
- Selection/navigation: `selectNode`, `selectNodes`, `selectEdge`, `clearSelection`, `navigateToNode`, `navigateToIssue`, `nodeIssues`, `nodeValidationState`, `issueNodeId`.
- Editing/history: `runProjectEdit`, `runLayoutEdit`, `undo`, `redo`.
- Graph/layout/view: `setNodePosition`, `setNodePositions`, `autoLayoutGraph`, `toggleGroup`, `setAllGroupsCollapsed`, `zoomIn`, `zoomOut`, `fitView`, `zoomToSelection`.
- Commands: `addCommandFromLibrary`, `duplicateCommandById`, `deleteCommandById`, `editCommandParameter`, `setBrushEntryField`, `setCommandBaseField`, `moveCommandTime`, `addCommandDependency`, `removeCommandDependency`, `removeSelectedDependency`, `replaceCommandObject`.
- Sequences/tracks/keyframes/config: `setSequenceField`, `setRenderSettingField`, `setSimulationField`, `setRecipeField`, `setProjectName`, `setProjectField`, `addSequenceAction`, `duplicateSequenceAction`, `removeSequenceAction`, `moveSequenceAction`, `addTrackAction`, `removeTrackAction`, `setTrackField`, `addModifierAction`, `removeModifierAction`, `moveModifierAction`, `setModifierField`, `addConstraintAction`, `removeConstraintAction`, `setConstraintField`, `addKeyframeAction`, `removeKeyframeAction`, `moveKeyframeAction`, `duplicateKeyframeAction`, `setKeyframeField`, `setKeyframeValueComponents`.
- Transport playhead: `setCurrentFrame`, `setPlayheadTime`, `stepFrames`, `goToStart`, `goToEnd`, `play`, `pausePlayback`, `togglePlayback`.
- Render: `startRender`, `cancelRender`, `resetRenderState`, `pollRenderOnce`, `handleRenderVideoError`, `handleRenderVideoLoaded`.
- Test/diagnostic accessors: `_getHistory`, `_getRenderClient`, `_setRenderClientForTests`, `_getSocket`.

## `nodeStyle.js`

- `CATEGORY_STYLE`, `KIND_STYLE`, `EDGE_STYLE`, `styleForNode(node)`, `edgeStyleFor(kind)`, `formatTime(seconds, digits)`, `formatNumber(v, digits)`.
