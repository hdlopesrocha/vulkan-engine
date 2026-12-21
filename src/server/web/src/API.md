# `server/web/src/` API

Vue viewer/editor shell, shared reactive stores, CHK1 codec, WebGL renderer, camera/math layer and Animation Graph Editor data modules for the server.

## Modules / components

### `main.js`

No exports. Creates the Vue application from `App.vue`, imports `style.css` and mounts it on `#app`.

### `App.vue`

Root single-file component: header, connection warning, viewport, layer visibility checkboxes, selected-chunk panel, chunk table and status footer.

- Props: none. Emits: none. Slots: none. Exposed instance API: none (`script setup`, no `defineExpose`).
- Setup imports the store/camera/GL modules, calls `installEvictHook()` once and runs `connect()` in `onMounted`.
- Defines the read-only test hook `window.__wire()` returning `{ ...dbg, meshId, meshStatus, selectedId, showWireframe, renderAll, allMeshes, chunks, filters, layers, cam }`, where `allMeshes` and `chunks` are cache and chunk counts.

### `store.js`

Shared viewer state, derived views, CHK1 message handling and WebSocket lifecycle.

Reactive refs:

- `chunks` — `ref(Map<string, ChunkRecord>)`, keyed by the stringified u64 chunk id.
- `connected` — `ref(false)`, socket open flag.
- `selectedId` — `ref(null)`, selected chunk id.
- `colFilter` — `ref({ id: '', layer: '', level: '', size: '', version: '', lod: '', chunkLod: '1', brush: '' })`.
- `sortKey` — `ref('level')`.
- `layerVisibility` — `ref({ 0: true, 1: true })`, per-layer draw/filter gate.
- `showWireframe` — `ref(true)`.
- `renderAll` — `ref(false)`, draw every cached mesh instead of only the selection.
- `allMeshCount` — `ref(0)`, reactive mirror of `allMeshes.size`.
- `fps` — `ref(0)`; `culled` — `ref(0)`; `lastMsg` — `ref('no data yet')`.
- `wsTarget` — `ref('…')`; `wsError` — `ref('connecting…')`; `wsAttempts` — `ref(0)`.
- `meshStatus` — `ref('no selection')`; `expectedTotal` — `ref(0)`.
- `layerInfo` — `ref({})`, `{ [id: number]: { name: string, renderer: 'solid' | 'water' } }` from `SCENE_META`.

Non-reactive shared data:

- `allMeshes` — `Map<string, MeshCacheEntry>`; entry `{ pos, idx, brush, version, layer, gl, span, firstBrush, lastRenderer, brushList }`.
- `meshSel` — `{ id: string | null, version: number }`, the single-chunk view pointer.

Computed:

- `layerList` — `number[]`, sorted union of `layerInfo` keys and chunk layers.
- `layerCounts` — `{ [layer: number]: number }`.
- `filtered` — `ChunkRecord[]`, visibility + `colFilter` + `sortKey`.
- `selected` — `ChunkRecord | null` for `selectedId`.

Functions:

- `number getMetaRev()` / `number getChunksVersion()` — monotonically increasing revisions.
- `void bumpChunksVersion()` — invalidates the renderer's box-buffer key.
- `void setMeshEvictHook(fn)` — installs `fn(meshCacheEntry)` called before an entry is replaced or dropped.
- `'solid' | 'water' rendererOf(layer)` — layer-directory lookup with the historic 0/1 fallback.
- `string layerName(layer)` / `string layerTag(layer)` — display name and three-letter tag.
- `object normFilters()` — trimmed, lower-cased `colFilter` copy.
- `boolean matchNum(v, q)` — numeric query supporting `>`, `<`, `>=`, `<=`, `a-b` ranges and substring fallback.
- `boolean matchesFilters(c, f)` — applies a normalized filter set to a `ChunkRecord`.
- `string shortId(id)` / `string fmtF(x)` / `string fmt3(a, b, c)` / `string spaceName(t)` — formatting helpers.
- `void sortBy(k)` — sets `sortKey`.
- `boolean cacheMesh(m)` — inserts/updates a decoded mesh, evicts the old GL objects on a version bump, returns whether the cache changed.
- `void clearMesh(silent)` — clears `meshSel` and, unless silent, resets `meshStatus`.
- `void ensureSelectedMesh()` — adopts cached geometry for the selection or calls `requestMesh`.
- `void select(id)` — sets `selectedId`, bumps the chunk version and ensures the mesh.
- `void clearAll()` — clears chunks, selection, cache and GL objects.
- `void toggleRenderAll()` — local-only switch; no request is sent.
- `Promise<void> requestAll()` — gzip-encodes and sends `T_REQ_ALL` when the socket is open.
- `Promise<void> requestMesh(idStr)` — gzip-encodes and sends `T_REQ_MESH` with the u64 id.
- `string resolveWsUrl()` — resolves `?ws=`, `?port=`, same-host `/ws` or the `ws://localhost:8080/ws` fallback.
- `void connect()` / `void reconnect()` — open the socket and auto-request the snapshot; reconnect closes and redials.

