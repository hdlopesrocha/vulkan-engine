# Agent control API

The engine can run as a headless **Vulkan** host and be driven by an external
agent (an LLM tool, a script, or any WebSocket client). The same web server
that streams the octree chunk ladder to the bundled viewer exposes:

| Transport | Endpoint | Purpose |
|-----------|----------|---------|
| HTTP GET | `/health` | liveness + chunk/agent counters |
| HTTP GET | `/state` | JSON snapshot of the scene, camera, layers and brush |
| HTTP GET | `/render` | one captured Vulkan frame as PNG/JPEG |
| HTTP GET | `/animation/video?job=<id>` | streams the confirmed MP4 produced by an Animation Graph Editor render job (byte-range capable; 409 until completed/available) |
| WebSocket | `/ws` | binary chunk protocol **and** JSON text commands |
| HTTP GET | `/textures/...` | the scene texture tree |

The agent API is hosted by the **application** process (`bin/app`), because that
is the process that owns Vulkan, the scene and the render thread. `bin/server`
stays the CPU-only chunk/export server; its `/render` reports `503` because it
has no GPU path. For the server workflow that needs rendering, use its handover
flag:

```bash
# CPU-only chunk/export server (no GPU):
./bin/server --generate

# Hand over to bin/app (the full Vulkan engine) and serve /render + JSON:
./bin/server --vulkan --port 8090 [--scene assets/scenes/main.vkscene] [--generate]
./bin/server --scene assets/scenes/lighting-test.vkscene --export-glb out.glb
```

`--vulkan` is a thin `execv` handover to `bin/app --serve=<port> --headless
--local`; the app must be next to `bin/server` (built by `make`, `make debug`,
or `make serve-debug`).

## Starting the Vulkan server

```bash
# Debug build + hidden window/UI + scene server on :8090
make serve-debug

# Release build (user-facing; same behavior)
make serve

# Pick a port:
VULKAN_SERVE_PORT=8091 make serve-debug
```

Equivalent manual invocation (from the repository root, CWD matters for
`bin/` resources):

```bash
cd bin
VULKAN_HIDE_WINDOW=1 VULKAN_HIDE_UI=1 VULKAN_SERVE=1 \
  ./app --serve --headless --local
```

`--serve[=PORT]` enables the scene server and the agent API;
`--headless` sets `VULKAN_HIDE_WINDOW=1` + `VULKAN_HIDE_UI=1`. Start with a
scene to avoid an empty world:

```bash
./app --serve --headless --local --scene assets/scenes/main.vkscene
# or the procedural demo scenes:
VULKAN_MAIN_SCENE=1 ./app --serve --headless --local
VULKAN_TEST_SCENE=1 ./app --serve --headless --local
```

The app still needs a working display server (GLFW creates a hidden window and
a real swapchain). The CPU-only `bin/server` is the option for machines without
a GPU/display.

Only one application instance runs at a time. A second `bin/app` (including
`make serve`, `make run-debug` or `bin/server --vulkan`, which hands over to
it) logs the running instance's PID and waits for it to exit before starting.
A leftover editor window therefore blocks a new agent server instead of
competing for the GPU; close the running instance to let the waiter continue.

## Capture a frame

```bash
# wget/curl can consume it directly:
wget -O frame.png http://localhost:8090/render
curl -s 'http://localhost:8090/render?format=jpg' -o frame.jpg

# Optional camera override + JPEG (smaller, good for vision models):
# Optional diagnostic-only wildlife baseline pose override for one capture
# (ignored by non-diagnostic scenes; runtime diagnostic, not simulation state):
#   &wbehavior=walking&wphase=1.57&wspeed=1.4&waltitude=0.0
curl -s 'http://localhost:8090/render?format=jpg&pos=900,1200,1800&target=0,0,0&fov=55' \
     -o frame.jpg
```

Query parameters:

| Key | Meaning |
|-----|---------|
| `format=png\|jpg\|jpeg` | output encoding (default `png`) |
| `pos=x,y,z` | camera position override |
| `quat=x,y,z,w` | camera orientation override |
| `target=x,y,z` | look-at target (overrides `quat`; camera stays at `pos`) |
| `up=x,y,z` | up hint for `target` (default `0,1,0`) |
| `fov=<degrees>` | vertical FOV, clamped to 10–150 |
| `ui=0\|1` | include ImGui in the capture; default `0` gives a clean scene |
| `width`,`height` | accepted as hints; captures are at the native swapchain size |

The response carries `X-Render-Width` and `X-Render-Height`. Captures are
synchronous: the HTTP request completes when the rendered frame has been read
back and encoded. The render thread is blocked only for that readback and
encoding step.

## WebSocket JSON

Connect to `ws://localhost:8090/ws`, send **text** frames containing one JSON
object per command, and read one JSON object per command. `id` is echoed if
present, so a client can pipeline requests.

```json
{"id": 7, "cmd": "camera.lookAt", "position": [900, 1200, 1800], "target": [0, 0, 0], "fov": 55}
```

Every response has `ok`. Errors look like:

```json
{"ok": false, "error": "target layer does not exist"}
```

All scene mutations are queued onto the render thread, so a command's response
means the edit has been applied. Brush applies are deferred to the end of the
current frame (after present); the response is sent once the octree edit is
complete and the next frame can render it.

