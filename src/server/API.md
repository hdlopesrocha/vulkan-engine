# `src/server/` API

Transport, chunk protocol, snapshot/mesh providers and the dependency-free JSON/base64 helpers that stream an octree scene and expose the agent control API.

## Classes

### `WebServer` (`WebServer.hpp`)
POSIX HTTP/1.1 + WebSocket transport; reference-counted because detached client threads may outlive `stop()`.
- Handler types: `using TextHandler = std::function<std::string(const std::string&)>`, `using RenderHandler = std::function<bool(const AgentRenderRequest&, AgentRenderResult&, std::string& error)>`, `using AnimationVideoHandler = std::function<bool(const std::string& query, std::string& filePath, std::string& contentType, std::string& error, int& status)>`.
- `explicit WebServer(uint16_t port = 8080)`, `~WebServer()`
- Copy construction/assignment deleted.
- `void start()` — non-blocking; spawns accept and flusher threads.
- `void stop()`
- `uint16_t port() const`
- `void setTextHandler(TextHandler fn)`, `void setRenderHandler(RenderHandler fn)` — install before `start()`.
- `void setAnimationTextHandler(TextHandler fn)` — fallback WS text handler used when no general text handler is installed (lets `bin/server` answer `animation.*` without changing `/state`'s 503 behaviour).
- `void setAnimationVideoHandler(AnimationVideoHandler fn)` — resolves `GET /animation/video?query` to an existing rendered MP4; WebServer streams the file with `video/mp4`, `Accept-Ranges: bytes` and single-range `Range`/`206` support.
- `bool hasAgentApi() const`, `bool hasAnimationApi() const`
- `void broadcastText(const std::string& json)` — thread-safe; sends to every connected WS client.
- `void pushUpsert(const chunkproto::ChunkRecord& rec)`, `void pushDelete(uint64_t id)` — thread-safe octree callbacks.
- `void clearPendingStream()` — drops queued upserts/deletes for a tree being rebuilt.
- `void setSnapshotProvider(std::function<std::vector<chunkproto::ChunkRecord>()> fn)`
- `void setMetaProvider(std::function<std::vector<chunkproto::SceneMetaLayer>()> fn)`
- `void setMeshProvider(std::function<bool(uint64_t, chunkproto::MeshData&)> fn)`
- `bool loadTextureAsset(const std::string& rel, std::string& out, std::string& contentType)` — containment-checked read under the texture root.
- `std::string listTexturesJson()`
- `size_t clientCount() const`, `uint64_t upsertsSent() const`, `uint64_t deletesSent() const`, `uint64_t meshesSent() const`

### `AnimationEditorApi` (`AnimationEditorApi.hpp`)
Transport/adapters bridge for the Animation Graph Editor (no Vulkan/render implementation).
- Nested `struct RenderCallbacks { std::function<bool(const std::string& projectPath, std::string* error)> start; std::function<bool(AnimationEditorRenderStatus& out, std::string* error)> status; std::function<void()> cancel; }`.
- `explicit AnimationEditorApi(std::string projectRoot = {})` — auto-detects the repository root from CWD when empty; used for project discovery and default render job output dir (`<root>/logs/animation-graph/jobs/<jobId>/`). Project listing/loading/saving prefers `<root>/assets/animations` (default save directory for bare relative filenames) and keeps legacy `<root>/output/animations` and `<root>/output` as secondary list/load fallbacks; asset validation and temporary render-job copies use the source project directory first and then `<root>/assets/animations` before legacy `output/animations`.
- `void setRenderCallbacks(RenderCallbacks callbacks)`
- `std::string handleText(const std::string& payload)` — handles one JSON `animation.*` command (`registry`, `projects.list`, `project.new/load/save/validate`, `render.start/status/cancel`) and returns one JSON response.
- `bool resolveVideo(const std::string& query, std::string& filePath, std::string& contentType, std::string& error, int& status)` — `GET /animation/video?job=<id>`: returns `true`/200 + file path/content type only when the job state is `completed`, `videoAvailable` is true and the file exists non-empty; otherwise 400/404/409.
- `void updateRenderStatus(const AnimationEditorRenderStatus& status)` — thread-safe render-loop snapshot publication; completes/fails/waits on the job and gates `videoAvailable` on an existing non-empty MP4. `bool isRenderBusy() const`, `bool cancelRequested() const`, `bool consumeCancelRequest()`, `bool hasRenderBackend() const`, `std::string projectRoot() const`, `bool isAnimationCommand(const std::string& payload) const`.
- `static std::string registryJson()` — serializes the real `AnimationCommandRegistry::withBuiltins()` entries with server-side parameter field descriptors/defaults plus `AnimationPropertyRegistry` descriptors, enums, BrushEntry schema/defaults, render-settings and camera-config field metadata.

### `SceneServer` (`SceneServer.hpp`)
Binds one `LocalScene` to a `WebServer`; safe to start/stop repeatedly and callable from any thread.
- Nested `struct Counters` listed below.
- `SceneServer(LocalScene& scene, uint16_t port = 8080, bool verbose = true)` — `scene` must outlive the server.
- `~SceneServer()`; copy construction/assignment deleted.
- `void start()` — wires providers; throws `std::runtime_error` when the port cannot be bound.
- `void stop()`, `bool running() const`
- `void setTextHandler(WebServer::TextHandler fn)`, `void setRenderHandler(WebServer::RenderHandler fn)`
- `void setAnimationTextHandler(WebServer::TextHandler fn)`, `void setAnimationVideoHandler(WebServer::AnimationVideoHandler fn)`
- `bool hasAgentApi() const`, `bool hasAnimationApi() const`, `void broadcastText(const std::string& json)`
- `uint16_t port() const`, `size_t clientCount() const`
- `bool serves(const LocalScene& scene) const`
- `void resetStream()` — waits for in-flight providers, resets the chunk-id registry and drops queued events; keeps the transport/agent API connected.
- `void pushUpsert(const OctreeNodeData& nd, int layer)`, `void pushDelete(const OctreeNodeData& nd, int layer)` — layer 0 opaque, 1 transparent; no-op when stopped.
- `Counters counters() const`
- `ChunkIdRegistry& ids()`

### `ChunkIdRegistry` (`ChunkIdRegistry.hpp`)
Thread-safe registry mapping live octree nodes to opaque monotonic wire IDs.
- `static constexpr uint64_t kInvalid = 0`
- `uint64_t getOrAssign(OctreeNode* node)` — assigns a fresh ID once per live node; `0` for null.
- `uint64_t remove(OctreeNode* node)` — retires the ID, returns it or `0`.
- `void reset()` — clears all mappings; `nextId_` stays monotonic across rebuilds.
- `OctreeNode* lookup(uint64_t id)`
- `bool verify(uint64_t id, OctreeNode* ptr)` — true only when the mapping agrees in both directions.

### `agentjson::Value` (`Value.hpp`)
Dependency-free JSON value tree; parser/writer and base64 helpers are declared in `AgentApi.hpp`.
- Nested `enum class Type { Null, Bool, Number, String, Array, Object }`.
- `Value() = default`; explicit constructors for `bool`, `double`, `int`, `unsigned`, `int64_t`, `uint64_t`, `float`, `const char*`, `std::string`.
- `static Value array()`, `static Value object()`
- `Type type() const`; `bool isBool()`, `isNumber()`, `isString()`, `isArray()`, `isObject()`.
- `bool asBool(bool fallback = false)`, `double asNumber(double fallback = 0.0)`, `const std::string& asString()` — typed fallbacks.
- `const std::vector<Value>& items() const`, `std::vector<Value>& items()`
- `const std::map<std::string, Value>& fields() const`, `std::map<std::string, Value>& fields()`
- `const Value* find(std::string_view key) const`
- `Value& operator[](const std::string& key)` — converts this value to an object if needed.
- `void push(Value v)` — converts this value to an array if needed.
- `std::string getString(std::string_view key, const std::string& fallback = {}) const`
- `double getNumber(std::string_view key, double fallback = 0.0) const`
- `int getInt(std::string_view key, int fallback = 0) const`
- `bool getBool(std::string_view key, bool fallback = false) const`

## Structs and enums

| Type | Header | Fields / values | Notes |
| --- | --- | --- | --- |
| `AgentRenderRequest` | `AgentRenderRequest.hpp` | `format="png"`, `includeUi=false`, `hasPosition`, `position[3]`, `hasOrientation`, `orientation[4]`, `hasTarget`, `target[3]`, `hasUp`, `up[3]`, `hasFov`, `fov=60`, `width=0`, `height=0`; diagnostic-only `hasWildlifePhase/wildlifePhase`, `hasWildlifeSpeed/wildlifeSpeed`, `hasWildlifeAltitude/wildlifeAltitude`, `hasWildlifeBehavior/wildlifeBehavior` | One `GET /render` capture; zero size means native swapchain size. Optional `wphase`, `wspeed`, `waltitude`, `wbehavior` query params override the diagnostic `WildlifeBaselineRuntime` pose for that capture only (ignored by non-diagnostic scenes). |
| `AgentRenderResult` | `AgentRenderResult.hpp` | `bytes`, `contentType="image/png"`, `width`, `height` | Captured frame returned by the render handler. |
| `AnimationEditorRenderStatus` | `AnimationEditorApi.hpp` | `state`, `statusMessage`, `error`, `active`, `currentFrame`, `totalFrames`, `submittedFrames`, `encodedFrames`, `failedFrames`, `mp4Progress`, `mp4Total`, `elapsedSeconds`, `estimatedRemainingSeconds`, `outputDirectory`, `videoPath` | Thread-safe snapshot mapped by the app from `AnimationStudioController::diagnostics()` and published each offline frame (status polling works while `MyApp::update()`/agent task draining is bypassed). |
| `SceneServer::Counters` | `SceneServer.hpp` | `uint64_t upserts`, `deletes` | Live stream counters. |
| `chunkproto::ChunkRecord` | `ChunkRecord.hpp` | `id`, `minX/minY/minZ`, `size`, `level`, `lod`, `chunkLod`, `isLeaf`, `spaceType`, `layer`, `version`, `brushIndex`, `sdf[8]` | Packed 76-byte wire chunk; `lod`/`chunkLod` are `+1` shifted. |
| `chunkproto::SceneMetaLayer` | `SceneMetaLayer.hpp` | `layer`, `rootMinX/Y/Z`, `rootLen`, `chunkSize`, `rootChunkLod`, `renderer`, `name` | Per-layer LoD rung/lattice metadata; `renderer` 0 Solid / 1 Water. |
| `chunkproto::MeshData` | `MeshData.hpp` | `id`, `version`, `layer`, `positions`, `indices`, `brush` | May be empty; the server is SDF-only and sends no Cartesian vertices. |
| `chunkproto` message constants | `ChunkProtocol.hpp` | `MSG_REQUEST_ALL=0x01`, `MSG_REQUEST_MESH=0x02`, `MSG_REQUEST_ALL_MESHES=0x03`, `MSG_SNAPSHOT_START=0x10`, `MSG_CHUNK_BATCH=0x11`, `MSG_DELETE_BATCH=0x12`, `MSG_SNAPSHOT_END=0x13`, `MSG_MESH_DATA=0x14`, `MSG_SCENE_META=0x15`, `MSG_MESH_BATCH=0x16` | Frame `bytes[0..3] == "CHK1"`, then the message type. |
| `chunkproto` layer constants | `ChunkProtocol.hpp` | `LAYER_OPAQUE=0`, `LAYER_TRANSPARENT=1`, `CHUNK_RECORD_SIZE=76` | Layer indices used by records and metadata. |

## Free functions

- `std::vector<uint8_t> chunkproto::gzipCompress(const uint8_t* data, size_t len)` and `chunkproto::gzipCompress(const std::vector<uint8_t>& in)` — gzip wrapper.
- `std::vector<uint8_t> chunkproto::gzipDecompress(const uint8_t* data, size_t len)` and `chunkproto::gzipDecompress(const std::vector<uint8_t>& in)`.
- `std::vector<uint8_t> chunkproto::buildRequestAll()`
- `std::vector<uint8_t> chunkproto::buildSnapshotStart(uint32_t total)`
- `std::vector<uint8_t> chunkproto::buildSnapshotEnd()`
- `std::vector<uint8_t> chunkproto::buildChunkBatch(const ChunkRecord* recs, size_t count)`
- `std::vector<uint8_t> chunkproto::buildDeleteBatch(const uint64_t* ids, size_t count)`
- `std::vector<uint8_t> chunkproto::buildSceneMeta(const SceneMetaLayer* layers, size_t count)`
- `std::vector<uint8_t> chunkproto::buildMeshData(const MeshData& mesh)`
- `std::vector<uint8_t> chunkproto::buildMeshBatch(const MeshData* meshes, size_t count)`
- `void chunkproto::encodeRecord(const ChunkRecord& r, uint8_t* out76)`
- `bool chunkproto::decodeRecord(const uint8_t* in, size_t avail, ChunkRecord& out)`
- `chunkproto::ChunkRecord chunksnap::makeRecord(ChunkIdRegistry& ids, const OctreeNodeData& nd, uint8_t layer)`
- `std::vector<chunkproto::ChunkRecord> chunksnap::collectAll(ChunkIdRegistry& ids, LocalScene& scene)` — thread-safe snapshot of every chunk-rung node in both layers.
- `std::vector<chunkproto::SceneMetaLayer> chunksnap::collectMeta(LocalScene& scene)`
- `bool chunkmesh::buildChunkMesh(ChunkIdRegistry& ids, LocalScene& scene, uint64_t id, chunkproto::MeshData& out)` — true when `id` names a live chunk; fills an empty vertex/index stream.
- `agentjson::Value agentjson::parse(std::string_view text, std::string& error)`
- `std::string agentjson::dump(const Value& value)` — compact, sorted object keys; non-finite numbers become null.
- `std::string agentjson::base64Encode(const uint8_t* data, size_t size)` and `agentjson::base64Encode(const std::vector<uint8_t>& data)` — RFC 4648 without line breaks.

## Contracts

- Every WebSocket binary frame payload is a gzip blob. Client requests are `0x01` (all), `0x02 + u64 id` (one mesh) or `0x03` (all meshes); server frames are `CHK1` + type unless noted. All integers/floats are little-endian.
- Chunk IDs are opaque, monotonic and session-scoped; `0` means invalid/unknown. Deleting a chunk retires its id so allocator reuse cannot alias a new chunk onto an old id.
- Snapshot, meta and mesh providers must be thread-safe; they run on client threads. `SceneServer` guards provider lifetimes with `ProviderState`, so a provider that starts after `stop()` returns without touching the scene.
- `WebServer` is held by `SceneServer` through `std::shared_ptr`; the transport outlives `stop()` long enough for detached client threads. JSON text handlers and render handlers may block and run on client threads, so the host must marshal scene access onto its render thread. Animation project/registry/validation commands in `AnimationEditorApi` are pure CPU and may answer on the transport thread; render start is marshalled onto the app render thread and status/cancel use mutex/atomic snapshots so they remain responsive during an offline render. Static assets are served with valid MIME types (`text/javascript`, `text/css`, `text/html`, `text/plain`, `video/mp4`, etc.).
- The server is SDF-only: `ChunkMesh` never tessellates on the host, and `MeshData` replies are empty for protocol compatibility. The viewer builds triangles on the GPU from chunk records.
- Protocol endpoints and command schema: [../docs/specs/agent-api.md](../docs/specs/agent-api.md). Viewer: [web/README.md](web/README.md). Folder overview: [README.md](README.md).
