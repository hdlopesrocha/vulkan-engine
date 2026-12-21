# Animation Graph Editor

The Animation Graph Editor is a visual editing workspace inside the existing
Vue 3 web application (`src/server/web/`) over the authoritative Animation
Studio project model (`src/core/animation/`). It is not a parallel animation
engine: the raw `.vkanim` v2 document is the single project source of truth in
the browser, the C++ model/command registry/validators remain authoritative,
and offline rendering remains owned by `AnimationStudioController`.

## Workspace

- The existing chunk viewer stays the default workspace at `/`.
- `HeaderBar` opens the **Animation Graph** workspace; `AnimationEditor`
  replaces the viewer view while the editor is active and returns cleanly to
  the WebGL viewer (the existing `window.__wire()` hook is unchanged).
- The editor layout has a top toolbar (project name, open/new/save/save as,
  undo/redo, validation status, preview playback/time/fps, graph zoom/layout/
  organization/search controls, Render and video panel), a left searchable node
  library generated from the real command registry (`44` built-in commands and
  the built-in property registry), a central Vue Flow canvas, a right
  properties inspector + validation panel, and a bottom timeline.
- Graph layout coordinates and collapsed-group state are presentation-only
  editor metadata stored in `localStorage` keyed by project identity/path
  (`animationGraph.layout.v1:path:<path>`), never written into `.vkanim`
  execution fields. Moving a graph node does not change command timing,
  dependencies, brush parameters or track values.

## Server transport bridge

`src/server/AnimationEditorApi.hpp/.cpp` is a thin transport/adapters layer
used by both `bin/server` (CPU project operations only) and `bin/app --serve`
(CPU project operations plus existing offline rendering). It exposes JSON
commands on the existing WebSocket `/ws` text-frame transport and one HTTP GET
file route. Responses are `{"ok":true,...,"id":<echo>}` or
`{"ok":false,"error":"..."}` like the agent API.

| Command | Request fields | Response fields |
|---|---|---|
| `animation.registry` | — | `commands` (`type/displayName/category/schemaVersion/reversible/fields/defaults` for every registered command, plus field metadata and validated defaults), `categories`, `properties` (built-in property descriptors), `enums` (`valueTypes`, `interpolationModes`, `extrapolationModes`, `modifierTypes`, `modifierBlends`, `sequenceTransitionTypes`, `outputModes`, `imageFormats`, `videoCodecs`, `renderQualityPresets`, `weatherPresets`, `seasons`, `timeOfDay`, `secondarySdfOperations`, `brushOperations`, `renderSettingsFields`, `cameraConfigFields`), `brushEntrySchema`, `brushEntryDefaults`, `renderSettingsFields`, `cameraConfigFields`, `modifierTypes`. |
| `animation.projects.list` | — | `projects:[{path,name,sizeBytes}]`, `root`. Searches `assets/animations` first, then legacy `output/animations`/`output` (or `VULKAN_ANIMATION_PROJECTS_DIR`). |
| `animation.project.new` | — | `project` fresh validated v2 project (default sequence, branding overlays). |
| `animation.project.load` | `path` | `path`, `project` parsed raw `.vkanim` object; validated with `AnimationProject::deserialize`; unknown fields preserved in the returned object. |
| `animation.project.save` | `path`, `project` | `path`, `valid`; validates with the engine first, writes deterministic pretty JSON atomically; rejects invalid projects without writing. Existing/unknown fields in the supplied object survive. Relative paths resolve against the detected repository root (`assets/animations/<name>` when no directory is given; bare legacy names are read from `assets/animations` first and then `output/animations`). |
| `animation.project.validate` | `project`, optional `path` | `ok`, `valid`, `errors:[{message,commandId?}]`, `warnings:[string]`, `commandErrors:{commandId:message}`. Uses `AnimationProject::deserialize/validate/validateAssetAvailability` plus per-command `AnimationCommandRegistry::validateCommand` diagnostics for missing/invalid commands, frame/time mismatch, missing/self dependencies and cycles. `ok` means the validation request completed; `valid` is the engine result. |
| `animation.render.start` | `project`, optional `path` | On success validates first, creates a job copy with MP4 output settings under `<root>/logs/animation-graph/jobs/<jobId>/`, calls the existing `AnimationStudioController::loadProject/startRender` through app callbacks and returns `job`. Invalid projects are rejected before any backend call. CPU-only `bin/server` returns a clear unavailable error. |
| `animation.render.status` | `jobId` | `job:{id,state,active,progress,currentFrame,totalFrames,submittedFrames,encodedFrames,failedFrames,mp4Progress,mp4Total,elapsedSeconds,estimatedRemainingSeconds,statusMessage,error,videoAvailable,videoUrl?,outputDirectory}`. During an active offline render, `MyApp::renderOfflineFrame()` publishes a mutex-protected `AnimationEditorRenderStatus` snapshot each frame (the normal agent task queue is not pumped while the offline render loop early-returns); status requests therefore stay responsive. `videoAvailable`/`videoUrl` are only set when state is `completed` **and** the produced MP4 exists on disk with non-zero size. |
| `animation.render.cancel` | `jobId` | `jobId`, `cancelRequested:true`; sets an atomic cancel flag consumed by the app render loop, which calls existing `AnimationStudioController::cancelRender()`. |
| HTTP `GET /animation/video?job=<id>` | query `job` | Streams the completed job's MP4 with `Content-Type: video/mp4`, `Accept-Ranges: bytes`, `Content-Disposition: inline`, and single-range `Range` support (`206 Partial Content`/`416`). Returns `409` before completion/availability, `404` for unknown jobs/missing files, `400` for missing `job`. No encoding or generation occurs in the web layer. |

