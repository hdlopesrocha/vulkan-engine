# Vulkan Engine

![Screenshot](screenshot.png)

A real-time 3D terrain and scene rendering engine built with modern Vulkan (targeting 1.4, compatible with 1.3 through runtime feature detection) and C++23. Procedural geometry is generated from Signed Distance Functions; terrain and water are rendered by a fullscreen octree SDF raymarcher (Surface Nets remains available for offline/export paths). Rendering is a hybrid rasterization + raymarching pipeline covering terrain, water, vegetation, SDF-raymarched shadows, atmospheric sky and GPU impostors.

Terrain supports **true raymarched displacement mapping**: a per-material height offset is folded into the SDF (`F(p) = d_original(p) - h(p)`) and the camera/shadow rays intersect the actual displaced zero set, so silhouettes, depth, normals, AO and shadows move with the geometry. It does not require tessellated meshes or permanent octree subdivision. See [docs/raymarch-displacement.md](docs/raymarch-displacement.md) for the math, conservative traversal, triplanar mapping, depth/shadow integration and performance limits.

Displacement can come from a material height texture or from a **GPU-only secondary SDF**: triangular/hexagonal scale patterns, animated Perlin noise, animated Voronoi cells, or rotating tetrahedron/cube/octahedron/dodecahedron/icosahedron reliefs, all oriented and advected by the brush drag velocity. Each brush carries a segment `(time, 3D velocity, intensity)`; dragging with the keyboard/gamepad/nunchuk refreshes it from the controller delta and stick/trigger magnitude. The secondary SDF can **displace** the primary surface or combine with it through **union, intersection or subtraction** (selectable per material/brush); the pattern is evaluated live on the GPU, never stored in the octree. The catalogue's `SweptDirectionalSphereTriangles`, `SweptDirectionalSphereHexagons`, `SweptDirectionalSpherePerlin`, `SweptDirectionalSphereVoronoi`, `SweptDirectionalSphereTetrahedron`, `SweptDirectionalSphereCube`, `SweptDirectionalSphereOctahedron`, `SweptDirectionalSphereDodecahedron` and `SweptDirectionalSphereIcosahedron` objects demonstrate all patterns on zero-radius-to-full-radius swept spheres.

---

## Build and Run

### Prerequisites

- Linux with Vulkan SDK and GPU drivers installed
- `g++` with C++23 support
- `libglfw3-dev`, `libjpeg-dev`, `libgdal-dev`, `libz-dev`
- `pkg-config`
- Vulkan validation layers (`VK_LAYER_KHRONOS_validation`)
- `glslc` or `glslangValidator` for shader compilation

### Build

```sh
# Debug build (no optimizations, debug symbols, validation layers)
make debug

# Release build (O3 optimizations, ImGui enabled)
make -j8 all

# Headless CPU-only server (chunk streaming / Blender export, no Vulkan/UI linkage)
make server
# Same launcher, but hands over to bin/app for Vulkan rendering + the agent API:
bin/server --vulkan --port 8090 [--scene scenes/foo.scene]
```

Compiled shaders are placed in `bin/shaders/`, the application binary in `bin/app`, and resources are expected relative to `bin/`.

### Run

```sh
make run        # Release build + run
make run-debug  # Debug build + run
```

### Agent / remote-control server

The engine can run as a headless Vulkan host and expose its live scene to an
external agent over HTTP + WebSockets:

```sh
make serve-debug                 # debug build; :8090 by default
make serve                       # release build
VULKAN_SERVE_PORT=8091 make serve-debug
```

An agent can then download rendered frames and drive the camera, brush, layers
and scene documents without any UI:

```sh
wget -O frame.png http://localhost:8090/render
curl -s 'http://localhost:8090/render?format=jpg&pos=900,1200,1800&target=0,0,0' -o frame.jpg
python3 scripts/agent_client.py state
python3 scripts/agent_client.py cmd '{"cmd":"camera.lookAt","target":[0,0,0]}'
python3 scripts/agent_client.py cmd '{"cmd":"brush.stroke","from":[-90,0,0],"to":[90,0,0],"radius":26}'
```

