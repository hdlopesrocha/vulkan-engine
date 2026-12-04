# `app/` API

Application-level controllers composed by `MyApp`: deterministic benchmark camera paths, the background Blender export job, the GPU droplet simulation and the GPU timestamp profiler.

## Classes

### `BenchCameraController` (`BenchCameraController.hpp`)

Deterministic benchmark camera paths selected from `VULKAN_CAMERA_PATH`; the frame code only asks it to apply the current pose.
- `void configureFromEnvironment(const Camera& startCamera)` — parses `VULKAN_CAMERA_PATH` and captures the start pose; unknown values are reported and leave the controller inactive.
- `void update(Camera& camera, bool frozen = false)` — advances the path by one update and applies it; while `frozen` is true the start pose is held and the frame counter does not advance.
- `void rebaseIfActive(const Camera& camera)` — re-anchors an active path to a newly loaded scene's camera pose.
- `bool active() const` — true when a path other than `Path::None` is configured.
- `Path path() const` — the active path.

### `BlenderExportController` (`BlenderExportController.hpp`)

Owns the background Blender export worker and its progress/status snapshot; copy-disabled and joins in its destructor.
- `BlenderExportController()` / `~BlenderExportController()` — default construction; the destructor joins the worker.
- `bool start(LocalScene& scene, blender_export::Options options, const blender_export::Extras& extras)` — starts an export; fails when one is already running; `options.cancel` is overwritten with this controller's cancel flag.
- `void poll()` — main thread: joins a finished worker and publishes its status snapshot.
- `void cancelAndJoin()` — shutdown: cooperative cancel followed by a join.
- `bool running() const` — true while the worker is active.
- `bool statusPending() const` — true when a finished status has not been taken yet.
- `float progress() const` — current export fraction.
- `std::string phase() const` — current phase label.
- `void requestCancel()` — sets the cooperative cancel flag.
- `bool takeStatus(blender_export::Stats& out)` — transfers the finished job's stats to the UI once.

### `ImGuiTheme` (`ImGuiTheme.hpp`)

Applies the editor visual style and font family. `Futuristic` is the project
default (dark navy shell, cyan accents, sharp corners, Rajdhani Medium body
with SemiBold headings); `Classic` restores the stock ImGui dark style and font
captured from `VulkanApp::initImGui`.
- `void loadImGuiThemeFonts()` — builds the classic and futuristic font families and merges Font Awesome into both; call once while the font atlas is editable.
- `void applyImGuiTheme(Settings::UiTheme theme)` — applies the style and selects the font family in the current ImGui context; no-op without a context.
- `Settings::UiTheme currentImGuiTheme()` — the last applied theme.
- `ImFont* headingFont()` — SemiBold heading face under `Futuristic`, the classic body face under `Classic`; null before `loadImGuiThemeFonts()`.

### `DropletController` (`DropletController.hpp`)

Owns the GPU droplet simulation/renderer and the per-scene SDF collision region; copy-disabled.
- `DropletController()` / `~DropletController()` — construction/teardown.
- `DropletController(const DropletController&) = delete` / `DropletController& operator=(const DropletController&) = delete` — no copying.
- `void ensure(VulkanApp* app, World& world, const Settings& settings)` — builds the SDF collision region and GPU simulation for the active world once.
- `void destroy(VulkanApp* app)` — drops the simulation on a scene/tab change; renderer pipelines are kept.
- `void shutdown(VulkanApp* app)` — full teardown, including the renderer.
- `uint32_t dispatch(VulkanApp* app, VkCommandBuffer cmd, const Settings& settings, float frameDelta, float forcedDt, bool resetRequested)` — records the physics dispatch into the solid command buffer and returns the particle count to draw.
- `void draw(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex, VkDescriptorSet mainSet, VkImageView skyView, const Settings& settings)` — draws the ray-marched droplets inside the solid color/depth scope after the terrain draw; no-op when empty.
- `void updateStats(const Settings& settings, float frameDelta)` — throttled diagnostic readback (`VULKAN` droplet stats).
- `bool ready() const` — readiness query for the owned simulation.
- `uint32_t drawCount() const` — particles drawn in the last dispatch/draw pair.

### `GpuProfiler` (`GpuProfiler.hpp`)

GPU timestamp profiler owning the per-frame query pools, readback and stall attribution dump; `MyApp` only marks intervals and reads `Times`.
- `static constexpr uint32_t kQueryCount = 24` — timestamps per frame slot.
- `static constexpr uint32_t kFramesInFlight = 3` — query-pool slots.
- `~GpuProfiler()` — defaulted destructor; call `destroy()` to release the query pools.
- `void create(VulkanApp* app)` / `void destroy(VulkanApp* app)` — create/destroy the per-frame query pools; a zero `timestampPeriod` leaves them uncreated and profiling disabled.
- `bool enabled() const` / `void setEnabled(bool enabled)` — profiling gate.
- `void resetSlot(VkCommandBuffer cmd, uint32_t frame, uint32_t first, uint32_t count)` — resets a timestamp range; no-op when profiling is disabled or the pool was not created.
- `void markTop(VkCommandBuffer cmd, uint32_t frame, uint32_t slot)` / `void markBottom(...)` — writes the interval boundaries with `vkCmdWriteTimestamp2` at `VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT` when core synchronization2 is available; otherwise falls back to `vkCmdWriteTimestamp` at top/bottom-of-pipe. The all-commands start waits for prior work, so an interval cannot absorb the previous frame's queue tail.
- `void readback(VulkanApp* app, uint32_t frame)` — main thread: consumes the completed frame's timestamps into `times()`.
- `Times& times()` / `const Times& times() const` — last readback results.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `BenchCameraController::Path` | `BenchCameraController.hpp` | `None`, `Static`, `Pan5`, `Pan60`, `Dolly`, `Strafe` | Path selector. |
| `GpuProfiler::Times` | `GpuProfiler.hpp` | `depthPrepass`, `sky`, `solidDraw`, `vegetation`, `water`, `postProcess`, `imgui`, `sdf`, `sdfCpu`, `octreeTraversal`, `octreeShading`, `octreeMarch`, `cpuUpdate`, `cpuRecord`, `fps` (all `float`); `float gpuTotal() const` | `gpuTotal()` sums traversal, sky, solid, vegetation, SDF, post and ImGui; `solidDraw` already contains shading/impostors/droplets, so `octreeShading` is informational and `octreeMarch` is traversal + shading for the compact column. `depthPrepass` and `water` are retained only for the stats overlay and remain 0 because those intervals are no longer recorded or read. |

## Contracts

- `GpuProfiler` uses 24 timestamps and 3 frame slots; `timestampPeriod == 0` disables profiling without creating the pools. Slots 6/7 (depth) and 14/15 (water) are retired and never written or read; the live slots are 0-3 (octree), 8-13 (sky, solid, vegetation), 16-19 (post, ImGui) and 22-23 (SDF).
- The throttled console line is machine-readable and has no depth/water fields: `[gpu] total=<ms> sky=<ms> solid=<ms> veg=<ms> post=<ms> imgui=<ms> octreeT=<ms> octreeS=<ms> sdf=<ms> fps=<rate>`.
- `DropletController::destroy()` drops only the simulation; `shutdown()` also releases the renderer. See [docs/water_droplets.md](../docs/water_droplets.md).
- `BlenderExportController` hands the finished `blender_export::Stats` to the UI exactly once through `takeStatus()`; the file set is documented in [docs/blender_export.md](../docs/blender_export.md).
- Controller ownership follows `MyApp`: none of these classes implement UI or scene loading.