### `proto.js`

CHK1 protocol codec and brush colour mirror; no Vue or DOM dependencies.

- `MAGIC` — `[0x43, 0x48, 0x4B, 0x31]` (`"CHK1"`).
- `T_REQ_ALL = 0x01`, `T_REQ_MESH = 0x02` — client requests.
- `T_START = 0x10`, `T_BATCH = 0x11`, `T_DEL = 0x12`, `T_END = 0x13`, `T_MESH = 0x14`, `T_META = 0x15`, `T_MESH_BATCH = 0x16` — server messages.
- `REC_SIZE = 76` — chunk record size.
- `Promise<Uint8Array> gzipEncode(Uint8Array u8)` / `Promise<Uint8Array> gzipDecode(ArrayBuffer ab)` — browser-stream gzip.
- `ChunkRecord parseRecord(DataView dv, number off)` — decodes one 76-byte record into `{ id, minX, minY, minZ, size, level, lod, chunkLod, isLeaf, spaceType, layer, version, brushIndex, sdf }`.
- `[number, number, number] brushColor(number brushIndex, 'solid' | 'water' renderer)` — palette/HSL mirror of the Vulkan debug views.
- `object parseMetaLayers(Uint8Array raw)` — decodes the `SCENE_META` layer directory to `{ [id]: { name, renderer } }`.
- `{ m: MeshEntry, next: number } | null parseMeshEntry(DataView dv, number rawLen, number off)` — one entry at an absolute offset.
- `MeshEntry | null parseMesh(Uint8Array raw)` — `MESH_DATA` frame with one entry.
- `BRUSH_PALETTE` — 16 solid-debug RGB triples.

`MeshEntry` is `{ id, version, layer, pos: Float32Array, idx: Uint32Array, brush: Int32Array | null }`.

### `gl.js`

WebGL renderer: deferred depth pre-pass, frustum-culled boxes, depth-tested wireframes, picking and the read-only debug snapshot.

- `dbg` — read-only test snapshot object: `meshVisible`, `meshTriCount`, `meshLineCount`, `vertCount`, `culled`, `lineMin`, `lineMax`, `lineSum`; `renderFrame` also fills `wireBrushes`, `wireRenderer`, `wireColor`.
- `boolean initGL(HTMLCanvasElement canvas)` — creates the `webgl` context, shader program, buffers and enables `OES_element_index_uint` when available; false on failure.
- `void freeMeshGL(MeshCacheEntry m)` — deletes the entry's VBO/IBOs and clears `m.gl`.
- `void installEvictHook()` — registers `freeMeshGL` with `store.setMeshEvictHook`.
- `void renderFrame(Float32Array vp, number[][] planes, number aspect, function rendererOf, string poseKey)` — rebuilds culled box buffers when the key changes, uploads/caches mesh buffers and draws; updates `culled` and `dbg`.
- `void pick(number nx, number ny, function unproj)` — nearest filtered chunk box along the NDC ray; routes through `store.select`.

### `camera.js`

Quaternion camera mirroring the Vulkan defaults, key bindings and pose persistence.

- `CAM_STORE_KEY = 'chunkViewer.camera.v1'`, `CAM_DEFAULT = { pos: [-512, 2048, 0], yaw: -90 }`, `CAM_SPEED = 512`.
- `cam` — `{ pos: number[3], quat: number[4], timer: number, keys: Set<string> }`.
- `NAV_KEYS` — `['KeyW', 'KeyS', 'KeyA', 'KeyD', 'KeyQ', 'KeyE', 'KeyH', 'KeyF', 'KeyG', 'KeyT', 'KeyR', 'KeyY']`.
- `camFlags` — `{ dirty: boolean, lastSave: number }`.
- `void saveCamera()` / `void loadCamera()` / `void resetCamera()` — persist, validated restore and default restore.
- `number[] camForward()` / `number[] camUp()` / `number[] camRight()` — normalized basis vectors.
- `void updateCamera(number dt)` — exponential acceleration, WASD/QE translation and HFGT/RY yaw/pitch/roll at 45°/s.

