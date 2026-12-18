# Vulkan Engine - AGENTS.md

## Project Overview

This project uses **modern Vulkan** and targets **Vulkan 1.4** when available, while maintaining compatibility with Vulkan 1.3 whenever practical through runtime feature detection. Do not assume that every GPU supports Vulkan 1.4 features. Always query feature support before using any optional functionality. :contentReference[oaicite:0]{index=0}

The codebase is written in modern C++23 (`-std=c++23`) and prioritizes:

- Cross-vendor compatibility
- Explicit synchronization
- High performance
- Readability
- Validation-clean execution
- Low CPU overhead

---

## Build & Run

**Agents: always build with `make -j8 debug` and never redirect output into
`logs/` yourself.** `make -j8 debug` already tees its output to
`logs/build.log`, and `make run` / `make run-debug` tee all app output to
`logs/run.log`; extra redirection only duplicates or truncates those logs.
Release builds (`make` / `make -j8 all`) belong to the user's own runs, not to
agent verification.

**Agents: all logs must be saved under `logs/` with one folder per task**
(`logs/<task>/`, e.g. `logs/ray-transport/validation.log`,
`logs/ray-transport/frame.png`), using a short kebab-case task name. Never write
agent-generated logs or captures to the repository root, `bin/`, `/tmp`, or
beside sources. The make targets' automatic `logs/build.log` and `logs/run.log`
are the only shared top-level logs and must not be redirected by hand; copy one
into `logs/<task>/` if you need to preserve a specific run. See
[logs/README.md](logs/README.md).