The queues and JSON dispatch live in
[`src/app/controllers/AgentController`](../../app/API.md#agentcontroller-agentcontrollerhpp);
`MyApp` only wires the handlers, pumps the queues at the documented frame
phases, and supplies the render-thread operations through `app::AgentContext`.
The wire format is unchanged.

### Camera

| Command | Fields |
|---------|--------|
| `camera.get` | — |
| `camera.set` | `position`/`pos`, `orientation`/`quat`, or `yaw`,`pitch`,`roll`; optional `fov` |
| `camera.lookAt` | `target`, optional `position`, `up`, `fov` |
| `camera.translate` | `delta:[x,y,z]` (world units) |
| `camera.rotate` | `yaw`,`pitch`,`roll` (degrees) |
| `camera.fov` | `fov` (vertical degrees) |

Positions are world units. Orientations are `[x,y,z,w]` quaternions whose local
`-Z` axis is the view forward direction. The default scene camera is usually
hundreds of units above the terrain looking down.

```json
{"cmd": "camera.set", "position": [0, 300, 900], "target": [0, 0, 0]}
```

### Animation Graph Editor

The bundled Vue Animation Graph Editor uses the same `/ws` JSON text transport
and one HTTP GET video route. Full contracts, graph/edge semantics and
examples are in [`docs/specs/animation-graph-editor.md`](animation-graph-editor.md).

| Command | Fields | Notes |
|---|---|---|
| `animation.registry` | — | Registry metadata for all 44 built-in command types (type/display/category/schema/reversible/fields/defaults), property descriptors, enums, BrushEntry schema/defaults, render-settings and camera-config field metadata. |
| `animation.projects.list` | — | Lists `.vkanim` files under `assets/animations` first, then legacy `output/animations`/`output`, with `path`, `name`, `sizeBytes`, `root`. |
| `animation.project.new` | — | Returns a fresh validated v2 project object. |
| `animation.project.load` | `path` | Loads/validates a `.vkanim` object and returns its raw `project` object (unknown fields preserved). |
| `animation.project.save` | `path`, `project` | Engine-validates first, then atomically writes pretty JSON using the supplied raw object (preserving unknown fields). Invalid projects are rejected without writing. |
| `animation.project.validate` | `project`, optional `path` | Returns `valid`, `errors:[{message,commandId?}]`, `warnings`, `commandErrors` using the actual engine model/registry/validators; errors include command IDs for node navigation. |
| `animation.render.start` | `project`, optional `path` | Validates, writes a temporary job project copy with MP4 output settings under `logs/animation-graph/jobs/<jobId>/`, invokes existing `AnimationStudioController::loadProject/startRender` callbacks and returns a `job`. CPU-only `bin/server` reports that the Vulkan app (`bin/app --serve`) is required. |
| `animation.render.status` | `jobId` | Returns the thread-safe status snapshot (`state`, `active`, `progress`, frame counters, `mp4Progress/mp4Total`, elapsed/ETA, messages, `videoAvailable`, `videoUrl` only when completed and the file exists, `outputDirectory`). Works while the app offline render loop bypasses normal update/agent task draining. |
| `animation.render.cancel` | `jobId` | Sets the render-loop cancel flag; the app calls existing `AnimationStudioController::cancelRender()`. |

`GET /animation/video?job=<id>` streams the confirmed MP4 with
`Content-Type: video/mp4`, `Accept-Ranges: bytes` and `Range`/`206` support;
it returns `409` until completion+availability, `404` for unknown jobs/missing
files and `400` if `job` is missing. `bin/server` installs an animation-only
text handler (existing `/state`/`/render` behaviour is unchanged); the Vulkan
app routes `animation.*` through `AgentController` with `animation.render.start`
on the render thread and status/cancel via the thread-safe bridge.

### Scene documents

| Command | Fields | Notes |
|---------|--------|-------|
| `scene.info`, `state` | — | full state snapshot |
| `scene.list` | — | open tabs |
| `scene.types` | — | registered procedural types (`main`, `open-world`, `dynamic-materials`, `test`, `music`, …) |
| `scene.switch` | `index` | deferred tab switch |
| `scene.close` | `index` | closes a tab (never the last one) |
| `scene.load` | `path` | loads a `.vkscene` scene document (validated recipe: builder `sceneType`, camera, lights, layer declarations, configuration/objects) through its builder, or a legacy binary `.scene` bundle (V5 restores its scene-owned lights/weather, V7 compression, V8 surface-effect store); content builds asynchronously |
| `scene.generate` | `type`, optional `shape`, `keepCamera`, optional `text` | regenerates the active tab; `text` (`character`, `font`/`fontPath`, `height`, `width`, `depth`) configures TestShape::Text |
| `scene.new` | `type`, optional `shape`, optional `text` | opens a new tab; `text` as above |
| `scene.save` | `path` | saves the active local scene as an editable V8 binary `.scene` bundle, including its own light collection, complete weather document, compression config and app SurfaceEffectStore document (legacy V7/older bundles load with empty effect stacks); if `path` ends in `.vkscene`, saves the tab's validated scene document recipe instead (recipes carry no octree snapshots; the built-in library lives in `assets/scenes/`). |

For `type:"test"`, `shape` is the `TestShape` index (the `Text` entry is the
last one). The optional `text` object selects that single glyph:

```json
{"cmd":"scene.generate","type":"test","shape":76,
 "text":{"character":"É","font":"assets/fonts/Rajdhani-Medium.ttf",
         "height":80,"width":0,"depth":24}}
```

`height`/`width` are actual glyph bounding-box metres (`width:0` preserves the
font aspect), `depth` is the full Z extrusion, and `character` is shaped by
HarfBuzz. The glyph is stamped through `text::GlyphDistanceFunction`, with its
own SDF and exact AABB, then rendered by the normal octree SDF path and test
scene material/lighting/shadows.

`contentReady` / `contentLoading` in `/state` or `scene.info` report build
progress. In-place `scene.load`/`scene.generate` rebuilds keep the transport and
the WebSocket connection alive (only the chunk-id stream is reset); poll
`scene.info` until `contentReady` is true. **Switching or closing a scene tab
changes the `LocalScene` object and restarts the scene server**, so an agent
must reconnect `/ws` and wait for `contentReady` before sending more commands.
The server toggle and port belong to the running process (not to the scene
document), so a loaded file can never move the agent API off the port it was
started on; an explicit `--serve=PORT` / `VULKAN_SERVE_PORT` always wins.

### Debug views

| Command | Fields |
|---------|--------|
| `debug.list` | — (returns `index` + `name` for every `DebugMode`) |
| `debug.set` | `mode` (index into `DebugMode`/`kDebugModeNames`) |

`debug.set` writes `Settings::debugMode`, i.e. the same selection the Settings
widget exposes; the next `/render` shows that view. Useful headless modes:
`50` per-layer octree SDF, `59` primary-ray effective LOD, `76` forest
coverage (green = Forest Floor group / OSM woodland), `77` raymarch hit LOD
(one hue per stored-cell level).

### Text (font-to-SDF)

| Command | Fields |
|---------|--------|
| `text.state` | — (returns the live text state and glyph/atlas stats) |
| `text.set` | optional `text`, `enabled`, `font`/`fontPath`, `reloadFont`, `height`, `width`, `depth`, `letterSpacing`, `wordSpacing`, `lineSpacing`, `position`, `rotation` (degrees), `scale`, `color:[r,g,b(,a)]`, `roughness`, `metallic`, `emission` |
| `text.clear` | — (empties the string) |

`height` is the typographic em size in metres; `width:0` preserves the font's
natural proportions; `depth` is the full extrusion. Each placed glyph gets its
own extruded SDF volume, container, world AABB and atlas record; repeated
characters reuse one cached SDF. The text object is app-global (like the
fire/smoke effect scene) and enabling it forces the SDF march on. Example:

```json
{"cmd":"text.set","text":"Vulkan","height":1.5,"depth":0.2,"position":[0,2,0],"color":[0.9,0.7,0.2,1]}
```

### Layers

| Command | Fields |
|---------|--------|
| `layers.list` | — |
| `layer.add` | `name`, `renderer` (`solid`, `water`, `video`) |
| `layer.remove` | `id` |
| `layer.setEnabled` | `id`, `enabled` |
| `layer.setImpostorEnabled` | `id`, `enabled` |
| `layer.rename` | `id`, `name` |
| `layer.setRenderer` | `id`, `renderer` |

Layer ids are stable for the lifetime of the scene and are what the commands
take; `index` is the positional order. Disabling a chunk-meshed layer frees its
GPU meshes immediately; re-enabling or changing the renderer repopulates it
progressively. Impostor-backed layers never chunk-repopulate: `enabled` (Render)
and `impostorEnabled` (Impostor) select real/billboard visibility instead.
`layers.list` also reports `impostor` (instance count, 0 when the layer has no
baked far-distance asset) and `impostorEnabled`. The nine global biome-tree
layers (ids 3..11) are shared by Main tabs (Lisbon/Madeira/Open World/Dynamic
Materials create their own scene-local layers with the same ids and names):
their Render
(`enabled`) and Impostor (`impostorEnabled`) gates work independently, but
`layer.remove` and `layer.setRenderer` reject the shared app-owned layers (they
are always solid), and a gate change refreshes the raymarch table and the
uploaded billboard assets.
Lisbon additionally creates five per-scene Solid layers named `Cristo Rei`,
`Ponte 25 de Abril`, `Castelo de São Jorge`, `Aqueduto das Águas Livres` and
`Padrão dos Descobrimentos`; they are ordinary listed layers with their own
near/far impostors. Keep both their Render and Impostor gates on for the automatic
hand-off, Render off + Impostor on for billboards at every distance, and Render
on + Impostor off for real geometry at every distance.

### Brush

| Command | Fields |
|---------|--------|
| `brush.list` | — |
| `brush.add` | any brush fields; appends a new entry and selects it |
| `brush.select` | `index` |
| `brush.set` | any brush fields on the selected entry |
| `brush.apply` | — (stamps the selected entry at its current transform) |
| `brush.stroke` | `from`, `to`, plus brush fields (swept stamp) |
| `brush.undo` | `layer`, optional `group` |
| `brush.clearHistory` | — |
| `mixer.list` | — (shared explicit-weight mixers and their material/weight pairs) |
| `mixer.set` | `id` (optional, `-1` creates), `name`, `materials`: `[[materialId, weight], …]` or `[{"material": id, "weight": w}, …]`; binds the mixer to the selected brush |

Brush fields accepted by `brush.add`/`brush.set`/`brush.stroke`:

- `sdfType`: `0` sphere, `1` box, `2` capsule, `3` octahedron, `4` pyramid,
  `5` torus, `6` cone, `7` cylinder, `8` tapered cylinder, `9` tapered
  capsule, `10` SVG extrusion, `11` tetrahedron, `12` prism
- prism shape (`sdfType` `12`): `prismSides` (clamped `3..256`), `prismRadius`
  and `prismHalfDepth` (clamped `>= 1e-4`)
- `mode`: `add`, `remove`, `paint` (or `brushMode`: `0/1/2`)
- `layer`: target layer id (default `0`)
- `material` / `materialIndex`
- `textureMixer`: shared explicit mixer id (`-1` disables); `textureMixerBlend`:
  fraction of an incoming mixer blended with an existing node composition (`0..1`)
- `position` / `translate` `[x,y,z]`
- `scale`: number or `[x,y,z]`; `radius` sets a uniform sphere radius
- `minSize` (octree sampling size), `renderEnabled` (false hides the brush preview and solid PAINT/REMOVE intersection while keeping the entry authorable/appliable; alias `render`), `opacity`, `hsv:[h,s,v]`
- `sweepMode` for `brush.apply` (uses `previousPosition`)
- `yaw`, `pitch`, `roll` or a quaternion in `orientation`
- `useInterpolation` + `interpolationFactor`
- `useEffect`, `effectType` (`0` PerlinDistort, `1` PerlinCarve,
  `2` SineDistort, `3` VoronoiCarve, `4` RidgedNoiseDistort,
  `5` RidgedNoiseCarve),
  `effectAmplitude`, `effectFrequency`, `effectThreshold`, `effectCellSize`
- `useSecondarySdf`, `secondarySdfType` (`0..14`), `secondarySdfDisplacement`,
  `secondarySdfRepeat`

Example — stamp a yellow swept sphere across the opaque layer:

```json
{"cmd": "brush.stroke", "from": [-90, 0, 0], "to": [90, 0, 0],
 "radius": 26, "minSize": 8, "mode": "add", "layer": 0,
 "material": 0, "hsv": [30, 0.6, 0.8]}
```

Paint an exact 50/50 Grass/Sand blend (materials 3 and 4) with a reusable mixer:

```json
{"cmd": "mixer.set", "name": "GrassSand", "materials": [[3, 0.5], [4, 0.5]]}
{"cmd": "brush.set", "textureMixer": 0, "textureMixerBlend": 0.5}
{"cmd": "brush.apply"}
```

Use the scene's world coordinates: camera positions and brush stamps share the
same space, so the easiest way to place a stroke is to query `state`, look at a
captured frame, and then aim the camera/brush at visible terrain.

### Render over WebSocket

```json
{"cmd": "render", "format": "png", "ui": false,
 "camera": {"position": [0, 300, 900], "target": [0, 0, 0], "fov": 55}}
```

The response contains `width`, `height`, `mime`, and `image_base64`. For large
frames `/render` over HTTP is usually cheaper (no base64 expansion).

## Minimal client

`scripts/agent_client.py` is a dependency-free example:

```bash
python3 scripts/agent_client.py state
python3 scripts/agent_client.py render /tmp/frame.png --pos 900,1200,1800 --target 0,0,0
python3 scripts/agent_client.py cmd '{"cmd":"layer.setEnabled","id":1,"enabled":false}'
```

## Security

The server binds all interfaces (`0.0.0.0`) and has **no authentication**:
anyone who can reach the port can edit the scene and write files via
`scene.save`. Run it on a trusted network or behind a firewall/tunnel.