### `math3d.js`

Quaternion, vector, matrix and frustum helpers matching the engine conventions.

- `number[4] angleAxis(number[3] axis, number rad)` / `number[4] qmul(number[4] a, number[4] b)` / `number[4] qnorm(number[4] q)` / `number[3] qrot(number[4] q, number[3] v)` / `number[4] eulerToQuat(number yawDeg, number pitchDeg, number rollDeg)`.
- `V3` — `add`, `sub`, `scale`, `cross`, `norm`, `dot`.
- `Float32Array lookAt(number[3] eye, number[3] center, number[3] up)` / `Float32Array perspective(number fovDeg, number aspect, number near, number far)`.
- `Float32Array matMul(Float32Array a, Float32Array b)` / `Float32Array | null invertMat(Float32Array m)`.
- `number[][] extractPlanes(Float32Array vp)` — six inward-facing planes (left, right, bottom, top, near, far).
- `boolean aabbVisible(number[][] planes, number[3] mn, number[3] mx)`.

### `style.css`

Global viewer stylesheet; no exports.

### `graph.css`

Animation Graph Editor dark workspace stylesheet scoped to `.graphed-root`/`graphed-*` classes (toolbar, panels, Vue Flow overrides, nodes/groups/edges, node library, inspector fields, timeline markers/tracks/playhead, validation panel, modals, video panel); no exports.

### `animation/` (project adapter, store, graph, timeline, render client)

See [animation/API.md](animation/API.md) for the complete API: `projectAdapter.js` (raw `.vkanim` edit helpers, `buildGraph`, `buildTimeline`, rational fps/timeline math), `history.js` (`EditHistory`), `graphLayout.js` (`computeAutoLayout`/`layoutGraph`), `animationSocket.js` (`AnimationSocket` JSON RPC WebSocket), `renderClient.js` (`AnimationRenderClient`), `nodeStyle.js` (category/edge styles) and `animationStore.js` (all shared editor refs/computed/actions, layout persistence in `localStorage`, transactional edits and render integration).

### `components/animation/`

Vue Flow node/group/edge components, toolbar, node library, inspector, field editor, render settings editor, timeline, validation panel, project dialog and render/video panel. See [components/animation/API.md](components/animation/API.md).

## Contracts

- **CHK1 sync:** `proto.js` must stay byte-identical to `src/world/scenes/remote/protocol/ChunkProtocol.hpp`: magic `CHK1`, 76-byte chunk records, request ids `0x01`/`0x02` and message ids `0x10`–`0x16`.
- **Transport:** every WebSocket frame is gzip-compressed binary (`binaryType = 'arraybuffer'`), and request payloads are gzip-encoded with `CompressionStream`.
- **Store ownership:** `store.js` owns all reactive viewer state and the mesh cache. `allMeshes` is intentionally non-reactive; `allMeshCount` mirrors its size so Vue updates.
- **GPU ownership:** `gl.js` owns and evicts every WebGL buffer created for a cache entry; no other module may delete them. `installEvictHook()` must run before meshes are replaced, and only `ViewportCanvas.vue` creates the GL context.
- **Layer metadata:** `layerInfo` replaces the previous directory on every `SCENE_META`; when the server predates the extension, lookups fall back to the historic layer 0 = solid / layer 1 = water assumptions.
- **Filter invariant:** the same normalized `colFilter` gates `filtered` (the table) and the boxes, picking and wireframes in `gl.js`, so the table and 3D view always show the same set.
- **`renderAll` is local:** it draws pushed geometry only and never sends a request.
- **Selection:** viewer `select()` is the only chunk selection path; `pick()` and the table both route through it, and it requests a mesh only on a cache miss or stale version. Editor selection lives in `animationStore.js` (`selectNode`/`selectEdge`), separate from chunk selection.
- **Workspace switch:** `viewMode.js` chooses the viewer or editor inside the same SPA; the viewer WebGL canvas is unmounted while the editor is active and remounts on return (canvas listener cleanup happens on unmount).
- **Camera persistence:** pose is stored in `localStorage` under `CAM_STORE_KEY` and validated on load; `ViewportCanvas.vue` throttles saves to once per second and `resetCamera()` restores the Vulkan start pose.
- See [README.md](README.md) for the folder map and [components/API.md](components/API.md) for the Vue components.
