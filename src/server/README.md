# `src/server/`

Dependency-free server-side support for streaming an octree scene to remote clients, driving the engine through the agent API and bridging the Animation Graph Editor to the existing animation project model and offline renderer. The same code backs the CPU-only `bin/server` and the Vulkan application's `--serve` mode.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `WebServer.hpp`, `WebServer.cpp` | POSIX-socket HTTP/1.1 and WebSocket transport. Serves the viewer/editor at `/`, `GET /health`, `/state`, `/render`, `/animation/video?job=<id>`, `/textures/...` and built `dist/` assets with valid MIME types; dispatches binary gzip chunk frames and JSON text frames on client threads. Animation video GET supports byte-range streaming of the already-encoded MP4. |
| `AnimationEditorApi.hpp`, `AnimationEditorApi.cpp` | Thin Animation Graph Editor transport bridge: registry/schema metadata, project list/load/save/new/validate using the authoritative `AnimationProject` codec/validators, render job start/status/cancel callbacks into the existing `AnimationStudioController`, thread-safe render status snapshots (`updateRenderStatus`) and confirmed video resolution (`resolveVideo`). No rendering/encoding implementation lives here. |
| `AgentRenderRequest.hpp`, `AgentRenderResult.hpp` | POD payloads for the `GET /render` handler: optional camera overrides, diagnostic-only wildlife pose override fields (`wphase`/`wspeed`/`waltitude`/`wbehavior`, forwarded to `WildlifeBaselineRuntime` for the single capture) plus the captured bytes/content type/size. |
| `SceneServer.hpp`, `SceneServer.cpp` | Binds one `LocalScene` to `WebServer`: installs snapshot, metadata and mesh providers, forwards live `pushUpsert`/`pushDelete` edits, resets the stream for in-place rebuilds and keeps counters. |
| `ChunkProtocol.hpp`, `ChunkProtocol.cpp` | CHK1 wire format: message type constants, gzip helpers, scene metadata and mesh builders, record encoder/decoder. |
| `ChunkRecord.hpp` | Packed 76-byte chunk record (opaque id, cube, level, LoD/chunkLoD, type, layer, version, brush index, eight corner SDF samples). |
| `ChunkSnapshot.hpp`, `ChunkSnapshot.cpp` | Converts octree nodes into records and collects all chunks plus per-layer root lattice metadata. |
| `ChunkMesh.hpp`, `ChunkMesh.cpp` | Resolves an opaque chunk id and returns the SDF-only empty mesh reply used for protocol compatibility. |
| `ChunkIdRegistry.hpp`, `ChunkIdRegistry.cpp` | Thread-safe registry of monotonic opaque ids, so live node pointers never reach the wire and recycled nodes cannot alias old ids. |
| `MeshData.hpp`, `SceneMetaLayer.hpp` | Wire structures for tessellated mesh entries and per-layer scene metadata. |
| `Value.hpp`, `Value.cpp` | Dependency-free JSON value tree (`agentjson::Value`) used by the agent API. |
| `AgentApi.hpp`, `AgentApi.cpp` | JSON parser/writer over `Value` plus RFC 4648 base64 encoding for image payloads. |
| `web/` | Vue 3 + Vite single-page app containing the octree chunk viewer and the Animation Graph Editor workspace (see `web/README.md`). |

## Notes

The HTTP/WebSocket endpoints and JSON command schema are documented in [../docs/specs/agent-api.md](../docs/specs/agent-api.md). The Animation Graph Editor bridge (WS `animation.*` commands and `GET /animation/video`) is documented in [../docs/specs/animation-graph-editor.md](../docs/specs/animation-graph-editor.md); `bin/server` installs only the CPU project commands (render requests return a clear Vulkan-required error), while the Vulkan app `--serve` mode additionally invokes the existing offline renderer and serves its MP4. Build the CPU-only binary with `make server`; `bin/server --vulkan --port 8090` hands over to `bin/app` when `/render` and live scene control are needed. Binary WebSocket payloads are always gzip blobs, while text frames carry the agent API JSON.

`bin/server --scene <file>.vkscene` resolves the scene document through the generic `SceneDocumentScene` builder (legacy binary `.scene` bundles still work through `LocalScene::load()`), applies the document lights and enabled non-global dynamic layer declarations (honouring `forest.enabled`/`plants.enabled` and the `VULKAN_NO_TREES`/`VULKAN_NO_PLANTS`/density env gates), and passes `LoadOptions::document` so the generic builder components consume configuration/objects and the Open World/Dynamic Materials terrain configuration. App-global forest layer declarations (Main ids 3–11) remain owned by the Vulkan app and are skipped on the CPU server. `--export-glb`/`--export-blend` run the same builder path without starting the web server.