`bin/server` installs `AnimationEditorApi` as an animation-only text handler
(agent `/state` and `/render` remain unavailable as before), and `bin/app`
routes `animation.*` through `AgentController::text`: CPU project commands are
answered directly on the transport thread; `animation.render.start` is queued
onto the render thread (it touches `AnimationStudioController`); status/cancel
use the thread-safe bridge so they work during offline rendering.

## Graph model and semantics

`src/server/web/src/animation/projectAdapter.js` derives a graph over the raw
project object:

- Node kinds: `project`, `recipe`, `resource` (recipe dynamic layers, objects,
  materials, assets), `simulation`, `render` (project and per-sequence),
  `sequence`, `track`, `keyframe`, `property` (shared descriptor per property
  id), `command` (one per `commandLog.commands` entry linked by id),
  `brush` (stable `brushId` hub), plus collapsible `group` nodes.
- Edge kinds (visually distinct styles/labels/arrows):
  - `dependency` — **explicit** `command.dependencies`; only this edge mutates
    the model (connecting two command nodes adds a dependency after cycle
    check; deleting the edge removes it; connecting other node types is
    rejected). Self dependencies and cycles are rejected before mutation.
  - `temporal` — derived chain in `(timeSeconds, sequence, id)` order; display
    only, toggleable.
  - `sequence-membership` — derived from a command timestamp falling inside a
    sequence interval on the combined timeline; does not alter
    `command.sequence` or ordering.
  - `contains`, `keyframe`, `property`, `brush-lifecycle`, `target`,
    `structure` — derived ownership/property/brush/target/project relationships;
    display only.
- Brush lifecycle lanes group commands sharing the actual `brushId` parameter
  (`CreateBrush`, `EditBrush`, `MoveBrush`, `RotateBrush`, `ScaleBrush`,
  `SetBrushOperation`, `SetBrushFalloff`, `SetBrushMaterial`, `ApplyBrush`,
  `RemoveBrush`); the hub lists creation/apply/remove roles and operations in
  time order. Brush parameters edit the command's actual parameters/snapshot
  (including complete `BrushEntry` JSON, preserving unshown fields).
- Organization modes: Category (default), Sequence region, Brush, Target,
  Temporal bins. Group nodes are collapsible; layout stores manual positions
  per node. Search/filter highlights matching nodes.
- Timeline displays sequence bars (with effective CrossFade overlap), all
  commands and dedicated brush/environment/camera/simulation rows, per-track
  lanes and keyframe diamonds, playhead, frame/time ruler, zoom/snap controls.

## Editing, persistence, validation and undo

- Command add (from registry metadata/defaults at the playhead), duplicate
  (new ID/sequence ordinal, params preserved), delete (blocked when other
  commands depend on the command; no silent dependency removal), base field
  edits, dynamic parameter/brush fields, explicit dependency connect/disconnect,
  sequence/track/modifier/constraint/keyframe add/remove/reorder/value/time
  edits, render settings, simulation and recipe JSON blocks.
- Timeline command drag updates `timeSeconds`/`frameIndex` together using the
  project rational frame rate (`frameToTime/timeToFrame/snapTimeToFrame`),
  preserves IDs/parameters/dependencies, and re-sorts the raw command array.
  Keyframe drag updates only time, rejects collisions/negative times, keeps
  the value untouched and re-sorts. Snapping to frames is toggleable.
- `EditHistory` stores section-level before/after patch entries for project
  roots (`project`) and presentation (`layout`) with bounded size; undo/redo
  applies inverse/forward patches, rebuilds graph and schedules validation.
  Layout-only operations do not dirty the project or modify commands.
- Validation is engine-side; the frontend displays toolbar status, validation
  panel issues (errors vs warnings), node badges/error text and inspector
  messages. Clicking an issue navigates to its command node. Invalid projects
  are never submitted for saving or rendering. Unknown fields are preserved
  because edits mutate the raw project object in place; `replaceCommandObject`
  keeps the command ID immutable and re-synchronizes time/frame.

## Rendering UI

`AnimationRenderClient` validates before submitting, sends
`animation.render.start`, polls `animation.render.status`, maps states
(`validating`, `starting`, `rendering`, `encoding`, `completed`, `failed`,
`cancelled`, `invalid`), and exposes `videoUrl` only when the server returns
`state=completed`, `videoAvailable=true` and a URL. `RenderPanel` shows
progress/frame counters/status/errors, embeds the confirmed URL in a native
`<video controls>` element, and provides a download link using the same GET
URL. Playback errors set a visible `videoError` message; unavailable/CPU-only
servers show the server error and never a video.

## Tests

- `scripts/test_animation_graph_editor.sh` runs
  `tests/animation_editor_api_test.cpp` (511 checks) and Node's built-in test
  runner on `tests/web_animation_graph_test.mjs` (13 tests); `--build` also
  runs the Vite production build.
- Headless browser verification against the CPU server passed 109/109 checks
  and against a fresh Maximum-quality Vulkan `bin/app --serve` run passed 13/13
  checks (3-frame 320x180 H.264 MP4, confirmed native `<video>` playback with
  `readyState=4`, full GET 200 / Range GET 206, ffprobe frames=3 @ 30/1 fps,
  zero validation errors/device losses, zero page exceptions). Logs/captures
  stay under `logs/animation-graph/` (ignored).
