# Vulkan Engine - AGENTS.md

## Project Overview

This project uses **modern Vulkan** and targets **Vulkan 1.4** when available, while maintaining compatibility with Vulkan 1.3 whenever practical through runtime feature detection. Do not assume that every GPU supports Vulkan 1.4 features. Always query feature support before using any optional functionality. :contentReference[oaicite:0]{index=0}

The codebase is written in modern C++ (C++20 or newer) and prioritizes:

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

| Command | Action |
|---------|--------|
| `make -j8 debug` | **Agent build/verification command.** Debug build (`-O0 -g -DDEBUG`, no ImGui); output is teed to `logs/build.log` automatically |
| `make` / `make -j8 all` | Release build (app + server + shaders, ImGui enabled, `-O3 -march=native`, user's own runs); output is teed to `logs/build.log` |
| `make run` | Release build + run `bin/app` (CWD is `bin/`, never close the app or use timeouts, the program is always closed by the user); app output is teed to `logs/run.log` |
| `make run-debug` | Debug build + run (same logging as `make run`) | (Never close the app or use timeouts, the program is always closed by the user)
| `make serve` / `make serve-debug` | Vulkan **agent server**: release/debug build + run `bin/app --serve --headless --local` (hidden window/UI). Serves `/render`, `/state` and the JSON WebSocket API on `:8090` (override with `VULKAN_SERVE_PORT`) |
| `bin/server --vulkan --port 8090 [--scene path]` | Hand the CPU-only server over to the full Vulkan app in agent-server mode (`execv`); use this for the server workflow that needs `/render` |
| `MSG="scope: subject" make commit` | Commit staged changes (`git add` first), archive the full message to `logs/<commit_hash>.log` and speak the commit subject aloud; **all agents must commit through this target, never bare `git commit`**. MSG must be an environment prefix, not a make variable |
| `make shaders` | Compile `shaders/**/*.{vert,frag,geom,comp,tesc,tese}` → `bin/shaders/**/*.spv` via `glslc` (fallback `glslangValidator`) |
| `make videos` | Convert raw masters in `videos/raw/base/` (and any unconverted clip in `videos/base/`) → square, short-GOP `videos/base/*.mp4` (1024², `-crf 26`) via `scripts/convert_videos.sh`, then stage to `bin/videos/`. `make videos-extra` also handles the optional `videos/raw/extra/`. Every normal build runs `videos-stage` automatically (copy only, no ffmpeg) |
| `make server` | Build headless `bin/server` (no Vulkan/UI linkage, no widgets) |
| `make clean` | Remove `bin/` and generated SPIR-V |
| `make valgrind` | Debug build + valgrind with `valgrind.supp` |
| `VULKAN_GPU_ASSISTED=1 make run-debug` | Debug build + run with GPU-assisted validation (see Validation section; run output is logged to `logs/run.log` automatically) |
| `make install` | Install system deps + fetch ImGui + miniaudio into `third_party/` |
| `make cloc` | Count lines of code (excludes `bin/`, `third_party/`) |
| `make callgrind` | Profiling with valgrind callgrind + kcachegrind |
| `MAKE_JOBS=16 make` | Override parallel jobs (default 8) |

Compiler is `g++` (`-std=c++23 -pthread`). Dependencies via `pkg-config`: glfw3, vulkan, stb, jpeg, gdal, zlib, bluez. Optional Wiimote/Nunchuk via vendored `third_party/wiiuse` (auto-detected, compiled from source). Shaders target `vulkan1.1`. Build outputs go to `bin/` and the binary expects resources (textures, fonts, shaders) relative to CWD — always run from `bin/`. ImGui is only compiled with `-DUSE_IMGUI` (release builds). Never modify `third_party/` files.

## Architecture

Two entry points: `MyApp.cpp` (class `MyApp` extends `VulkanApp`) and `server.cpp` (headless).

- `vulkan/` — Vulkan setup, resource management, renderers (`vulkan/renderer/`)
- `vulkan/renderer/` — renderers grouped by subsystem (`water/`, `solid/`, `video/`, `sdf/`, `rt/`, `sky/`, `vegetation/`, `octree/`, `debug/`, `post/`, `indirect/`, `brush/`, `wind/`); scene infrastructure (SceneRenderer, SceneDescriptorLayout, descriptors/allocators/queues) stays at the root
- `vulkan/ubo/` — GPU uniform buffer structs; `vulkan/ssbo/` — GPU storage-buffer element structs; `vulkan/includes/` — shared shader-interface headers (`shader/` locations + vertex layouts, `debug/` DebugModes)
- `shaders/` — GLSL sources; per-renderer shaders live under `shaders/renderer/<subsystem>/` mirroring `vulkan/renderer/`, compute shaders under `shaders/computation/<subsystem>/` (mirroring the service/renderer that dispatches them; top-level ones like `TextureMixer.comp` sit at `shaders/computation/`), shared code in `shaders/{includes,ubo,ssbo,types}/`
- `space/` — Octree, Tesselator (Surface Nets meshing), ThreadPool, ConcurrentQueue, Processor, Simplifier, OctreeVisibilityChecker
- `sdf/primitives/` — concrete SDF primitives (Box, Sphere, Capsule, Cylinder, Cone, Torus, Tetrahedron, Octahedron, Dodecahedron, Icosahedron, star (stellated) polyhedra, Pyramid, HeightMap via GDAL, RoadDistanceFunction, TriangleStrip, SVG polygon); `sdf/operations/` — CSG ops, interpolation and sweep wrappers; `sdf/effects/` — CPU effect wrappers (Perlin/Voronoi/Sine); `sdf/core/` holds the base class and lattice helpers (SignedDistanceFunction, SDF); primitive geometry/SVG/road helpers live in `sdf/primitives/`
- `events/` — Input system (keyboard, gamepad, nunchuk), EventManager, IEventHandler
- `math/` — Camera, Light, HeightMap, HeightMapTif, PerlinSurface, and the math utilities; `math/geometry/` holds the geometry types (BoundingBox/BoundingCube/BoundingSphere/BoundingVolume, AbstractBoundingBox, ContainmentType, Geometry, BoxLineGeometry, Frustum, Ray, Transformation, Vertex, VertexHasher)
- `services/` — TextureMixer (compute texture blending), VideoTextureService (on-demand video decode → dedicated video texture array + video layer materials, see `docs/videos.md`), BillboardService, ImpostorService
- `server/` — POSIX HTTP/WebSocket transport (`WebServer`), the chunk-streaming scene binding (`SceneServer`), the binary chunk protocol, and the dependency-free JSON/base64 agent API helpers (`AgentApi`); see `docs/agent-api.md`
- `scripts/` — helper scripts, including `convert_videos.sh` (the only video conversion/staging path; the engine loads converted clips only) and `agent_client.py` (dependency-free HTTP/WS client for the agent API)
- `widgets/` — ImGui debug/editor UI (compiled only with `-DUSE_IMGUI`, i.e. release builds)
- `tree/` — AttractorField, TreeGenerator, TreeHandler (branches + foliage SDFs), TreePresets (paper archetypes), TreeParameters (crown/taper/foliage)
- `brushPainters/` — brush painter classes (LandBrush, SimpleBrush, NormalBrush, SvgBrush, WaterBrush)
- `textureCoordPainters/` — TextureCoordPainter implementations (Triplanar, ProjectionX/Y/Z, Angular, Custom)
- `utils/` — LocalScene, MainSceneLoader, FileReader, SettingsFile, Brush3dManager

Three async queues (graphics, vegetation compute, geometry compute) each with own `VkCommandPool`. Uses `deferDestroyUntilFence()` for GPU-safe object cleanup. Frames in flight: 3. StagingRingBuffer for uploads.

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

## Resource Lifetime

Destroy resources in reverse order of creation.

Wait only when necessary.

Avoid vkDeviceWaitIdle except:

- Application shutdown
- Major resource rebuilds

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
12. Commit through `MSG="scope: subject" make commit` (never bare `git commit`) so the commit subject is announced with the alert voice and the message is archived in `logs/<commit_hash>.log`; stage files with `git add` first. Prefix MSG as an environment variable — make expands `$` in `make MSG=...` arguments and would silently alter the message.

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

If multiple implementations are possible, prefer the simplest one that remains performant, maintainable, and compatible across vendors.