| Command | Action |
|---------|--------|
| `make -j8 debug` | **Agent build/verification command.** Debug build (`-O0 -g -DDEBUG`, no ImGui); output is teed to `logs/build.log` automatically |
| `make` / `make -j8 all` | Release build (app + server + shaders, ImGui enabled, `-O3 -march=native`, user's own runs); output is teed to `logs/build.log` |
| `make run` | Release build + run `bin/app` (CWD is `bin/`, never close the app or use timeouts, the program is always closed by the user); app output is teed to `logs/run.log` |
| `make run-debug` | Debug build + run (same logging as `make run`) | (Never close the app or use timeouts, the program is always closed by the user)
| `ALERT_MODE=notify make debug` | Alert delivery for build/debug/clean/run/shaders/cloc/commit/setup: `tts` (default), `notify` (OS notification instead), `both` (both in parallel) or `off`; works as a make variable or exported environment variable (see `sounds/README.md`) |
| `make serve` / `make serve-debug` | Vulkan **agent server**: release/debug build + run `bin/app --serve --headless --local` (hidden window/UI). Serves `/render`, `/state` and the JSON WebSocket API on `:8090` (override with `VULKAN_SERVE_PORT`) |
| `bin/server --vulkan --port 8090 [--scene path]` | Hand the CPU-only server over to the full Vulkan app in agent-server mode (`execv`); use this for the server workflow that needs `/render` |
| `MSG="scope: subject" make commit` | Commit staged changes (`git add` first), archive the full message to `logs/<commit_hash>.log` and announce the commit subject through the configured alert backend; **all agents must commit through this target, never bare `git commit`**. MSG must be an environment prefix, not a make variable |
| `make shaders` | Compile `shaders/**/*.{vert,frag,geom,comp,tesc,tese}` → `bin/shaders/**/*.spv` via `glslc` (fallback `glslangValidator`) |
| `make videos` | Convert raw masters in `assets/videos/raw/base/` (and any unconverted clip in `assets/videos/base/`) → square, short-GOP `assets/videos/base/*.mp4` (1024², `-crf 26`) via `scripts/convert_videos.sh`, then stage to `bin/assets/videos/`. `make videos-extra` also handles the optional `assets/videos/raw/extra/`. Every normal build runs `videos-stage` automatically (copy only, no ffmpeg) |
| `make server` | Build headless `bin/server` (no Vulkan/UI linkage, no widgets) |
| `make clean` | Remove `bin/` and generated SPIR-V |
| `make valgrind` | Debug build + valgrind with `valgrind.supp` |
| `VULKAN_GPU_ASSISTED=1 make run-debug` | Debug build + run with GPU-assisted validation (see Validation section; run output is logged to `logs/run.log` automatically) |
| `make install` | Install system deps + fetch ImGui + miniaudio into `third_party/` |
| `make docs` / `make docs-figures` / `make docs-clean` | Regenerate deterministic handbook charts and build the definitive LaTeX handbook into `logs/handbook/main.pdf` (two `pdflatex` passes; intermediates stay under `logs/handbook/`). `docs-figures` only regenerates `docs/handbook/figures/charts/`; `docs-clean` removes `logs/handbook/` |
| `make cloc` | Count lines of code (excludes `bin/`, `third_party/`) |
| `make callgrind` | Profiling with valgrind callgrind + kcachegrind |
| `MAKE_JOBS=16 make` | Override parallel jobs (default 8) |

**If the user terminates the running application, treat it as a bug report.**
The program is always closed by the user, and a termination usually means it
was using too much memory or freezing the computer. Likewise, if the PC had to
be restarted, assume the app caused a crash (driver/GPU hang, kernel OOM or
hard freeze). Do not dismiss it or simply re-run: investigate the likely cause
(memory growth/OOM, runaway allocations, hangs, GPU/CPU stalls) and check
`logs/run.log` and system logs (e.g. `journalctl -b -1`) before continuing.

Only one application instance runs at a time. `bin/app` takes a per-user
`flock` (`/tmp/vulkan-engine-app-<uid>.lock`, fixed across copies/folders) before
creating the window; a second launch (including `make serve`, `make run` or
`bin/server --vulkan`) prints the running instance's PID and blocks until it
exits, then starts normally. The kernel releases the lock on exit, even after a
crash, so there is no stale lock to clean up.

Compiler is `g++` (`-std=c++23 -pthread`). Dependencies via `pkg-config`: glfw3, vulkan, stb, jpeg, gdal, zlib, bluez, and FreeType/HarfBuzz (font-to-SDF text; vendored headers in `third_party/freetype` and `third_party/harfbuzz` are used when the system `-dev` packages are absent). Optional Wiimote/Nunchuk via vendored `third_party/wiiuse` (auto-detected, compiled from source). Shaders are compiled with `--target-env=vulkan1.3`. Build outputs go to `bin/` and the binary expects resources (textures, fonts, shaders) relative to CWD — always run from `bin/`. ImGui is only compiled with `-DUSE_IMGUI` (release builds). Never modify `third_party/` files.

## Architecture

Two entry points: `MyApp.hpp`/`MyApp.cpp` (class `MyApp` extends `VulkanApp`) and `server.cpp` (headless).

- `app/` — application-level controllers composed by `MyApp`: frame/job controllers, CPU helpers and the agent command dispatch (`app::AgentController` with a borrowed `app::AgentContext`); none implement UI or scene loading; see `app/README.md`
- `vulkan/` — Vulkan setup, resource management, renderers (`vulkan/renderer/`); `vulkan/pipeline/` holds the unified canonical pipeline descriptions/registry, shader-module and layout reuse, async compilation/prewarming, device-specific persistent cache/pipeline binaries, optional graphics-pipeline-library cache and diagnostics (`PipelineManager::shutdown()` runs before `VulkanResourceManager::cleanup`)
- `vulkan/renderer/` — renderers grouped by subsystem (`water/`, `solid/`, `video/`, `sdf/`, `sky/`, `tree/`, `vegetation/`, `octree/`, `debug/`, `post/`, `sceneview/`, `indirect/`, `brush/`, `wind/`); scene infrastructure (SceneRenderer, SceneDescriptorLayout, descriptors/allocators/queues) stays at the root
- `vulkan/ubo/` — GPU uniform buffer structs; `vulkan/ssbo/` — GPU storage-buffer element structs; `vulkan/includes/` — shared shader-interface headers (`shader/` locations + vertex layouts, `debug/` DebugModes)
- `shaders/` — GLSL sources; per-renderer shaders live under `shaders/renderer/<subsystem>/` mirroring `vulkan/renderer/`, compute shaders under `shaders/computation/<subsystem>/` (mirroring the service/renderer that dispatches them), shared code in `shaders/{includes,ubo,ssbo,types}/` (weather-driven shader layers such as dynamic snow live under `shaders/includes/weather/`)
- `space/` — Octree, Tesselator (Surface Nets meshing), OctreeTriangleTessellator (CPU topology walk), ThreadPool, Simplifier, OctreeAllocator, serialization and per-thread contexts
- `sdf/primitives/` — concrete SDF primitives (Box, Sphere, Capsule, Cylinder, Cone, Torus, Tetrahedron, Octahedron, Dodecahedron, Icosahedron, star (stellated) polyhedra, Pyramid, HeightMap, SatelliteDistance raster heightfield, RobeDistanceFunction drapery, RoadDistanceFunction, TriangleStrip, SVG polygon); `sdf/operations/` — CSG ops, interpolation, union/intersection/subtraction and sweep wrappers; `sdf/effects/` — CPU effect wrappers (Perlin/Voronoi/Sine); `sdf/core/` holds the base class and lattice helpers (SignedDistanceFunction, SDF); primitive geometry/SVG/road helpers live in `sdf/primitives/`
- `events/` — Input system (keyboard, gamepad, nunchuk), EventManager, IEventHandler
- `math/` — Camera, HeightMap/HeightFunction, RasterHeightFunction (16-bit PNG terrain), Perlin/Gradient/Open-World surfaces, WindFieldCpu and the math utilities; `math/geometry/` holds the geometry types (BoundingBox/BoundingCube/BoundingSphere/BoundingVolume, AbstractBoundingBox, ContainmentType, Geometry, BoxLineGeometry, Frustum, Ray, Transformation, Vertex, VertexHasher)
- `weather/` — sun `Light` plus the weather/season/time-of-day model (`WeatherSystem`): season palettes, time-of-day sun profiles, weather presets, dynamic ground snow and seasonal foliage settings blended into `Light`, sky, clouds, atmosphere, water, wind, grass and trees; see `docs/specs/weather.md`
- `text/` — font-to-SDF text: FreeType face/outline extraction, HarfBuzz shaping, per-glyph R16 SDF generation/cache, atlas packing, CPU glyph/union SDFs and the logical `TextObject` that feeds both the CPU `SignedDistanceFunction` path and the GPU `SdfScene` (one container + instance per glyph); see `docs/specs/text-sdf.md`
- `services/` — ProceduralMaterialGenerator, VideoTextureService (on-demand video decode → dedicated video texture array + video layer materials, see `docs/specs/videos.md`), ImpostorService (Fibonacci capture), AudioAnalyzer (FFT features), OctreeTopologyCompute and ParticlePhysicsSim
- `server/` — POSIX HTTP/WebSocket transport (`WebServer`), the chunk-streaming scene binding (`SceneServer`), the binary chunk protocol, and the dependency-free JSON/base64 agent API helpers (`AgentApi`); see `docs/specs/agent-api.md`
- `scripts/` — helper scripts, including `convert_videos.sh` (the only video conversion/staging path; the engine loads converted clips only), `fetch_madeira_dem.sh` (Copernicus GLO-30 Madeira tiles), `fetch_osm_forest.py` (OSM woodland extracts, `--site lisbon|madeira|all`), `import_textures.py` (texture-pack zip import) and `agent_client.py` (dependency-free HTTP/WS client for the agent API)
- `assets/osm/` — real-world geodata staged to `bin/assets/osm/`: `heightmaps/` (satellite elevation rasters: Lisbon EU-DEM zips, Madeira Copernicus GLO-30 DSM tiles) and `forest/` (OSM woodland GeoJSON for Lisbon and Madeira, ODbL, rasterized by `models/infrastructure/OsmForestAreas` into the `ForestMask` that gates the scene forest); see `assets/osm/README.md`
- `assets/` — runtime mesh/data assets staged to `bin/assets/` (for example `assets/models/bunny.obj`); never C++ sources
- `widgets/` — ImGui debug/editor UI (compiled only with `-DUSE_IMGUI`, i.e. release builds)
- `models/` — CPU-side 3D model compositions: `models/tree/` (AttractorField, TreeGenerator, TreeHandler, TreePresets, TreeParameters), `models/tree/foliage/` (leaf-card builder and settings), `models/statues/`, `models/buildings/` and `models/infrastructure/` landmark models plus the OSM `OsmForestAreas` woodland reader
- `painters/` — node-attribute painters: `brush/` holds the material painters (LandBrush, MadeiraBrush, LisbonBrush, SimpleBrush, NormalBrush, SvgBrush); `textureCoordinates/` holds the TextureCoordPainter implementations (Triplanar, ProjectionX/Y/Z, Angular)
- `scenes/` — all scene code: the Vulkan-free `Scene`/`LocalScene`/`RemoteScene` documents, loader contract and concrete loaders (Main, Open World, Lisbon with the Cristo Rei, Ponte 25 de Abril, Castelo de São Jorge, Aqueduto das Águas Livres and Padrão dos Descobrimentos landmark layers and a scene-local DEM forest, Madeira from three Copernicus GLO-30 DSM tiles with an OSM woodland-driven scene-local forest, Test, Music, pattern/blend/displacement), the shared `BiomeForestBuilder`/`BiomeTreeCache` and app-global `GlobalTrees` forest, application-side `SceneManager`/`SceneTab`/`SceneType`, scene material table, Main's infinite-terrain listener and the shared test-object catalogue; see `scenes/README.md`
- `utils/` — Vulkan-free support layer: scene layers/impostors/foliage assets, tree/material catalogues, Blender export, brush/grass helpers, raymarch tables and the file/network helpers those paths need

Three frames in flight with timeline semaphores. GPU object cleanup is deferred with `deferDestroyUntilFence()`; uploads go through the staging ring/`UploadManager`. Scene passes are distributed over the parallel graphics-queue pool by `SceneQueues` when the device exposes enough queues.

## General Vulkan Guidelines

Always prefer modern Vulkan APIs over deprecated or legacy approaches.

### Prefer

- Vulkan 1.4 core functionality when supported
- Dynamic Rendering
- Synchronization2
- Timeline Semaphores
- Descriptor Indexing
- Buffer Device Address
- Scalar Block Layout
- Dynamic State whenever appropriate
- SPIR-V 1.6
- VK_KHR_maintenance extensions that have been promoted to core

Avoid introducing legacy render passes unless required for backwards compatibility. :contentReference[oaicite:1]{index=1}

---

## Feature Detection

Never assume support based only on the Vulkan version.

Always:

- Query instance version
- Query physical device version
- Query individual features
- Query extensions
- Gracefully fall back when features are unavailable

Feature detection is preferred over version checks. :contentReference[oaicite:2]{index=2}

---

## Validation

Development builds must always enable:

- Khronos Validation Layers
- GPU-assisted validation when practical
- Synchronization validation
- Best Practices validation

### GPU-Assisted Validation

To enable GPU-assisted validation, set the environment variable `VULKAN_GPU_ASSISTED=1` before running. This activates the `VK_LAYER_KHRONOS_validation` GPU-assisted feature, which replaces shader resource access with instrumented checks that validate descriptor binding, buffer bounds, and push constant usage at draw time.

Run with:

```
VULKAN_GPU_ASSISTED=1 make run-debug
```

`make run` / `make run-debug` tee all app output (stdout + stderr) to `logs/run.log`, so no manual redirection is needed. If a run fails or shows validation problems, search that log for the validation error before changing code:

```
grep -n "Validation Error\|VUID\|ERROR" logs/run.log
```

GPU-assisted validation has a significant performance cost and should only be used during debugging. It catches errors that static validation cannot detect (e.g. out-of-bounds descriptor indexing, invalid descriptor set updates). Always check `logs/run.log` for validation errors after running with this flag. Build output from `make -j8 debug` is logged to `logs/build.log` the same way; check it when a build fails. Never add your own `> logs/... 2>&1` redirection: the make targets already log everything.

Code submitted with validation errors is considered incorrect.

Never ignore validation messages.

Validation warnings should be investigated before merging. :contentReference[oaicite:3]{index=3}

---

## Synchronization

Always use Synchronization2 APIs.

Preferred objects:

- vkCmdPipelineBarrier2
- vkQueueSubmit2
- VkDependencyInfo

Avoid legacy synchronization APIs unless maintaining old code.

Document every barrier with a short explanation describing why it exists.

---

## Dynamic Rendering

Prefer Dynamic Rendering over traditional Render Passes.

Avoid creating render passes unless required by compatibility code.

Use rendering attachments directly.

---

## Memory

Prefer:

- Dedicated allocations only when beneficial
- Large suballocated heaps
- Buffer Device Address
- Persistent mapped upload buffers
- Staging buffers for device-local resources

Avoid unnecessary allocations.

Minimize vkAllocateMemory calls.

---

## Buffers

Prefer:

- Large shared buffers
- Offsets instead of many small buffers
- Device-local memory for GPU resources
- Host-visible staging memory only for uploads

Avoid creating one buffer per object.

---

## Images

Prefer:

- Immutable textures
- Correct layouts
- Explicit ownership transitions
- Optimal tiling

Avoid unnecessary layout transitions.

---

## Descriptors

Prefer:

- Descriptor Indexing
- Descriptor Arrays
- Bindless techniques when appropriate
- Descriptor Buffers if supported

Avoid creating many descriptor sets every frame.

Reuse descriptor resources whenever possible.

---

## Command Buffers

Prefer:

- Secondary command buffers only when beneficial
- Command buffer reuse
- Command pools per thread
- Reset instead of recreate

Avoid excessive command buffer allocation.

---

## Multithreading

Recording command buffers from multiple threads is encouraged.

Each worker thread should own:

- Command pool
- Temporary allocators
- Scratch resources

Avoid global mutable state.

---

## Pipeline Creation

Prefer:

- Graphics Pipeline Libraries
- Pipeline Cache
- Pipeline compilation during loading screens
- Pipeline reuse

Avoid runtime pipeline compilation during gameplay.

---

## Shader Guidelines

Use:

- GLSL or HLSL compiled through glslang or DXC
- SPIR-V 1.6
- Explicit layouts
- Scalar layouts where appropriate

Shaders should avoid:

- Undefined behavior
- Implicit conversions
- Vendor-specific behavior

---

## Performance

Always consider:

- CPU overhead
- Memory bandwidth
- Pipeline state changes
- Descriptor updates
- Resource lifetime

Prefer batching over many tiny draw calls.

Minimize synchronization.

Avoid unnecessary GPU stalls.

---

## Error Handling

Every Vulkan call returning VkResult must be checked.

Never ignore failures.

Unexpected failures should generate descriptive log messages.

---

## Logging

Log:

- Device selection
- Supported Vulkan version
- Enabled features
- Enabled extensions
- Validation layer status

Do not spam logs every frame.

---

## Code Style

Prefer:

- RAII
- std::span
- std::array
- std::vector
- constexpr
- enum class
- strong typing

Avoid:

- Raw owning pointers
- Global mutable state
- Macros unless absolutely necessary

---

## Code Organisation

C++ types are organised one public type per header, with behaviour in a
matching `.cpp`. The full rule set is in
[`docs/specs/coding-rules.md`](docs/specs/coding-rules.md); `weather/` is the reference
folder.

- Every public `struct`, `class` and `enum class` owns its own `.hpp` named
  after it. Constants, name tables and free functions that belong to that type
  may live in the same header; a second unrelated public type may not.
- Put non-trivial behaviour (constructors with logic, blending, capture/write,
  parsing, profile tables, serialization) in the matching `.cpp`. A POD with
  only default member initializers stays header-only.
- Include what you use; forward declare where possible. No umbrella headers
  that re-export a folder just for convenience. A temporary compatibility
  umbrella is allowed only while consumers are migrated in the same change.
- Keep translation units aligned with ownership: one type's behaviour in its
  own `.cpp`, orchestrators only coordinate the types they own. Keep
  implementation details in the `.cpp` anonymous namespace; declare a helper
  in the header only when callers need it.
- No mutable globals. Pass dependencies explicitly through constructor
  parameters or a `Targets`-style aggregate; live editable instances are
  members of their owner. Prefer RAII, `std::span`, `std::array`,
  `std::vector`, `constexpr` and `enum class`.
- Documentation follows the same split: each type change updates its folder
  `README.md` (file map) and `API.md` (signatures), plus any design note that
  names the path.

Existing folders are migrated incrementally: when you touch a header that still
defines several public types, split the type you are changing in the same
change. New code follows the rule immediately.

---

## Resource Lifetime

Destroy resources in reverse order of creation.

Wait only when necessary.

Avoid vkDeviceWaitIdle except:

- Application shutdown
- Major resource rebuilds

---

## Documentation

Documentation lives next to the code and in one definitive LaTeX handbook.
Every source directory has a `README.md` that indexes its files, explains the
folder's role, and links related folders and design documents. Every code
directory also has an `API.md` with the exact public class, struct, method,
free-function and shader interface signatures; the folder README links it at
the top. The root `README.md` is deliberately short: it is the project landing
page and the map into the folder READMEs.

The **definitive LaTeX documentation system** lives in [`docs/handbook/`](docs/handbook/README.md):
`main.tex` plus modular chapter files under `chapters/{foundations,runtime,geometry,materials,world,quality}/`,
front matter, reference appendices, a shared `styles/preamble.tex`, TikZ
figures, AI concept art and deterministic generated charts/tools. It covers
every subsystem technique, algorithm, module, component and design decision in
one structured, illustrated book. Current undocumented or obsolete sections are
updated or removed rather than left stale; retired/rejected mechanisms appear
only as short decision records in the decision register. Historical
performance, RenderDoc and dead-code reports are archived separately under
[`docs/reports/`](docs/reports/README.md) with their evidence-class
specifications, reusable report template (`docs/reports/performance.md`),
committed data/figures and tools. They are dated snapshots, never current
truth or a second active documentation set. Read `docs/handbook/README.md` and
`docs/reports/README.md` before editing documentation or adding a report.

A code change is not complete until the documentation is updated in the same
change:

- Update the `README.md` of every folder whose files, behaviour, invariants or
  cross-links changed (add/rename/delete a file, change a pass, binding, format,
  environment variable, setting or class responsibility).
- Update the folder's `API.md` whenever a public class, method, struct, enum,
  free function, shader function, binding or entry point changes. `API.md` is
  signature-level; the README carries the overview, so keep them distinct.
- Update the corresponding `docs/handbook/chapters/...` chapter (and its
  figures/tables/algorithms/decisions) when a mechanism, algorithm, layout,
  runtime control, debug view, test or measured decision changes.
- Update parent/sibling indexes that point at the changed folder, and any
  specification in `docs/specs/` whose description is now wrong. Delete stale documents
  or sections for removed features; do not leave links to files that no longer
  exist.
- Keep figures reproducible: TikZ diagrams live in `docs/handbook/figures/tikz/`
  and are included by one chapter; generated charts/Graphviz diagrams come from
  `docs/handbook/tools/generate_charts.py`; curated handbook figures are
  committed report inputs while runtime captures/logs remain under
  `logs/<task>/`. AI-generated images are conceptual illustration only and
  must be captioned as such.
- Verify the handbook with `make docs` (builds `logs/handbook/main.pdf`; do not
  write LaTeX intermediates beside the sources).
- Keep archival performance, RenderDoc and dead-code reports under
  `docs/reports/`; follow the same evidence tags (`[M]/[C]/[D]/[S]/[E]`),
  section contract, severity rubric and report template in
  `docs/reports/performance.md`. Build report PDFs/intermediates under
  `logs/reports/`, never beside sources. Keep committed report inputs
  (tables, figures, tools) with their owning report; label snapshots by
  date/scope and do not copy historical claims into the handbook as current
  behaviour.
- Move detail down, not up: keep the root `README.md` to feature highlights,
  build/run, the documentation map and this policy. If a root section grows
  beyond a summary, move it to the owning folder and leave a link.
- Documentation-only changes follow the same build/commit rules as code.

---

## AI Agent Instructions

When modifying Vulkan code:

1. Preserve validation-clean execution.
2. Prefer modern Vulkan APIs.
3. Do not introduce deprecated synchronization.
4. Do not introduce legacy render passes unless explicitly requested.
5. Keep CPU allocations minimal.
6. Reuse existing abstractions before creating new ones.
7. Explain non-obvious synchronization.
8. Prefer portability over vendor-specific optimizations.
9. Avoid hidden performance regressions.
10. Keep changes localized.
11. Build and verify with `make -j8 debug` only (never release `make`/`make all` for agent checks) and do not redirect output into `logs/` yourself: `make -j8 debug` tees to `logs/build.log` and `make run` / `make run-debug` tee to `logs/run.log`. After a failed build or run, read those files before changing code.
12. Save all other agent-generated logs and captures under `logs/<task>/` with one folder per task; never write logs into the repository root, `bin/`, `/tmp`, or beside sources. See [logs/README.md](logs/README.md).
13. Commit through `MSG="scope: subject" make commit` (never bare `git commit`) so the commit subject is announced through the configured alert backend and the message is archived in `logs/<commit_hash>.log`; stage files with `git add` first. Prefix MSG as an environment variable — make expands `$` in `make MSG=...` arguments and would silently alter the message.
14. Update documentation with the code: edit the affected folder `README.md` (the one whose files or behaviour changed), its `API.md` for any public signature/class/struct/enum/shader-interface change, any parent/sibling index that points to it, the relevant `docs/handbook/chapters/...` chapter/figures/decision record, and any `docs/specs/` specification. Verify with `make docs`. The root `README.md` only changes when the high-level feature list, build/run flow or documentation map changes. See "Documentation" above; documentation is part of the definition of done.
15. Fan out to multiple subagents by default. Any task with two or more independent parts (codebase exploration, per-subsystem research, separate file edits, doc sweeps, review/verification passes) should be split across several subagents launched concurrently in the same message, not handled serially by one agent. Work serially only when the steps genuinely depend on each other or the task is one trivial edit. Give each child full context, keep file ownership disjoint so they cannot conflict, and review/integrate their results yourself before finishing.
16. Follow the one-type-per-header rule in [`docs/specs/coding-rules.md`](docs/specs/coding-rules.md): one public struct/class/enum per `.hpp`, matching `.cpp` for non-trivial behaviour, include the owning header instead of an umbrella, explicit dependencies and no mutable globals. When you touch an un-split header, migrate the type you are changing in the same change; new code follows the rule immediately. `weather/` is the reference folder.

---

## Changelogs

Release notes live in `changelogs/`, one `vX.Y.Z.md` file per tag. The format,
section order, writing rules and per-release workflow are documented in
`changelogs/README.md`. Never list WIP, disabled experiments or unreleased work
in a release file.

---

## Before Finishing Any Task

Verify that:

- No validation errors are introduced.
- Resources are properly destroyed.
- Synchronization is correct.
- Feature detection is preserved.
- No unnecessary allocations are added.
- The solution follows modern Vulkan best practices.
- The affected `README.md` files, `API.md` files, `docs/specs/` specifications and `docs/handbook/` chapters/figures are updated to match the code (new/removed files, changed behaviour, signatures, links), and `make docs` builds the handbook successfully.

If multiple implementations are possible, prefer the simplest one that remains performant, maintainable, and compatible across vendors.