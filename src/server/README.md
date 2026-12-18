# `src/server/`

Dependency-free server-side support for streaming an octree scene to remote clients and for driving the engine through the agent API. The same code backs the CPU-only `bin/server` and the Vulkan application's `--serve` mode.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `WebServer.hpp`, `WebServer.cpp` | POSIX-socket HTTP/1.1 and WebSocket transport. Serves the viewer at `/`, `GET /health`, `/state`, `/render`, `/textures/...` and built `dist/` assets; dispatches binary gzip chunk frames and JSON text frames on client threads. |
| `AgentRenderRequest.hpp`, `AgentRenderResult.hpp` | POD payloads for the `GET /render` handler: optional camera overrides plus the captured bytes/content type/size. |
| `SceneServer.hpp`, `SceneServer.cpp` | Binds one `LocalScene` to `WebServer`: installs snapshot, metadata and mesh providers, forwards live `pushUpsert`/`pushDelete` edits, resets the stream for in-place rebuilds and keeps counters. |
| `ChunkProtocol.hpp`, `ChunkProtocol.cpp` | CHK1 wire format: message type constants, gzip helpers, scene metadata and mesh builders, record encoder/decoder. |
| `ChunkRecord.hpp` | Packed 76-byte chunk record (opaque id, cube, level, LoD/chunkLoD, type, layer, version, brush index, eight corner SDF samples). |
| `ChunkSnapshot.hpp`, `ChunkSnapshot.cpp` | Converts octree nodes into records and collects all chunks plus per-layer root lattice metadata. |
| `ChunkMesh.hpp`, `ChunkMesh.cpp` | Resolves an opaque chunk id and returns the SDF-only empty mesh reply used for protocol compatibility. |
| `ChunkIdRegistry.hpp`, `ChunkIdRegistry.cpp` | Thread-safe registry of monotonic opaque ids, so live node pointers never reach the wire and recycled nodes cannot alias old ids. |
| `MeshData.hpp`, `SceneMetaLayer.hpp` | Wire structures for tessellated mesh entries and per-layer scene metadata. |
| `Value.hpp`, `Value.cpp` | Dependency-free JSON value tree (`agentjson::Value`) used by the agent API. |
| `AgentApi.hpp`, `AgentApi.cpp` | JSON parser/writer over `Value` plus RFC 4648 base64 encoding for image payloads. |
| `web/` | Vue 3 + Vite viewer served by `WebServer` (see `web/README.md`). |

## Notes

The HTTP/WebSocket endpoints and JSON command schema are documented in [../docs/specs/agent-api.md](../docs/specs/agent-api.md). Build the CPU-only binary with `make server`; `bin/server --vulkan --port 8090` hands over to `bin/app` when `/render` and live scene control are needed. Binary WebSocket payloads are always gzip blobs, while text frames carry the agent API JSON.
