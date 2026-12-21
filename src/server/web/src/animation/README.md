# `server/web/src/animation/`

Pure-JavaScript data/interaction modules for the Animation Graph Editor. They
contain no Vue component markup; `animationStore.js` is the shared reactive
store (same module-global ref convention as `../store.js`) and the adapter,
history, layout, node-style and render-client modules are unit-testable under
Node.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `projectAdapter.js` | Raw `.vkanim` editing helpers (commands, dependencies, sequences, tracks, modifiers, constraints, keyframes, values, defaults), timeline/sequence layout math using the project rational frame rate, graph derivation (`buildGraph`: node/edge/group model, brush lifecycle, track/keyframe/property/scene relationships, organization modes) and timeline derivation (`buildTimeline`). Preserves unknown fields and never runs a parallel command model. |
| `history.js` | Bounded section-patch undo/redo (`EditHistory`, `createTransaction`, `applyHistoryPatch`) for project and layout roots. |
| `graphLayout.js` | Deterministic automatic group/child node layout (`computeAutoLayout`, `layoutGraph`, `nodeSize`) with saved-position overlay; layout is presentation-only. |
| `animationSocket.js` | Separate JSON text-frame WebSocket client (`AnimationSocket`) for `/ws`, with request IDs/pending map/reconnect; leaves the existing CHK1 binary socket untouched. |
| `renderClient.js` | `AnimationRenderClient` state machine for validation, render submission, status polling, cancel, confirmed video URL availability and video error handling; `initialRenderState`. |
| `animationStore.js` | Shared Vue refs/computed/actions: registry/projects/project loading/saving/validation, transactional edits, selection/navigation, graph/timeline models, layout actions/collapse/search/zoom, history, playhead/playback, render actions and `localStorage` layout persistence. |
| `nodeStyle.js` | Category/kind colour+icon visual language and semantic edge styles shared by nodes, timeline and library. |

## Notes

- `animationStore.js` is initialized by `AnimationEditor.vue`; it connects a
  second JSON socket to the existing `/ws` endpoint and never changes the
  viewer's CHK1 binary protocol.
- Layout metadata is stored under `localStorage` key
  `animationGraph.layout.v1:<project identity>` and is deliberately excluded
  from `.vkanim`.
- Server validation and render requests use the existing `animation.*` JSON
  contracts implemented in `src/server/AnimationEditorApi.cpp`.