`/state` returns the scene/camera/layers/brush snapshot, `/render` captures the
real Vulkan frame on demand (PNG or JPEG, optional camera override), and the
`/ws` WebSocket accepts JSON text commands alongside the existing binary chunk
stream. See [docs/agent-api.md](docs/agent-api.md) for the full protocol.

### Validation

Debug builds enable Khronos validation and synchronization validation. GPU-assisted validation can be enabled per run:

```sh
VULKAN_GPU_ASSISTED=1 make run-debug   # output is already teed to logs/run.log
```

`make run` / `make run-debug` tee the app's stdout and stderr to
`logs/run.log`, and `make` / `make -j8 debug` tee the build to
`logs/build.log`. Never add your own `> logs/... 2>&1`: it duplicates or
truncates those files. See [Agent workflow: logs and captures](#agent-workflow-logs-and-captures).

---

## Agent workflow: logs and captures

Agents (and the test scripts) produce a lot of logs and screenshots. They are
per-run artifacts, not repository content, so they all live in a **git-ignored
folder** and are never committed. This is the standard behaviour for any
agent-generated output:

| What | Where | Ignored by |
|------|-------|-----------|
| Build output | `logs/build.log` | `*.log` |
| Run output | `logs/run.log` | `*.log` |
| Per-feature captures + logs | `logs/<area>/` | `*.log`, `/logs/**/*.png` |
| Machine-readable result tables | `logs/<area>/summary.csv` | `/logs/**/*.csv` |
| Report builds | `docs/*.pdf`, `*.aux`, `*.toc` | `*.pdf`, `*.aux`, `*.toc` |

Rules:

- **Never write an image outside a `logs/<area>/` folder.** No new PNGs in the
  repository root, in `docs/`, or next to sources. (The pre-existing
  `docs/renderdoc/data/` dataset is committed report *input*, not agent output;
  it predates this rule.) The ignore rule is exactly `/logs/*/*.png`, so
  captures must sit **one level deep**: `logs/atmosphere/x.png` is ignored,
  `logs/atmosphere/deep/x.png` is not.
- **One folder per feature area** (`logs/atmosphere/`, `logs/stars/`,
  `logs/displacement/`, ...). Keep the file names stable (`<case>.png`) so a
  re-run overwrites instead of accumulating.
- **Keep the log next to the image.** A capture without its `run.log` cannot be
  explained later; the test scripts write `<case>.log` and `<case>.png` as a
  pair.
- **Do not copy captures into `docs/`.** Documentation references them by
  relative path (`\includegraphics{../logs/atmosphere/report_noon.png}` in a
  LaTeX report, `![](../logs/stars/night.png)` in Markdown). The rendered PDF is
  itself a local, ignored build artifact (`*.pdf`), so a fresh clone rebuilds it
  from sources.
- **Do not redirect `make` output yourself.** `make -j8 debug` writes
  `logs/build.log`, and `make run` / `make run-debug` write `logs/run.log`.
- **Prefer the sanctioned headless exit over killing the app.**
  `VULKAN_BENCH_EXIT_AFTER=<frames>` renders N ready frames, writes
  `bin/screenshot.png` (inside the ignored `bin/`) and exits cleanly, so a
  capture is reproducible; copy that file into `logs/<area>/` afterwards.

A minimal capture loop looks like this (the pattern used by
`scripts/test_atmosphere.sh`, `scripts/test_sky_stars.sh` and
`scripts/test_sky_celestial.sh`):

```sh
OUT=logs/my-feature
mkdir -p "$OUT"
for case in baseline variant; do
    ( cd bin && rm -f screenshot.png
      # ./app does not tee; redirect the BINARY, never `make`.
      env SOME_VULKAN_FLAG=1 VULKAN_HIDE_UI=1 VULKAN_BENCH_EXIT_AFTER=4 \
          timeout 900 ./app > "../$OUT/$case.log" 2>&1 )
    grep -qE 'Validation Error|VUID-' "$OUT/$case.log" && { echo "FAIL: $case"; exit 1; }
    cp bin/screenshot.png "$OUT/$case.png"
done
```

Verify the convention held before finishing:

```sh
# No images staged or untracked outside the ignored capture folders:
git status --porcelain | grep -E '\.(png|jpe?g)$'    # must print nothing
# A capture path really is ignored:
git check-ignore -v logs/atmosphere/report_noon.png
```

## Blender Export

**File -> Export to Blender (.blend)...** (or the button in the *Octree
Explorer* widget) tessellates the current octree, writes the `.glb` source data
plus a JSON sidecar and a Blender 4.x setup script, then runs Blender
headlessly to save a **ready-to-render `.blend`**: terrain, water, grass tufts,
the solid renderer's triplanar material blending rebuilt as shader nodes
(per-vertex texture indices, up to three blended materials per face,
normal/roughness/AO maps, HSV tint), the engine camera and sun, and packed
textures. SDF effect instances (lava flames and smoke) are exported as proxy
objects when exporting from the app.

```sh
# re-run the setup from the source data (also renders / saves)
blender --background --python octree_blender.py -- octree.octree.json \
        --save-blend scene.blend --render preview.png
```

The headless server can produce the same export without a GPU for validation:
`./server --export-blend /tmp/octree.blend` (`--export-glb` writes only the
interchange file).

See [docs/blender_export.md](docs/blender_export.md) for the full workflow,
the shader-to-node-graph mapping, and the known limitations (lighting model,
water waves, static grass, SDF proxies, CPU-baked mixer noise).

---

## Rendering Architecture

### Dynamic Rendering

Every pass renders with dynamic rendering (`vkCmdBeginRendering` / `vkCmdEndRendering`) — there are no `VkRenderPass` / `VkFramebuffer` objects. Attachment load/store ops are selected per pass: shadow, water geometry and depth prepasses clear their own attachments, while passes that composite into existing targets use load operations.

- **Solid targets** — swapchain-format color plus `D32_SFLOAT` depth, rendered to offscreen images and composited by the post-process pass.
- **Water targets** — `R32G32B32A32_SFLOAT` color plus a dedicated water geometry depth image, with a separate back-face depth target for thickness.
- **Swapchain** — `B8G8R8A8_SRGB`, chosen at startup.

### Frames in Flight and Synchronization

The engine keeps three frames in flight. Synchronization is built on `VkSemaphore` timelines instead of per-frame binary fences:

- **Frame pacing** — each queue submit signals a strictly increasing `frameTimeline` value; the CPU waits on the oldest in-flight value at the start of a frame. `imagesInFlight` stores the timeline value that last acquired each swapchain image.
- **Async uploads** — a separate `uploadTimeline` semaphore tracks staging transfers; the graphics submission waits on the latest uploaded value.

All image layout transitions and memory visibility use `vkCmdPipelineBarrier2` (synchronization2) with fine-grained stage/access masks. `vkDeviceWaitIdle` and `vkQueueWaitIdle` are never used inside the render loop; GPU resources are retired through `deferDestroyUntilFence()` / `SubmissionTracker`.

### Parallel Queues

`SceneQueues` assigns render roles to the device's parallel graphics-queue pool, falling back to the single graphics queue when fewer queues are exposed:

| Queue | Work |
|-------|------|
| vegetation | Vegetation offscreen color/depth (billboards and impostors) |
| sdf / bbox | SDF leaf cubes and mesh bounding-box overlays |
| geometry | Geometry compute |
| solid | Main terrain/mesh pass and GPU culling dispatch |
| water | Water geometry, back-face and RT dispatch |
| sky | Sky/environment equirect |
| brush | SDF brush preview (color + front depth offscreen) |

Each renderer owns its command pool; short-lived work uses a shared `transientCommandPool`.

### Memory and Resource Lifetime

`VmaContext` (VMA) provides device-local and host-visible allocations. All CPU-to-GPU uploads go through a `StagingRingBuffer`, and resources are never destroyed or reused before GPU completion is confirmed with a fence or timeline wait. `deferDestroyUntilFence()` queues Vulkan object destruction behind the associated fence, and `VulkanResourceManager` tracks allocated objects for safe teardown. Per-subresource image layouts are tracked so transitions are applied only after the owning submission completes.

### Descriptors

The main scene set uses a fixed layout (no descriptor arrays). Bindings 14–25 are the hybrid-RT / SSR additions, written when the corresponding feature is available:

| Binding | Content |
|---------|---------|
| 0 | Per-frame UBO (transforms, camera, view-projection) |
| 1–3 | Texture arrays: albedo, normal, height/bump (tessellation displacement) |
| 5 | Materials SSBO |
| 6 | Sky UBO |
| 7 | Water params SSBO |
| 10 | Water render UBO (time) |
| 12–13 | Roughness and ambient-occlusion texture arrays |
| 14 | TLAS (proxy acceleration structure) |
| 15–16 | RT water reflection / refraction+thickness outputs |
| 17 | `RayTracingParams` UBO |
| 18 | RT proxy metadata SSBO |
| 19–20 | Previous-frame solid HDR color and depth (SSR reprojection) |
| 21–23 | Scene primitive bases, per-geometry albedo, per-geometry vertex-index lookup |
| 24–25 | Merged vertex and index pools |
| 27 | Shared wind-field UBO |
| 28 | Per-brush image source table |
| 29 | Real all-sky photograph (Milky Way + stars, `textures/sky/milkyway.jpg`) |

Auxiliary sets bind brush depth inputs, water scene inputs (back-face depth, RT outputs, equirect sky, solid HDR/depth, vegetation color/depth), vegetation/impostor arrays and wind UBO, and the post-process composite inputs. `VK_EXT_descriptor_buffer` is used live for the post-process set and maintained as warm mirrors for the scene set; compute-heavy sets (GPU culling, texture mixer, debug) use `UPDATE_AFTER_BIND`. The required descriptor-indexing features are queried at runtime.

### Indirect Rendering and GPU Culling

`IndirectRenderer` merges scene geometry into shared vertex/index buffers and an indirect command buffer. `indirect.comp` performs per-mesh frustum culling and LoD selection on the GPU, and also drives the vegetation billboard/impostor streams, SDF debug cubes, bounding-box overlays and shadow-cascade variants. Meshes can be added and removed dynamically; buffers are rebuilt when capacity is exceeded.

### Compute Texture Mixer

`perlin_noise.comp` blends texture-array layers with brush shapes or procedural Perlin patterns, writing albedo, normal, bump, roughness and AO storage images in `VK_IMAGE_LAYOUT_GENERAL` and transitioning them to `SHADER_READ_ONLY_OPTIMAL` before sampling. Parameters are supplied through push constants.

### Video Textures

Video clips become animated materials: each clip owns a slot of the dedicated video texture array and is decoded on demand — Vulkan Video, VAAPI or software, confirmed per clip from the negotiated pixel format — from the still-compressed source. Frames are packed as 4:2:0 into one R8 image and converted to RGBA8 by a compute shader into the clip's video-array slot. Materials of kind Video select the slot through `textureIndex` and a texture-coordinate technique (triplanar, axis projections, SDF-spherical, custom UV), and the video layer renders them after solid and water so the per-material blend mode (Darken … Luminosity) composites against the finished scene color. Playback is timestamp driven (play/pause, rate, loop, seeking, multi-clip sync) and the render loop never blocks on a decode. `make videos` converts the committed `videos/base/` clips into square 1024² assets under `bin/videos/base/` with a short keyframe interval; `make videos-extra` mirrors the local `videos/extra/` library into `bin/videos/extra/`. See [docs/videos.md](docs/videos.md).

---

## Hybrid Ray Tracing

Rasterization owns primary visibility (tessellation, displacement, LOD, water surface, vegetation, materials, depth, sky) and the octree SDF raymarcher owns the authoritative directional-sun shadows. Hardware ray tracing provides the secondary visibility representation:

- **Proxy acceleration structures** — a stable AABB proxy BLAS/TLAS built from octree chunk bounds: solid boxes (one per 4×4 height-grid cell, 8 vertices / 12 triangles each) and water boxes. Rebuilt only when the underlying chunk set changes, never on camera moves, LOD switches or tessellation changes.
- **Scene geometry BLAS** — exact chunk triangles taken from the merged raster vertex/index pools (finest non-overlapping rung), including the real water mesh. Lookup buffers resolve primitive hits to geometry and vertex pools.
- **TLAS instances** — three instances with instance masks: solid proxies, water proxies and real scene geometry. Rays choose their target set per use (solid rays see everything, water surfaces never hit themselves, shadows see proxies for shoreline contact).
- **Inline ray queries** (`VK_KHR_ray_query`) — default water path: solid reflections, water reflections/refractions (Snell IOR) and selective local/contact shadows traced from the raster shaders. Solid reflections use contribution, roughness and checkerboard ray-budget gates; misses refine with SSR or fall back to the equirect sky.
- **Async water RT pipeline** — `rt_water.rgen/.rmiss/.rchit` with a 3-record SBT and recursion depth 1, dispatched on the water queue after the water geometry pass. It traces proxy geometry and writes two half-resolution outputs (reflection; refraction + thickness) consumed with one frame of latency.

RT parameters stream through a small per-frame UBO. All ray paths are independently toggleable at runtime — solid reflections, water reflections, refractions, thickness and local/contact shadows — along with reflection/refraction distance caps, roughness threshold, self-skip distance and ray-budget mode. When ray tracing is unsupported the feature accessors report it and the raster path keeps working with the equirect environment and SDF-raymarched sun shadows.

---

## SDF Raymarched Shadows

Directional-sun visibility is evaluated per surface hit by raymarching the same
octree SDF representation that produced the primary hit. There are no shadow
maps, cascade matrices, EVSM moments or PCF taps.

- **Exact inherited LOD** — the accepted primary hit stores its effective
  octree cell size (`rmInheritedLodSize`). Every shadow ray launched from that
  hit descends the octree only while a cell is coarser than the inherited size,
  then samples that representation and never descends further. Ray distance,
  screen-space error, camera distance and traversal heuristics cannot change
  it.
- **Missing-LOD policy** — a region with no stored cell at the inherited size
  (leaf above it, pruned/non-surface child, cross-layer level mismatch) is
  sampled with the only representation that exists and raises the
  `ShadowLodMissing` diagnostic. It is never silently replaced by a different
  LOD.
- **Displacement** — shadow rays use the same `F(p) = d_original(p) - h(p)`
  field, material resolver and conservative stepping as the camera ray, so a
  displaced surface casts against its actual visible geometry.
- **Bias** — the ray origin is lifted by a fraction of the inherited cell size
  plus the hit material's displacement bound, scaling with the representation
  instead of a fixed world offset.
- **Soft shadows** — an SDF penumbra estimate
  `visibility = min(visibility, k * fieldDistance / rayDistance)` is applied
  when `k > 0`; `k = 0` is the hard-shadow path.
- **Cost controls** — configurable maximum distance and step budget, early exit
  on the first occluder, and solid roots only (water does not cast an opaque
  shadow).
- **Debug views** — primary effective LOD, inherited shadow LOD (green = exact
  equality, red = mismatch), SDF shadow visibility, shadow-ray distance, and
  missing-LOD regions.

---

## Sky and Environment

- **On-screen sky** — a fullscreen triangle reconstructs the view ray from the inverse view-projection and shades a day/night gradient (horizon/zenith, warmth, sun flare, night colors, star intensity); a debug grid mode renders an axis-colored direction grid.
- **Real star sphere** — the night sky samples an equirectangular photograph of the whole celestial sphere (ESO/S. Brunier, Milky Way + real stars) in direction space, so the stars stay pinned to the celestial sphere while the camera moves. The galactic plane is re-inclined to a mid-latitude angle; when the photo is unavailable the procedural direction-space star lattice is used instead. See `docs/celestial-sky.md`.
- **Moon** — a lit sphere of the real apparent diameter, positioned by azimuth/elevation. Its phase comes from the live sun direction (Lambertian per-pixel lighting), so moving the light produces the correct crescent; moon- and star-light are extinguished per channel through the atmospheric Rayleigh/Mie model with a real air-mass, which reddens and dims them at the horizon and leaves the moon visible (low-contrast white) in daylight.
- **Environment equirect** — every frame the sky is also rendered offscreen to a 2048×1024 equirectangular texture. This single environment map serves as the post-process background, the water/RT reflection fallback and the RT miss radiance.
- Sky parameters are uploaded through the Sky UBO (binding 6); the all-sky photo is bound at descriptor 29.

---

## Water Rendering

Water is a four-stage tessellated pipeline (`main_water.vert/tesc/tese/frag`, built from `main.*` with `WATER_MODE`; the RT variant adds `RT_ENABLED`):

1. **Tessellation** — noise-adaptive factors with crack-free per-edge midpoints and displacement along the water normal.
2. **Shore-wave field** — directional swell plus a cross train and ridged FBM chop, shaped by measured water thickness zones: deep swell, shoaling, plunging breakers with curl/crest curvature, shallow decay and a residual shore line wave.
3. **Surface** — foam and whitewater (crest, trailing, shore and contact lines), per-layer IOR/Snell refraction with Perlin distortion, Beer-Lambert absorption, a 5-stop depth-region tint ramp (shore, foam band, breaker line, shoaling, deep ocean), Henyey-Greenstein volumetric scattering and physically derived caustics (`E/E0 = 1/|1 + d·K·d²h/du²|`) driven by the wave field.
4. **Reflections** — hardware-RT mirror rays with Fresnel, sun specular and glitter; misses refine or fall back to the equirect environment.

Composition is done by the post-process pass: the water pass renders to its own HDR target and is alpha-composited with occlusion against solid and vegetation depth, or it can be alpha-blended directly into the main pass (`Water in main pass` setting). A dedicated back-face pass captures far-side depth used for volume thickness, and a wireframe pipeline variant renders the surface for debugging. Per-layer parameters live in an SSBO (binding 7); the water time UBO is binding 10.

---

## Vegetation and Impostors

- **Instance generation** — CPU-side, per finest chunk: area-weighted virtual slots with unbiased stochastic rounding, biome noise, steep-face filtering and shuffled submission into device-local instance buffers, drained a few chunks per frame.
- **Billboards** — vertex-shader expanded crossed planes (no geometry shader), three billboard types, alpha from an opacity/normal-confidence sigmoid.
- **Impostors** — beyond `impostorDistance`, pre-captured impostors replace billboards: 20 Fibonacci camera views × 4 billboard types (3 vegetation + fire) captured to 80-layer albedo, normal and depth arrays. Depth is reprojected per fragment for correct deferred depth and shadow casting, and a dither cross-fade blends billboards into impostors.
- **Pipelines** — shading, depth prepass and impostor color/depth variants. Culling and compaction run on the GPU through the shared indirect dispatcher.
- **Editing** — `AtlasManager` slices billboard atlases (auto-detected tiles) and `VegetationAtlasEditor` edits them live; `BillboardService` bakes composed layers into the three texture arrays that `ImpostorService` captures from.

---

## Post-Processing

A single fullscreen composite (`postprocess.frag`) assembles the frame: equirect sky background, solid color, vegetation color (depth-tested), water (occlusion against scene/vegetation depth and the raw water geometry depth), brush overlays, and debug SDF/box overlays. The pass has no tonemapping or bloom; it writes linear color to the sRGB swapchain. It runs through a descriptor-buffer set with per-slot write caching.

---

## Signed Distance Functions

The `sdf/` directory implements a full SDF primitive and composition library:

**Primitives** — Box, sphere, capsule, tapered capsule, cylinder, tapered cylinder, cone, torus, tetrahedron, octahedron, dodecahedron, icosahedron, pyramid, triangle strip, sweep, road spline, height-map terrain (with GeoTIFF support via GDAL), and the star (stellated) variants of the tetrahedron, octahedron, hexahedron, dodecahedron and icosahedron.

**CSG operations:**
- Hard: union, subtraction, intersection, XOR
- Smooth: `opSmoothUnion`, `opSmoothSubtraction`, `opSmoothIntersection` (blending parameter controls transition width)

**Domain and profile operations:**
- **Twist** — rotates the domain around the local Y axis by a rate proportional to height.
- **Bend** — rotates local YZ slices by a rate proportional to X.
- **Extrude** — extrudes a normalized 2D profile along local Z.
- **Revolve** — revolves a normalized radial/axial 2D profile around local Y.
- The extrude/revolve profiles include `Circle2DDistanceFunction` and `Box2DDistanceFunction`; `TestShape`/`applyTestObject` stamp a catalogue example of each new operation.

**Distortion effects:**
- **Fractal Perlin distortion** — displaces the SDF domain with multi-octave Perlin noise (frequency, octaves, lacunarity, gain) to produce eroded or organic surfaces.
- **Perlin carve** — combines Perlin noise with a threshold to punch procedural holes and erosion patterns.
- **Voronoi carve** — Voronoi-based patterning for cell-like surface detail.
- **Sine distortion** — wavy sinusoidal domain displacement.

Every primitive and effect has a `Wrapped*` variant, allowing arbitrary SDF trees to be composed for complex terrain generation.

**SVG extrusion brush** — `sdf/primitives/SvgShape` parses an uploaded SVG (paths with lines/cubics/quads/arcs, rect/circle/ellipse/polygon/polyline/line, element and group transforms, `fill`/`style` colours) into normalized contours; `sdf/primitives/SvgPolygonDistanceFunction` extrudes the profile along the model's local Y axis and intersects it with the brush box (`BrushEntry.scale` = half extents), and `brushPainters/SvgBrush` gives every vertex the fill colour of the contour containing it as an HSV tint. The 3D brush UI (`Brush 3D` widget, SDF type "SVG Extrusion") uploads the file with a file dialog; `MainSceneLoader` stamps `svg/test_logo.svg` as a reference scene element. Run the headless procedural scene with `bin/server --generate`.

**Surface Nets meshing** — the `Tesselator` evaluates each octree node's SDF at its eight corners, detects iso-surface crossings and computes vertex positions and normals by interpolation, with triplanar UVs and material assignment through a `BrushPainter` that maps surface positions to texture array indices.

---

## Octree and Spatial Partitioning

The octree in `space/` is the central data structure for scene management. Each node covers an axis-aligned bounding box and holds up to eight children.

- **SDF-driven construction** — nodes are populated by evaluating SDFs at their corners. If the SDF spans the iso-surface, the node is subdivided; this drives the Surface Nets meshing step.
- **Shape operations** — CSG-style union and subtraction of SDF primitives modify the tree incrementally. Each change is queued and processed asynchronously through an `Octree` thread pool.
- **LOD and simplification** — nodes carry simplification flags so distant geometry can use coarser meshes; `Simplifier` collapses child geometry into parents by angle/distance/texture criteria, and `MeshSimplifier` provides vertex-cluster decimation.
- **Visibility** — `OctreeVisibilityChecker` maintains the visible node set with frustum and view-direction culling and sorted octant traversal.
- **Serialization** — `OctreeFile` and `OctreeSerialized` / `OctreeNodeData` save and restore trees (also JSON/BSON export).
- **Custom allocator** — `OctreeAllocator` handles node memory to avoid per-node heap allocations.
- **Height map integration** — `HeightMap` / `HeightMapDistanceFunction` are an infinite terrain field; finite landscapes are composed as explicit intersections with clip shapes (`IntersectedDistanceFunction`). The octree's per-thread SDF cache memoizes the surface column per (x, z) so each column is evaluated once per apply.

---

## Directory Structure

| Path | Description |
|------|-------------|
| `MyApp.cpp` | Entry point (`MyApp` extends `VulkanApp`), agent API wiring |
| `server.cpp` | Headless server entry point (`--vulkan` hands over to `bin/app` for rendering + agent control) |
| `server/` | HTTP/WebSocket transport, chunk streaming, binary chunk protocol, JSON agent API (`AgentApi`) — see `docs/agent-api.md` |
| `vulkan/` | Vulkan setup, resource management, renderers |
| `vulkan/renderer/` | Renderers grouped by subsystem (`water/`, `solid/`, `sdf/`, `rt/`, `sky/`, `vegetation/`, `octree/`, `debug/`, `post/`, `indirect/`, `brush/`) plus scene infrastructure (SceneRenderer, descriptors, allocators, queues) at the root |
| `vulkan/{core,resources,pipeline,sync,streaming}/` | Device/app core, GPU resources (buffers/textures/materials), pipeline helpers, submission tracking, streaming/uploads |
| `vulkan/ubo/` | GPU uniform buffer structs |
| `vulkan/ssbo/` | GPU storage-buffer element structs (Material, WaterParams, RTProxyMeta) |
| `vulkan/includes/` | Shared shader-interface headers (`shader/` locations + vertex layouts, `debug/` DebugModes) |
| `space/` | Octree, Tesselator (Surface Nets), Simplifier, MeshSimplifier, ThreadPool, ConcurrentQueue, OctreeVisibilityChecker, OctreeFile |
| `sdf/` | SDF primitives, CSG operations and distortion effects (HeightMap, RoadSpline, OctreeDifference, Wrapped* variants) |
| `events/` | Input system (keyboard, gamepad, nunchuk), EventManager |
| `math/` | Camera, Light, BoundingBox, Frustum, Plane, Ray, HeightMap, PerlinSurface |
| `services/` | TextureMixer, BillboardService, ImpostorService |
| `widgets/` | ImGui debug/editor UI (release builds only): settings, water, texture mixer/viewer, render targets, queue timeline |
| `tree/` | AttractorField, TreeGenerator, TreeHandler (branches + foliage SDFs), TreePresets (paper and cork oak archetypes), TreeParameters (crown/taper/foliage) |
| `utils/` | LocalScene, MainSceneLoader, FileReader, SettingsFile, AtlasManager, brush system, parameter structs |
| `shaders/` | GLSL sources: per-renderer shaders under `shaders/renderer/<subsystem>/` (mirrors `vulkan/renderer/`), shared code in `shaders/{includes,ubo,ssbo,types}/` |
| `textures/` | Texture assets |
| `docs/` | Documentation |
| `changelogs/` | Per-release changelogs (`vX.Y.Z.md`); format and workflow in `changelogs/README.md` |
| `third_party/` | Vendored libraries (ImGui, miniaudio, wiiuse, Vulkan headers) |

## License
See LICENSE for details.
