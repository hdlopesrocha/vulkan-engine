# Video Textures

Video clips become **animated materials**. Every clip owns one logical slot of
the engine's dedicated **video texture array**; materials of kind `Video` sample
that array through their `textureIndex` (the logical video slot), so several
materials can reference the same clip and clips can be loaded/unloaded at
runtime without touching the material texture arrays. Each logical slot owns
three physical array layers (the **upload ring**, see handbook chapter 22):
a frame samples the layer published by the most recently completed upload
while the next upload converts into a different
layer, so an upload never overwrites the layer a frame is reading.

The source file stays compressed; frames are decoded on demand for the timestamp
the playback clock asks for, converted to RGBA8 on the GPU and written into the
clip's next ring layer together with a derived roughness map. Every video shape
is an analytic SDF whose surface is displaced by the Albedo-derived height field
(see [Albedo-derived bump and carving](#albedo-derived-bump-and-carving)).

```
  raw masters (assets/videos/raw/…)
        │  scripts/convert_videos.sh (square, short GOP, tagged)
        ▼
  assets/videos/base|extra/*.mp4  ── make (staging, copy only) ──>  bin/assets/videos/base|extra/*.mp4
                                                                     │
  material: kind=Video, textureIndex=N ──────────────────────────────┤
                                                                     ▼
  worker thread (per clip)          main thread (per frame)              GPU
  ┌─────────────────────┐           ┌──────────────────────┐      ┌──────────────────┐
  │ demux + decode      │  publish  │ clocks, request the  │ copy │ packed YUV image │
  │ (vulkan/vaapi/sw)   │──────────>│ newest frame, submit │─────>│ (R8, 1.5 B/px)   │
  │ seek = keyframe +   │   slot    │ the upload (never    │      │        │         │
  │ decode to timestamp │           │ blocks)              │      │ compute shader   │
  └─────────────────────┘           └──────────────────────┘      │ next ring layer  │
                                                                  └──────────────────┘
                                                                           │
                       video shape pass (after solid + water) samples the ─┘
                       published ring layer through push-constant params.x
```

## Assets

The video path needs the FFmpeg **development** libraries
(`libavformat-dev`, `libavcodec-dev`, `libavutil-dev`, `libswscale-dev`; run
`make video-deps`, or `make install` for the full toolchain). The build probes
them through `pkg-config`: without them `VideoTextureService` compiles to a
stub, the demo video cube is disabled and the `VideoSphere` test shapes are
skipped with an explicit log error — they are never painted with a rock
stand-in. After installing the packages, the next build recompiles the video
service automatically (the Makefile remembers the optional-dependency probe
results).

`assets/videos/base/` holds the 3 committed **converted** clips loaded by `MyApp` at
setup. `assets/videos/extra/` is the optional local **converted** library (ignored by
git because it can be large). Raw masters live in `assets/videos/raw/base/` and
`assets/videos/raw/extra/` (ignored) and are never read by the engine.

`scripts/convert_videos.sh` does all conversion. `make videos` converts the
default set and `make videos-extra` adds the local library. Every normal build
then stages the converted clips into `bin/assets/videos/` (a copy, no ffmpeg), so the
app always sees texture-ready assets and never a raw master. `make clean`
removes `bin/`; the next build restores `bin/assets/videos/` automatically.

| Setting | Value | Why |
|---|---|---|
| size | 1024×1024 (square center crop) | matches the default texture-array size, so a clip maps 1:1 onto a video-array slot |
| codec | H.264, `-crf 26 -preset veryfast` | small files, hardware-decodable everywhere |
| GOP | `-g 30 -keyint_min 15 -sc_threshold 0` | short keyframe interval keeps seek latency bounded (≈0.5 s per seek at 30 fps) |
| pixel format | `yuv420p` 8-bit | the conversion shader assumes 4:2:0 8-bit input |
| audio | dropped (`-an`) | not sampled |

At runtime `VideoTextureService::listAvailableVideos()` discovers clips from
the folders `assets/videos/base` and `assets/videos/extra` relative to the working directory.
With the app started from `bin/` those are the staged converted clips; the same
folders in `../assets/videos/...` are scanned second (deduplicated by name) and hold
the converted clips committed in the repository. `assets/videos/raw/` is never
scanned. `VideoTextureService::listVideoFiles` and `findAssetDirectory` remain
available for simple directory scans.

Environment switches:

| Switch | Effect |
|---|---|
| `VULKAN_NO_VIDEO=1` | do not create the video service/array |
| `VULKAN_VIDEO_SLOTS=<n>` | logical video-slot capacity (default 8, max 32); the array allocates `n × 3` physical ring layers |
| `VULKAN_VIDEO_DEBUG=1` | diagnostics every 5 s |
| `VULKAN_VIDEO_BENCH=1` | decode/seek benchmark at startup |
| `VULKAN_VIDEO_BACKEND=auto\|vulkan\|vaapi\|software` | force a decode backend |
| `VULKAN_VIDEO_BLEND=<0..18>` | force the demo video cube material's blend mode at startup (A/B diagnosis; indices match `MaterialBlendMode`) |

Clips start playing and looping as soon as they load; pausing is an explicit
action in the Video Textures widget.

Memory: the video-specific cost per clip is one packed YUV image (≈1.5 MiB at
1024²) plus four host-visible staging buffers of the same size and, while
looping, the packed loop-frame cache (one more ≈1.5 MiB). The video array
is `slots × 3 ring layers × RGBA8` shared by all clips with a mip chain capped
at 8 levels (≈5.3 MiB per physical layer at 1024²; 1024² stops at 8×8; ≈127 MiB
for 8 slots × 3 layers). Every upload writes the frame into one ring layer's
base level and regenerates that layer's chain on the same upload command buffer,
so the colour and the ray-marched height field sample filtered levels instead of
aliasing single texels. The derived roughness array is one R8_UNORM channel per
physical layer with no mips (≈24 MiB at 8 slots × 3 layers / 1024²) and is
sampled through a `(R,R,R,R)` view, so the video shaders keep reading `.a` for
roughness.

The albedo array stays `RGBA8_UNORM` (linear values): sRGB storage images are
not expressible in SPIR-V/GLSL (`rgba8_srgb` is not a storage-image format
qualifier) and `VK_FORMAT_R8G8B8A8_SRGB` does not advertise
`VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT` on RADV, so `VideoYuvToRgba.comp` keeps
its explicit sRGB-to-linear step.

## Materials

`MaterialProperties` (mirrored by the GPU `Material` SSBO) gained:

| Field | Meaning |
|---|---|
| `kind` | `Texture` (scene arrays), `Video` (video array slot), `Water` |
| `textureIndex` | layer/slot the material samples; `-1` = the material's own layer |
| `mappingOrigin` | `Angular` sphere: xyz center, w radius |
| `blendMode` | `Normal` + 19 Photoshop-style modes |
| `videoBump` | `VideoBumpSettings`: enable, extraction, transformation + parameters, contrast, offset, strength, signed world height scale and world-space spatial scale |

The texture-coordinate technique is a **per-vertex** value
(`Vertex::textureType`, `TextureType` in `src/core/math/TextureType.hpp`) painted by the
`BrushPainter` (`paintTextureType`) and assigned per shape in `HeightmapIslandTerrain`;
the vertex carries the matching UV (`paintUV`, default `(0, 0)`). `Triplanar`
derives its UVs from the world position on the GPU, so a triplanar vertex is
written with `texCoord = (0, 0)`; `ProjectionX/Y/Z` and `Angular` are also
evaluated in the shader, and only `Custom` consumes the painted UV. `Angular`
maps the world position into spherical coordinates around the material's
bounding volume (`center`, `radius`). Every technique is implemented in
`shaders/includes/TextureMapping.glsl` and used by the solid, displacement, RT
and video-layer shaders; the per-vertex type is threaded through the GPU octree
topology packer too. There is no per-material technique field.

All shapes in `HeightmapIslandTerrain` keep triplanar mapping (the default painter
type). The VideoSphere and VideoCube test materials use one Albedo repeat per
40 m (the sphere radius / cube half extent): their **Spatial Scale** defaults to
40 m and the colour UV scale is derived from that same value, so the visible
video pattern and the raymarched relief align.

`TestShape::VideoSphere1`, `VideoSphere2` and `VideoSphere3` are three separate
catalogue entries; each selects a dedicated **Normal-blended** video material
for slots 0..2 and the analytic-SDF test-sphere pass in `VideoRenderer`. The
catalogue stamps no octree geometry for these entries: the pass ray-marches the
displaced sphere (radius 40 at the origin, one triplanar colour repeat per 40 m
radius) and writes its colour and real depth into the video target, so the
silhouette itself changes with the height field.

`TestShape::VideoCube1`, `VideoCube2` and `VideoCube3` are the cube counterparts:
each selects the same dedicated Normal-blended material/slot as the matching
sphere and the analytic-SDF cube pass in `VideoRenderer`. The catalogue stamps
no geometry; the pass ray-marches a displaced cube (half extent 40 at the
origin) with `sdBox` offset by the Albedo height field, so cube faces show the
same video-driven bumps and the silhouette is displaced.

The original demo `TestShape::VideoCube` uses the same analytic cube pass. It
keeps its separate `Screen`-blended video material (slot 0), its 128 m
catalogue box (centre at the origin, half extent 64) and its default camera, but
the old octree raster path is gone: the catalogue stamps no geometry for it
either, and the cube pass intersects the displaced box and writes colour plus
true depth. Keeping its material separate means its Screen compositing does not
wash out Video Sphere 1 (they share video slot 0).

The Materials widget (Textures panel) edits the material kind, the video slot,
the Angular center/radius and the blend mode. UV scale is not a material
property: it is painted per vertex by the scene's TextureCoordPainter. The
**Bump & Carving** controls live in the Video Textures widget; see below.

### Per-frame material maps

A video material's albedo is the current video frame; a roughness/specular map
is derived from that frame once per uploaded frame by `VideoYuvToRgba.comp`
(image analysis of the luma channel, no per-pixel decode cost). It lives in a
second array with the same logical slots and physical ring layers:

| Channel | Map | Use |
|---|---|---|
| `R` | roughness (high-contrast detail becomes glossier) | specular exponent/strength multiplier |

The array is `R8_UNORM`, one mip, one channel per physical layer. The sampled
array view remaps `(R,R,R,R)`, so `VideoTestShape.frag` / `VideoTestCube.frag`
keep reading `.a` unchanged; the storage views keep the identity mapping for
`imageStore`. The Textures panel's Roughness tab previews the same channel of
the currently sampled ring layer; there is no derived normal or height map.

Everything else keeps the material defaults (`ambientFactor` 0.4,
`specularStrength` 0.5, `shininess` 32, `roughnessFactor` 1, AO on), so the
video surface is lit like a normal solid material.

### Albedo-derived bump and carving

Albedo is the only original texture input for the relief. The fragment shader
generates one scalar height value per Albedo sample, transforms it, then
reconstructs the world-space shading normal from the central differences of the
final height field. No new bump, height, normal, roughness or displacement
source texture is introduced, and the Albedo colour itself is preserved.

The full pipeline is:

1. World-space surface position (`fragPosWorld`) with one world unit = one metre.
2. Sample Albedo at the material's slot.
3. Extract a scalar: Rec. 709 **Luminance**, **Red**, **Green**, **Blue**,
   **Maximum RGB**, **Minimum RGB** or HSV **Saturation**.
4. Apply the selected transformation: **Linear**, **Power** (exponent),
   **Smoothstep** (edge 1/edge 2), **Threshold** (value), **Levels** (minimum/
   maximum) or **Contrast**.
5. Apply the independent **Contrast Multiplier** around the 0.5 midpoint.
6. Add **Height Offset** (default -0.5, which centres the relief around the
   base surface), multiply by **Bump Strength** (default 1.0), then by the
   signed **World Height Scale** (default +10 m, range -100..100 m in 0.1 m
   steps). The result is the final scalar height field in metres.
7. **Intersect the displaced surface.** Every video shape is an analytic SDF
   (`VideoTestShape.frag` sphere, `VideoTestCube.frag` cube) whose zero level
   set is `F(p) = baseSDF(p) - H(proj(p))`. `H` is the final signed height in
   metres; it is sampled on the undisplaced base surface so the pattern stays
   locked to the shape. The camera ray is marched through `F` in four-sample
   batches (32 samples plus 4 bisections when bump is active; 256 plus 8 when
   it is off), bounded by the exact height interval for the sphere (outer
   `radius + hMax`, inner `radius + hMin`; the closest-approach clamp applies
   only when the ray reaches `radius + hMin`) and by the outer box
   `halfExtent + max(hMax, 0)` for the cube (plus the `halfExtent + hMin`
   inner cutoff only when `hMin > 0`); the first crossing is the visible
   surface. The four height
   fetches of a batch are issued before any result is used, the clamped bump
   controls are decoded once per fragment, and the projection axis comes
   directly from the largest `|normal|` component. Its base position drives
   the colour/roughness UV, its world position drives lighting and
   `gl_FragDepth`. There is no raster mesh or base-depth fallback.
8. Reconstruct the shading normal from the same field at the hit:
   `shadingN = normalize(baseNormal - tangent * dH/du - bitangent * dH/dv)` with
   central differences over two texels of the displayed colour mip, clamped to
   2%-10% of the Spatial Scale. Positive height raises, negative world scale
   carves, and a zero scale or the disabled toggle keeps the base surface and
   geometric normal. The ambient height modulation reads the final field, so
   Height Offset shifts the baseline visibly.

The original `VideoCube`, the three VideoSphere and the three VideoCube test
entries all use this same displaced-SDF path; the cube pass receives the
original's half extent 64 and the test shapes' 40 m through the push constants.
Positive heights raise the silhouette and negative heights carve it; the
passes are described under [Video layer](#video-layer).

The **Spatial Scale** control (default 10 m; the VideoSphere and VideoCube test
materials default to 40 m so one repeat spans the sphere radius or cube half
extent) is the world-space size of one Albedo repeat: the pattern is metric,
stable while the camera moves and independent of screen resolution or object
dimensions. It is deliberately separate from the signed **World Height Scale**,
which is the relief amplitude. The analytic video shaders project the base
surface with one triplanar repeat per Spatial Scale, and the colour mapping and
the height field share that scale, so the visible pattern and the raymarched
relief align.

| Control | Default | Range / step |
|---|---:|---|
| Enable Bump | On | On/Off |
| Extraction Mode | Luminance | Luminance, Red, Green, Blue, Maximum RGB, Minimum RGB, Saturation |
| Transformation | Linear | Linear, Power, Smoothstep, Threshold, Levels, Contrast |
| Power Exponent | 1.0 | 0.1..8.0 |
| Smoothstep Edge 1 / Edge 2 | 0.0 / 1.0 | 0..1 each, reversible |
| Threshold Value | 0.5 | 0..1 |
| Levels Minimum / Maximum | 0.0 / 1.0 | 0..1 each |
| Contrast Multiplier | 1.0 | 0..4 |
| Height Offset | -0.5 | -1..1 |
| Bump Strength | 1.0 | 0..4 |
| World Height Scale | +10 m | -100..+100 m, 0.1 m step |
| Spatial Scale | 10 m (40 m for VideoSphere = radius) | 0.1..1000 m |

Every control is in the Video Textures widget, updates the packed Material SSBO
immediately and preserves each transformation's parameters while switching
modes. Ambient occlusion is unchanged and independent of this system.

In the Textures panel a Video material shows the **live** video frame in the
Albedo tab and the derived **Roughness** map in the Roughness tab (the
Normal/Height tabs are hidden for Video materials because those maps are not
stored), and the Texture column lists the loaded clips as live thumbnails.
Clicking a thumbnail
assigns that clip to the current material (kind becomes Video) and starts it
with looping enabled; Play/Pause/Loop controls sit next to the list, and
**Select video cube material** jumps to the demo cube whose video-layer
compositing applies the material's blend mode, and **Focus video cube** moves
the camera in front of it. Blend modes are composited by the video layer: a
material on solid-layer geometry (or the raw video/derived preview) will not
show the change. This is also why the preview is
no longer a frozen material-array layer: it samples the same video array the
scene does.

### Blend modes

`shaders/includes/BlendModes.glsl` implements, in shader, the 19 modes selectable
per material: Darken, Multiply, Color Burn, Linear Burn, Darker Color, Lighten,
Screen, Color Dodge, Lighter Color, Overlay, Difference, Exclusion, Subtract,
Divide, Hue, Saturation, Color, Luminosity (plus Normal).

Because a forward draw cannot read the destination it blends with, materials of
kind `Video` are rendered by the **video layer** (see below) into their own
target and composited by the post-process pass, where every mode is applied
against the finished scene color. The frame therefore composites as
**Solid → Water → Video**.

The blend-mode field is editable on every material (texture/water/video kinds),
but the shader-side mode application happens in the video-layer composite: the
solid and water passes write opaque/alpha-blended coverage without reading the
destination, so their materials keep the layer's fixed compositing. Use a Video
material (any material can be switched to kind Video in the Materials widget,
including several materials sharing one clip slot) when a Photoshop-style blend
mode is needed.

## Video layer

`src/render/passes/video/VideoRenderer` owns a color+depth target per frame and
draws the active video shape after solid and water. Video materials are no
longer rasterized as octree geometry: the original `VideoCube` and the
`VideoSphere1/2/3` / `VideoCube1/2/3` entries are all analytic displaced SDFs
drawn with `VideoTestShape.frag` or `VideoTestCube.frag` on a fullscreen
triangle. `MyApp` forwards the active Test-scene shape, material and logical
slot through `VideoRenderer::setTestShape()`; for the slot it forwards the
**physical** ring layer returned by `VideoTextureService::sampleLayer()`, so the
shape samples the layer published by the most recent completed upload while the
material still references the logical slot. The SDF shaders read that layer
from push-constant `params.x` exactly as they read the material's slot before
the ring; neither the shader interface nor the material ABI changed.

The pass intersects the displaced sphere
`F(p) = length(p - centre) - radius - H(dir(p))` or cube
`F(p) = sdBox(p - centre, halfExtent) - H(dir(p))` with the camera ray. The hit
point and depth come from that displaced implicit surface; `H` is sampled on
the undisplaced base sphere/cube so the bump and colour patterns stay locked to
the surface, and it uses the same Albedo extraction/transformation pipeline.
The sphere march is bounded by the material's exact height interval (outer
`radius + hMax`, inner `radius + hMin` when positive); the closest-approach
clamp only applies when the ray reaches that minimum surface radius, because
carving makes the surface non-convex and a grazing ray can still hit a raised
back-side lobe. The cube march is bounded by the outer box
(`halfExtent + max(hMax, 0)`), with the inner box (`halfExtent + hMin`) as an
extra cutoff only for raised shells (`hMin > 0`); with carving it marches to
the outer box exit instead of the corner-radius chord. Both march in four-sample
batches (32 samples with 4 bisections when bump is active, so the fetches
overlap; for raised shapes the bounds match the sampled LOD; 256 samples with 8
bisections when bump is off, where there are no fetches). The geometry march
uses a stable LOD of
`log2(0.10 * textureSize)` so texel static cannot fold into the silhouette; the
shading normal instead reuses the colour sample's queried screen-space mip
(two-texel span, clamped to 2%-10% of the Spatial Scale), so the sampled ring
layer is bumped and shaded from exactly the video texels that are displayed. It
writes:

- `rgb` = the lit video colour (linear, like the albedo arrays),
- `a` = `(blendMode + 1) / 32`, with `0` meaning "no video" (cleared pixels),
- depth = the displaced hit surface depth.

The original `VideoCube` uses half extent 64, the origin and its Screen-blended
material (video slot 0); the six analytic entries use radius/half extent 40 and
their reserved Normal-blended materials. Because the catalogue stamps no octree
geometry for any video shape, this pass is their only draw. There is no raster
path or fallback.

The post-process composite (`PostProcessRenderer.frag`) decodes the mode,
occludes the video fragment against the solid/vegetation depth, and applies the
blend mode. Water is intentionally composited before the video layer.

The pass is gated on `VideoRenderer::hasActiveShape()` (handbook chapter 22):
while no video shape is selected the pass is not recorded at all — no full-resolution clear, no layout transitions, no draw —
and `MyApp` binds the renderer's 1x1 alpha-0 dummy (laid out
`SHADER_READ_ONLY_OPTIMAL`) for both composite video inputs. Alpha 0 decodes as
"no video", so a target left over from a scene that had an active shape cannot
appear after switching to one without a shape, and the benchmark reports
`video=0` for the skipped interval.

The layer is drawn on the main command buffer after all async passes have been
submitted (their timeline waits are part of the main submit), so it sees the
ring layer published by the last completed upload and the frame's scene
uniforms. It does not wait for an upload that is still converting; that upload
becomes visible through `sampleLayer()` once its fence retires and the next
`update()` publishes it.

## Decoding backend

The backend is probed per clip, best first:

1. **Vulkan Video** — libavcodec's `vulkan` hwaccel
   (`VK_KHR_video_decode_queue` + the codec's decode extension).
2. **VAAPI** — the first `/dev/dri/renderD*` node.
3. **software** — libavcodec's CPU decoders.

Device creation is not proof that a codec can decode with a backend (Vulkan
Video advertises `AV_PIX_FMT_VULKAN` even when the decode extension is missing,
and libavcodec silently falls back to software), so the negotiated pixel format
confirms the backend per clip. A failed candidate is dropped for the session and
the next one is tried; the result is reported in `VideoState::backend` and logged
once per clip.

## Decoding and seeking

* A clip is never fully decoded: only the codec's reference frames and the
  packed YUV image of the last published frame exist. A looping clip also keeps
  one packed frame near the clip start (the **loop-frame cache**, ≈1.5 MiB at
  1024²): on a loop wrap the worker publishes it straight from CPU memory (one
  non-blocking staging slot) and then seeks/decodes in the background, so the
  loop point no longer waits out the keyframe seek. The cache never grows with
  the clip length and is only filled while looping is enabled.
* The clock advances by `frameDelta × rate`. While the decoder is behind,
  requests are capped at 30 Hz so a 60 fps clip cannot supersede every worker
  attempt before it decodes a frame.
  A small forward update keeps the current target, finishes the frame already in
  flight and publishes it, then serves the newest target. Only a backwards
  target more than one frame behind the last decoded position (loop wrap, user
  seek) or one more than ~0.5 s ahead makes the worker seek; a target up to one
  frame behind is covered by decoding the next frame. That tolerance removed the
  seek storm where alternating requests landed just behind the frame the worker
  had decoded ahead to (each such seek cost ~0.1–0.4 s in practice). A real seek
  is cheaper than decoding a long run. When the decoder is fully caught up
  (no request outstanding, no queued frame and no upload in flight) the request
  interval drops to the clip's native frame interval, so 60 fps playback is no
  longer halved by the 30 Hz floor; a pending request is not superseded by a
  target it already covers.
* A seek maps to the closest preceding keyframe (`AVSEEK_FLAG_BACKWARD` +
  `avcodec_flush_buffers`) and decodes forward to the requested timestamp;
  forward playback needs no seek. `VideoState::seeks` counts the seeks that
  actually executed (worker seek branch, explicit seek or benchmark seek).
* Only the newest published frame is uploaded: if decode/pack outran the GPU,
  the older queued frames are dropped and their staging slots returned
  (`uploadsCoalesced`). Two uploads may still be in flight (four staging slots),
  so decode, pack and upload overlap instead of serializing on one fence
  round-trip.
* Requests for an already materialized timestamp are answered from the
  published frame (cache hits).
* VFR is handled through `best_effort_timestamp`: the materialized timestamp,
  not the clock, drives the next staleness test.
* While a frame is not ready the material keeps sampling the previous one — the
  render loop never waits.

### Visibility

`MyApp::preRenderPass` forwards whether a video shape is active through
`VideoTextureService::setVisible()` (the Test video sphere/cube entries are the
only ones that draw through the video layer). While no video shape is visible —
Main, Lisbon, or any Test shape without a video material — every clip keeps
advancing its playback clock but requests, decodes and uploads nothing, and
queued frames are dropped with their staging slots released. The per-clip
`uploadsSkippedInvisible` counter records that skipped work (dropped frames and
suppressed clock requests). Becoming visible again issues one fresh request per
clip for its current clock, so a clip that ran off-screen resumes at the right
timestamp with a single seek instead of a clock-length decode run.

Pausing is independent of visibility: a paused clip starts no new decode work
(`uploadsSkippedPaused`) but still uploads the frame it already requested so the
pause point is exact, and hiding/showing a paused clip never stalls the
transition. The widget preview samples the video array, so it only animates
while a video shape is visible.

## Deterministic offline rendering

`AnimationStudioController` brackets every offline render with
`VideoTextureService::beginDeterministicPlayback()` and
`endDeterministicPlayback()`. Beginning saves the live clock/playing/looping/
rate state per clip, waits for the GPU/command-buffer pump to drain, resets
each clip clock to zero and the upload ring/current layer to layer 0, and stops
worker requests. During deterministic mode `MyApp::syncVideoTextureVisibility()`
publishes the active Test-shape video visibility before `MyApp::update()` so
the service sees the correct gate on the same frame; `update(dt)` advances the
fixed clock, selects the frame at/after the requested PTS, decodes it with a
fresh single-threaded software decoder (`decodeFrameAtSoftware`) independent of
the async worker/backend state, uploads through the normal ring/conversion/mip
path, waits for that upload's fence, processes pending command buffers and
publishes the layer before the composite is recorded. Media with no video
shape still skips decode/upload work. Ending restores clocks and wakes the
asynchronous workers for interactive playback. This mode is what makes video
scenes reproducible across repeated and direct-start offline renders.

## Upload ring and synchronization

Each logical slot owns three physical array layers (`VideoTextureService::
kLayerRing`). Uploads rotate through them; a frame samples the layer published
by the most recently completed upload, and a new upload never targets that layer
or a layer another upload still writes (`ringBusy`, at most two uploads in
flight). The material ABI is unchanged: `VideoState::slot` and a material's
`textureIndex` stay logical, and `sampleLayer(slot)` maps them to
`slot * kLayerRing + ring` for `MyApp` and the previews.

Uploads are recorded on the main thread (`update()`, after present) and
submitted through `submitCommandBufferAsyncToQueue` on the graphics queue:

* **read-before-write** — the submit waits on the newest frame-timeline value
  recorded by `update()`, so the conversion cannot overlap any frame submitted
  so far (and therefore cannot overwrite a layer an in-flight frame samples).
  The upload is queued after the current frame, so this wait is already
  satisfied by queue order and adds no GPU bubble. An older history entry is
  *not* safe: publication lag can keep one ring layer current for more than
  three frames, so `kRing`-updates-ago does not bound which frames sampled it.
* **write-before-read** — an upload signals the service's persistent
  `uploadTimeline` at a fresh value instead of a per-upload binary semaphore.
  The deferred fence callback records the completion (and clears `ringBusy`);
  `updateVideo()` then registers the timeline wait for that exact value with
  the next frame submit and publishes the ring layer as `currentRing`. The
  first frame that can sample the new layer therefore waits on the upload that
  produced it, while the frames in between sample the previous layer without
  waiting. The per-upload binary semaphore and its `m_extraWaitSemaphores`
  frame-wait registration are gone; the submit keeps its fence for the
  stable-id staging release and completion record.
* The frame submission dependency is registered through
  `VulkanApp::addCompositeTimelineWait()`; publication is delayed to the main
  thread (instead of the deferred callback) so a frame can never observe a new
  layer between its upload completing and its timeline dependency being queued.
* The staging slot is released from a `deferDestroyUntilFence` callback that
  resolves the clip by a stable `Video::id`, not by its position in the loaded
  vector. A load/unload between submit and fence retirement therefore releases
  the correct clip's staging slot exactly once; a callback that finds its clip
  retired (or the service shut down) is a no-op. The layer's tracked layout is
  set at record time, so a layer reused by a newer clip is never touched by an
  older callback.
* The command buffer transitions the packed image
  `SHADER_READ_ONLY → TRANSFER_DST → SHADER_READ_ONLY` and the target ring layer
  `SHADER_READ_ONLY → GENERAL → TRANSFER_DST → SHADER_READ_ONLY`; each physical
  layer has its own albedo/derived storage views, layouts and conversion
  descriptor set.
* Unloading joins the worker first. If one of the clip's uploads is still in
  flight, the black clear of all three ring layers is deferred until that
  upload retires and is skipped entirely when a newer clip already claimed the
  slot (the new clip primes the whole ring on load). The clear is synchronous
  on the graphics queue, so it executes after the clip's last submitted upload.
  The clip's GPU objects stay registered with the app's resource manager and
  its `Video` object stays alive until the service is destroyed, so no deferred
  callback can observe a dangling slot.

On a device with a single graphics queue (for example the RADV Renoir used for
the R8 measurements) the upload is still queued between two frames, so the
ring removes the per-upload frame wait and object churn but cannot overlap the
upload with a render pass in hardware; a concurrent queue would be needed for
that and is not part of this change.

## Playback control

The **Video Textures** widget lists the loadable clips (`Load`/`Unload`), the
loaded clips with their slot, backend, codec, resolution, clock, instrumentation,
and offers play/pause, loop, rate, seek, "Play all"/"Pause all", a shared clock
for synchronizing several clips, and "Log diagnostics". The same panel also hosts
the **Bump & Carving** section that edits the selected material's
`VideoBumpSettings` live. The same playback operations exist on the service
(`setPlaying`, `togglePlaying`, `setPlayingAll`, `setLooping`, `setRate`, `seek`,
`seekAll`, `loadVideo`, `unloadVideo`). Visibility is driven by the renderer
(`setVisible`), not by the widget.

## Diagnostics

* `VULKAN_VIDEO_DEBUG=1` — per-clip line + total every 5 s: logical slot and
  currently sampled physical `layer`, backend, clock, visibility,
  decoded/submitted/completed frames and uploads/s, seeks, cache hits (including
  loop-cache hits), coalesced frames, skipped work (invisible / paused),
  superseded requests, average decode/seek latency, CPU stage timings, last
  upload CPU time and GPU/staging bytes.
* `VideoTextureService::logDiagnostics()` — the same dump on demand, including
  a second stage line per clip (`convert`, `mip`, `submit`, `uploadLatency`)
  and the comparison against a naive all-frames-resident RGBA implementation.
* `VULKAN_VIDEO_BENCH=1` — sequential decode throughput, random seek+decode
  latency, the confirmed per-clip backend/codec, resident bytes vs. a fully
  decoded copy.

Upload counters are split at the submit boundary: `framesSubmitted` increments
when the upload command buffer is handed to the queue, `framesUploaded` when its
fence retires (the point at which the material can sample the frame). The
`convert` / `mip` / `submit` / `uploadLatency` timings are **CPU-side**: record
time of the conversion dispatch, record time of the mip chain, the submit call
and the latency until the deferred fence callback. GPU timestamps for the
conversion dispatch, the mip blits and the upload copy are not measured yet —
the profiler's `video` interval only covers the video render pass, so no
upload GPU time is reported (and none is estimated).

### Measured on the development machine

AMD Radeon 680M (RADV), FFmpeg 6.1.1, 1024² H.264 clips from `make videos`:

| Clip | sequential decode | random seek + decode | resident video bytes | naive all-frames RGBA |
|---|---|---|---|---|
| 60 s @ 30 fps | 173 fps (5.8 ms/frame) | 112 ms | 4.5 MiB | 7200 MiB (0.06 %) |
| 10 s @ 24 fps | 183 fps (5.5 ms/frame) | 92 ms | 4.5 MiB | 960 MiB (0.47 %) |

The seek latency is dominated by the keyframe interval (a seek decodes at most
one keyframe-to-target run, ≈1 s of video at a 30-frame GOP).

## Build requirement

The backend is optional: the Makefile enables it when
`pkg-config --exists libavformat libavcodec libavutil libswscale` succeeds
(`-DHAVE_FFMPEG`). Without it the engine builds and runs unchanged;
`VideoTextureService::backendCompiledIn()` returns false and the log says video
textures are unavailable.
