# `src/app/` API

Application-level controllers composed by `MyApp`: deterministic benchmark camera paths, the background Blender export job, the GPU droplet simulation, the GPU timestamp profiler and the process-wide single-instance guard.

## Classes

### `MyApp` compressed-table host hooks (`MyApp.hpp`)

- `void refreshCompressedTable(uint64_t frameIndex)` — after `upload()`, maps the active scene's compressed layer documents (`Scene::compressedLayers()` + `compressedLayerIds()`) to the current raymarch root order by `Layer::Id` and packs a combined `SdfCompressedGpuTable` via `SdfCompressedSceneGpuPacker::pack(docPtrs, rootIndices, min(layerRoots.size(), 256), config)`. Packs a new version only when the change key changes: `raymarchTable_.version`, `Scene::compressedDocumentRevision()`, `Scene::sdfCompressionRevision()`, remote flag and root layer ids; `OctreeRaymarchRenderer::uploadCompressed(frameIndex, words, version)` is called every ready frame and reuses the matching revision when unchanged. The one-shot headless hook `VULKAN_SDF_COMPRESSION=<algorithm name|1>` compresses every non-global layer after content is ready, records stats and publishes documents; optional `VULKAN_SDF_COMPRESSION_DEBUG=<view name|index>` and `VULKAN_SDF_COMPRESSION_LOD=<level>` select the debug view and explicit LOD. Logs `[raymarch] VULKAN_SDF_COMPRESSION=...` and `[raymarch] compressed GPU table revision ...`.
- `void clearCompressedTable()` — clears the host packing state and uploads empty words to all `MAX_FRAMES_IN_FLIGHT` renderer slots on scene reset and tab switch.

### `MyApp` climate profile hooks (`MyApp.hpp`)

- `bool ensureWeatherLibrary()` — lazily loads the `.vkweather` library through `WeatherDocumentLibrary::loadBuiltins()` (honours `VULKAN_WEATHER_LIBRARY`, staged/repository `assets/weather`); returns cached success or logs the library error.
- `bool applyDocumentWeatherProfile(scene::SceneTab&, bool preserveLook = false)` — resolves the tab document's `weatherProfile` (or Mediterranean default when absent; disabled references call `clearWeatherProfile()`), applies `VULKAN_WEATHER_PROFILE` override when set, seeds simulation start date/time from `initialEnvironment.weather` or legacy live season/time, binds the profile/document/config to the scene's `WeatherSystem` (optionally migrating the existing live look into the profile's active palette when `preserveLook`), stores the resolved path, captures the environment and logs the attachment. Called on content completion and tab switch when the tab has no attached profile.
- `weatherDocumentLibrary_` / `weatherLibraryLoaded_` — owned library cache; `applyPersistentEnvOverrides()` reasserts `VULKAN_DAY_DURATION_MINUTES`, `VULKAN_SIM_SPEED`, `VULKAN_SIM_DATE`, `VULKAN_SIM_TIME`, `VULKAN_SIM_PAUSED` and the existing weather/sky/atmosphere/sun overrides after loads and tab switches.

### Extracted MyApp controllers

These modules were moved out of `src/app/MyApp.cpp` to keep the entry point an
orchestrator. All dependencies are injected explicitly; none names `MyApp`.
- `RaymarchBuildResult`, `RaymarchSamplesResult`, `PendingRaymarchSamples` and
  `FoliageLayerRange` (own headers): header-only stage results and per-layer
  card ranges lifted out of `MyApp`; no behaviour, so no `.cpp`.
- `AgentController` (`AgentController.hpp`, `AgentContext.hpp`): constructor `(AgentContext)`, `installHandlers(SceneServer&)`, `text(const std::string&)`, `render(const AgentRenderRequest&, AgentRenderResult&, std::string&)`, `drainTasks()`, `processBrushTasks()`, `fovDegrees() const`; owns the queued command dispatch previously in `MyApp`. Handles `animation.*` Graph Editor commands via `ctx_.animationEditor` (pure CPU commands directly on the transport thread, `animation.render.start` queued on the render thread, status/cancel through thread-safe bridge snapshots) and installs the WebServer animation video handler.
- `CommandLine` (`CommandLine.hpp`): `CommandLineOptions parseCommandLine(int, char**)`, `void applyCommandLineToEnvironment(const CommandLineOptions&)`, `void raiseRealtimePriorityLimit()`.
- `AgentJsonHelpers` (`AgentJsonHelpers.hpp`): free functions `agentVec3`, `agentQuat`, `agentReadNumber`, `agentReadVec3`, `agentReadQuat`, `agentBoolish`, `agentLower`, `agentOkResult`, `agentErrorResult`, `agentErrorJson`, `agentLookAtQuat`, `agentLayerJson`, `agentBrushJson`, `agentApplyBrushFields` in `namespace app::agent_helpers`.
- `BrushSdfFactory` (`BrushSdfFactory.hpp`): `loadSvgShapeCached`, templated `forEachBrushSDF` (delegates to the single primitive switch in `sdf/composition`), `applyBrushWithEffect`, `brushEntryBounds`, `unionBoundingSpheres`, `computeBrushBounds` in `namespace app::brush`.
- `BrushUndoHistory` (`BrushUndoHistory.hpp`): `ensureBase(Layer::Id, Octree&)`, `record`, `clear`, `size`, `empty`, `layers()`; owns `BrushHistoryEvent` and `LayerBrushHistory` records in separate headers.
- `BrushMaterialSync` (`BrushMaterialSync.hpp`): `configure(SceneRenderer*, std::vector<MaterialProperties>&, MaterialManager&, VulkanApp*)`, `sync(const BrushEntry&)`.
- `BrushPreviewController` (`BrushPreviewController.hpp`): `configure(VulkanApp*, SceneRenderer*, Brush3dManager&, glm::vec3& sweepStart, glm::vec3& targetSweepStart)`, `update(uint32_t frameIndex)`; owns the revision-cached `CompiledCompositeBrush`.
- `SceneMaterialOverrides` (`SceneMaterialOverrides.hpp`): constructor `(std::vector<MaterialProperties>&, MaterialManager&, VulkanApp*, std::size_t patternBase, scene::SceneMaterialController*)`; `configurePatterns(bool)`, `applyPatternTest()`, `applyBlendTest()`.
- `VegetationSampler` (`VegetationSampler.hpp`): `VegetationBucketData` / `VegetationBucket` records and pure `buildVegetationSamples(...)` over the raymarch table. Roots whose layer id is a tree layer (`isTreeLayer`) or a desert plant layer (`isPlantLayer`) are skipped in the full and scoped walks. Each surface-crossing candidate consumes one extra deterministic PRNG draw and is rejected when it exceeds `vegetation::clumpAt(x,y,z)` from `src/world/vegetation/VegetationClump.hpp` (world-space clump field in [0.55,1]); the field depends only on world position, so scoped rebuilds remain identical to full builds.

### `AgentController` (`AgentController.hpp`)

Owns the agent JSON command queues and dispatch. Transport threads enqueue a
command and block on its one-shot result; the render thread drains commands
before input and applies deferred brush edits after present. All app/VulkanApp
operations are injected through [`AgentContext`](AgentContext.hpp), so it never
names `MyApp` and the wire protocol stays unchanged
([docs/specs/agent-api.md](../docs/specs/agent-api.md)). Copy-disabled.
- `explicit AgentController(AgentContext context)` — borrows the supplied live state and callbacks.
- `void installHandlers(SceneServer& server)` — installs the JSON text and `/render` callbacks; the server remains owned by the caller.
- `std::string text(const std::string& payload)` — WS text entry point; returns a self-contained JSON reply and never throws.
- `bool render(const AgentRenderRequest& request, AgentRenderResult& out, std::string& error)` — HTTP `/render` entry point; applies the camera override on the render thread, then the injected capture callback.
- `void drainTasks()` — FIFO command pump called from `update`/`updateBoot`; a command that parked a brush edit sets `deferred` and produces no immediate reply.
- `void processBrushTasks()` — applies deferred brush edits from `postSubmit()` and wakes each waiter once.
- `float fovDegrees() const` — current agent-controlled vertical FOV in degrees (clamped to `[10, 150]` when applied by the projection).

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
- `ImFont* headingFont()` — SemiBold heading face under `Futuristic`, the classic body face under `Classic`; null before `loadImGuiThemeFonts()`.

### `DropletController` (`DropletController.hpp`)

Owns the GPU droplet simulation/renderer and the per-scene SDF collision region; copy-disabled. Main-scene/Maximum defaults leave `Settings::dropletsEnabled=false`; `MyApp::ensureDroplets()` only builds when enabled, and Animation Studio `effects.particles.*` tracks / Particle Physics preset enable and deterministically reset it per sequence.
- `DropletController()` / `~DropletController()` — construction/teardown.
- `DropletController(const DropletController&) = delete` / `DropletController& operator=(const DropletController&) = delete` — no copying.
- `void ensure(VulkanApp* app, World& world, const Settings& settings)` — builds the SDF collision region and GPU simulation for the active world once.
- `void destroy(VulkanApp* app)` — drops the simulation on a scene/tab change; renderer pipelines are kept.
- `void shutdown(VulkanApp* app)` — full teardown, including the renderer.
- `uint32_t dispatch(VulkanApp* app, VkCommandBuffer cmd, const Settings& settings, float frameDelta, float forcedDt, bool resetRequested, bool simulate = true)` — records the physics dispatch into the solid command buffer and returns the particle count to draw; `simulate=false` only prepares the draw count (deterministic offline sub-samples hold the base frame state).
- `void resetForDeterministicRender(VulkanApp* app, const Settings& settings)` — offline reset: fixed spawn seed (1), reset timer zero and current radius.
- `void advanceOfflineSimulation(VulkanApp* app, VkCommandBuffer cmd, const Settings& settings, float frameDelta)` — one deterministic simulation step (no draw) for offline pre-roll/skipped/rendered frames; records the compute dispatch into `cmd`.
- `void draw(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex, VkDescriptorSet mainSet, VkImageView skyView, const Settings& settings)` — draws the ray-marched droplets inside the solid color/depth scope after the terrain draw; no-op when empty.
- `void updateStats(const Settings& settings, float frameDelta)` — throttled diagnostic readback (`VULKAN` droplet stats).
- `glm::vec3 spawnCenter() const` — spawn centre computed when the simulation is built (terrain height + `dropletSpawnHeight`), used by Animation Studio preset framing.
- `bool ready() const` — readiness query for the owned simulation.

### `GpuProfiler` (`GpuProfiler.hpp`)

GPU timestamp profiler owning the per-frame query pools, readback and stall attribution dump; `MyApp` only marks intervals and reads `Times`.
- `static constexpr uint32_t kQueryCount = 32` — timestamps per frame slot.
- `static constexpr uint32_t kFramesInFlight = 3` — query-pool slots.
- `~GpuProfiler()` — defaulted destructor; call `destroy()` to release the query pools.
- `void create(VulkanApp* app)` / `void destroy(VulkanApp* app)` — create/destroy the per-frame query pools; a zero `timestampPeriod` leaves them uncreated and profiling disabled.
- `bool enabled() const` / `void setEnabled(bool enabled)` — profiling gate.
- `void resetSlot(VkCommandBuffer cmd, uint32_t frame, uint32_t first, uint32_t count)` — resets a timestamp range; no-op when profiling is disabled or the pool was not created.
- `void markTop(VkCommandBuffer cmd, uint32_t frame, uint32_t slot)` / `void markBottom(VkCommandBuffer cmd, uint32_t frame, uint32_t slot, VkPipelineStageFlags2 stage = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT)` — writes the interval boundaries with `vkCmdWriteTimestamp2` when core synchronization2 is available; otherwise falls back to `vkCmdWriteTimestamp` at top/bottom-of-pipe. The all-commands start waits for prior work, so an interval cannot absorb the previous frame's queue tail. The optional end `stage` must be a single stage (Vulkan timestamp VUID); the leaf-card end marker uses `VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT` to place the tail after its fragment writes.
- `void readback(VulkanApp* app, uint32_t frame)` — main thread: consumes the completed frame's timestamps into `times()`.
- `Times& times()` / `const Times& times() const` — last readback results.

### `SingleInstanceLock` (`SingleInstanceLock.hpp`)

Exclusive cross-process application lock built on `flock(2)`; `main()` acquires it before constructing `MyApp` and keeps it alive until the process exits.
- `SingleInstanceLock()` / `~SingleInstanceLock()` — default construction; the destructor releases the lock.
- `SingleInstanceLock(const SingleInstanceLock&) = delete` / `SingleInstanceLock& operator=(const SingleInstanceLock&) = delete` — no copying.
- `bool acquire()` — opens/creates the fixed per-user lock file (`/tmp/vulkan-engine-app-<uid>.lock`, independent of the working directory and `XDG_RUNTIME_DIR`) and takes an exclusive lock. When another instance owns it, logs that instance's PID and blocks until it exits, then continues. Retries on `EINTR`. Returns `false` if the file cannot be opened or locked for an unexpected reason (the caller keeps running without the guard).
- `void release()` — closes the descriptor, releasing the lock; idempotent.
- `bool held() const` — true while this object owns the lock.
- `const std::string& path() const` — the lock file path chosen by `acquire()`.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `RaymarchBuildResult` | `RaymarchBuildResult.hpp` | `bool ok`, `uint64_t generation`, `double buildMs`, `RaymarchBuildMode mode`, `size_t dirtyBuckets`, shared immutable `sampleTable` / `previousSamples`, `RaymarchDirtyRegion dirty`, `bool scoped` | Stage-1 build result. |
| `RaymarchSamplesResult` | `RaymarchSamplesResult.hpp` | `generation`, `sampleMs`, `totalSamples`, `grassPatches`, `sampledPatches`, `dirtyBuckets`, `replacedBuckets`, `bucketCount`, `reusedPrevious`, shared immutable `buckets` | Stage-2 sampling result. |
| `PendingRaymarchSamples` | `PendingRaymarchSamples.hpp` | shared immutable `table` / `previous`, `RaymarchDirtyRegion dirty`, `generation`, `scoped` | In-flight stage-2 job. |
| `FoliageLayerRange` | `FoliageLayerRange.hpp` | `Layer::Id layer = -1`, `uint32_t count = 0` | Per-layer card range; the hidden tail is trimmed by one visible-instance count. |
| `AgentContext` | `AgentContext.hpp` | borrowed `Camera`, `World*`, `unique_ptr<SceneManager>`, `SceneRenderer*`, `Brush3dManager`, `BrushUndoHistory`, `MaterialMixLibrary`, `Settings`, `SceneTypeRegistry`, `TestShape`, `TestTextConfig`, dirty flags; `std::function` callbacks for render-thread/capture operations, `surfaceEffectStoreDocument` for V8 scene saves and `AnimationEditorApi* animationEditor` | Owned by `MyApp`; the controller only borrows it. `testTextConfig` carries the TestShape::Text inputs for `scene.generate`; `animationEditor` points to MyApp's Graph Editor transport bridge. |
| `AgentController::AgentResult` | `AgentController.hpp` | `mutex`, `cv`, `done`, `response` | One-shot reply shared between transport and render threads. |
| `AgentController::AgentTask` | `AgentController.hpp` | `json`, `result` | Queued command plus its reply slot. |
| `AgentController::AgentBrushTask` | `AgentController.hpp` | `entry`, `sweepStart`, `result` | Brush edit deferred to `postSubmit`. |
| `BenchCameraController::Path` | `BenchCameraController.hpp` | `None`, `Static`, `Pan5`, `Pan60`, `Dolly`, `Strafe` | Path selector. |
| `GpuProfiler::Times` | `GpuProfiler.hpp` | `depthPrepass`, `sky`, `solidDraw`, `vegetation`, `water`, `postProcess`, `imgui`, `sdf`, `sdfCpu`, `video`, `cull`, `brush`, `cards`, `impostors`, `octreeTraversal`, `octreeShading`, `octreeSolidShade`, `octreeWaterShade`, `octreeMarch`, `cpuUpdate`, `cpuRecord`, `cpuRecordCull`, `cpuRecordUbo`, `cpuRecordDesc`, `cpuRecordBarrier`, `fps` (all `float`); `float gpuTotal() const` | `gpuTotal()` sums traversal, sky, solid, vegetation, SDF, post, ImGui, cull, brush and video; `solidDraw` already contains shading/impostors/droplets, so `octreeShading`, `octreeSolidShade`, `octreeWaterShade`, `cards` and `impostors` are informational subsets (cards/impostors/shading are not added twice) and `octreeMarch` is traversal + shading for the compact column. `octreeSolidShade`/`octreeWaterShade` come from split timestamp intervals 4/5 and 6/7 around `drawSolidShading()`/`drawWaterShading()`. `depthPrepass` and `water` are retained only for the Profiling widget and remain 0 because those intervals are no longer recorded or read. `cpuRecordCull` (cull task join), `cpuRecordUbo` (projection + `uboStatic` build/upload + per-window UBO), `cpuRecordDesc` (main-thread descriptor-set refresh) and `cpuRecordBarrier` (async pass record/submit/join block, including the recorded layout transitions and pipeline barriers, plus the video pass) are attribution buckets inside `cpuRecord`; small gaps between them are in neither. |

## Contracts

- `GpuProfiler` uses 32 timestamps and 3 frame slots; `timestampPeriod == 0` disables profiling without creating the pools. Slots 14/15 (legacy raster water) and the old depth intervals are retired and never written or read; live slots are 0-1 (octree traversal), 2-3 (combined octree shading), 4-5 (solid shading), 6-7 (water shading), 8-9 (sky), 10-11 (solid), 12-13 (vegetation), 16-17 (post), 18-19 (ImGui), 20-21 (video), 22-23 (SDF), 24-25 (cull), 26-27 (brush preview), 28-29 (leaf cards) and 30-31 (tree impostors). `MyApp::recordFrame` resets slots 0..7 each frame and brackets `drawSolidShading()`/`drawWaterShading()` with slots 4/5 and 6/7.
- The throttled console line is machine-readable and has no depth/water fields: `[gpu] total=<ms> sky=<ms> solid=<ms> veg=<ms> post=<ms> imgui=<ms> octreeT=<ms> octreeS=<ms> sdf=<ms> cull=<ms> brush=<ms> video=<ms> cards=<ms> impostors=<ms> fps=<rate>`. It only prints frames above 40 ms: every 32nd readback with `VULKAN_BENCH_REPORT=1`, at most once per second otherwise (T12). The shutdown summary keeps `frames`, `gpu`, `post`, `sky`, `cpu_update`, `cpu_record` and `cull`, `brush`, `video`, `cards`, `impostors`, `traversal`, `solid`, `veg` means, then appends `gpu_median`, `gpu_p95`, `cpu_update_median`, `cpu_update_p95`, `cpu_record_median`, `cpu_record_p95` (linear interpolation over the same ready-frame samples as the means), the `cpu_record_cull`, `cpu_record_ubo`, `cpu_record_desc`, `cpu_record_barrier` means and the split-shading `shade_solid`, `shade_water` means. `frames` is tied to the update-side ready counter, so `VULKAN_BENCH_EXIT_AFTER=N` reports `frames=N` (T9).
- `DropletController::destroy()` drops only the simulation; `shutdown()` also releases the renderer. See [docs/specs/water_droplets.md](../docs/specs/water_droplets.md).
- `BlenderExportController` hands the finished `blender_export::Stats` to the UI exactly once through `takeStatus()`; the file set is documented in [docs/specs/blender_export.md](../docs/specs/blender_export.md).
- `SingleInstanceLock` uses `flock`, so the kernel drops the lock on any exit (including a crash) and the lock file is intentionally left on disk. The descriptor is `O_CLOEXEC`, so child processes cannot extend the lock's lifetime; the lock is per user at a fixed `/tmp` path (not per working directory and not keyed on `XDG_RUNTIME_DIR`), so a release build, a debug build, `--serve` and any copied folder of the app all serialize against each other.
- `AgentController` marshals every mutation onto the render thread: transport
  threads park a task and wait (30 s default, 15 s for render preparation,
  20 s for the capture callback); `drainTasks()` answers immediately and
  `processBrushTasks()` answers after the octree edit. The command names and
  JSON schema are defined in [docs/specs/agent-api.md](../docs/specs/agent-api.md).
- Controller ownership follows `MyApp`: none of these classes implement UI or scene loading.


### `ProceduralTextureLabGpu` (`ProceduralTextureLabGpu.hpp`)

- `bool initialize(VulkanApp* app)` — allocates the fixed 215776-byte host-visible/host-coherent composition + graph table buffer and publishes a zero table; `void shutdown(VulkanApp* app)` destroys it. The first `uploadIfChanged()` publishes the header, entries, `definitionGraphs[113]` and `entryGraphs[8]` together.
- `bool ready() const`, `const Buffer& buffer() const`, `VkDeviceSize size() const`, `const ProceduralLabGpuTable& table() const`.
- `bool uploadIfChanged(VulkanApp* app, const ProceduralTextureLabState& state, const ProceduralSdfSettings* quality, float* cpuPackMs = nullptr, float* uploadMs = nullptr)` — revision-gated pack + diffed persistent-mapping copy of changed header+biome/entry records, definition-graph block and per-entry graph records; returns true when bytes changed.
- `uint32_t activeEntryCount() const`, `float maxReliefMeters() const`, `uint64_t uploadCount() const`, `uint64_t uploadedBytes() const`, `uint64_t lastUploadedRevision() const`, `uint64_t lastUploadBytes() const`, `uint64_t lastChangedEntries() const`, `double lastUploadMs() const`.

### `AnimationStudioController` (`AnimationStudioController.hpp`)

Owns the live `AnimationProject`, `AnimationClock`, `AnimationPropertyRegistry`, preview playback and deterministic offline render pipeline, including clamped CrossFade two-shot linear-light dissolves, EXR/PNG sequence export and the deterministic preparation/drain of per-frame targets, procedural caches, video textures and GPU particle state.
- `void initialize(MyApp*)`, `void shutdown(bool deviceLost)`
- `AnimationProject& project()`, `AnimationClock& clock()`, `AnimationPropertyRegistry& registry()`, `refreshPropertyRegistry()`, `refreshPropertyRegistryIfNeeded()`
- `void play()`, `pause()`, `stop()`, `stepFrame(int)`, `goToFirstFrame()`, `goToLastFrame()`, `setCurrentFrame(int64_t)`, `setLooping(bool)`, `setPreviewEnabled(bool)`, `configureClockForActiveSequence()`
- `void beginInteractiveFrame(float wallDeltaSeconds)`, `applyInteractiveState()`, `pollBackgroundJobs()`
- `bool saveProject(path,error)`, `loadProject(path,error)`, `newProject()`, `std::string resolvedProjectScenePath(error = nullptr) const`, `bool requestProjectSceneLoad(error = nullptr)` (resolves the project's canonical `assets/scenes/*.vkscene` reference and requests the scene document through `SceneManager::requestLoadFile` when it differs from the active scene)
- `bool currentPropertyValue(id, AnimationValue&)`, `int keyCurrentProperty(id, frame)`
- `bool importAudioFile(path,error)`, `refreshAudioWaveforms()`
- `bool startRender()` (combined project timeline using the active sequence's render settings), `bool startRenderSequence(int sequenceIndex, bool forceMp4 = true)` (one sequence on its local timeline into `<outputDirectory>/<slug>/<video>`), `bool startRenderAllSequences(bool forceMp4 = true)` + `bool batchRenderActive() const` (queued per-sequence MP4 exports), `bool addBulletAnimationSequence(std::string* error = nullptr)`, `bool addParticlePhysicsSequence(std::string* error = nullptr)`, `void cancelRender()`, `bool startEncodeCompletedSequence()`, `bool driveOfflineFrame()`, `bool renderActive()`, `bool mp4Encoding()`
- `Diagnostics diagnostics()` (nested struct: state, counters, queue/ring occupancy, timings, ETA, paths, status/error), `bool ffmpegAvailable()`
- `void applyRenderSettingsOverrides(const RenderSettings&)`, `bool applyActiveSequenceAtTime(double,float)`
- Command-driven v2 layer: `AnimationCommandRuntime& commandRuntime()`, `AnimationAppSceneHost* sceneHost()`, `bool submitAnimationCommand(AnimationCommand,error)`, `bool executeAnimationCommand(AnimationCommand,error)`, `bool executeAnimationCommandNow(AnimationCommand,error)`, `bool applyLiveBrushCommand(const BrushEntry&, sweepStart, uiBrushIndex, error)`, `bool recordingEnabled()`, `void setRecordingMode(AnimationRecordingMode)`, `AnimationRecordingMode recordingMode()`, `bool validateProject(error,warnings)`, `bool rebuildFromRecipe(error)`, `bool exportPortableProject(directory,error)`, `bool seekToFrameDeterministic(frame,error)`, `bool undoRuntimeCommand(error)`, `bool redoRuntimeCommand(error)`, `std::string runtimeStatus()`, `bool renderCurrentFrame()`, `bool renderFrameRange(start,end)`.
- Version 2 start-render path validates the project/assets, reconstructs the Scene Recipe and replays the command log/simulation at exact frame timestamps (`configureRuntimeFromProject`/`commandRuntime_.reset` then `advanceTo` per output frame), reports frame/command failure context, and supports current-frame/range/full renders. `play()/stepFrame()/setCurrentFrame()/beginInteractiveFrame()/applyInteractiveState()` advance/seek the runtime deterministically and execute discrete recorded commands once.
- `buildEncoderConfig(plan)` passes the rendered sequence's editable `overlayLayers` (or the active sequence's layers for the combined project timeline) into `OfflineEncoder::Config`; the encoder worker preloads image/font assets, opens Video layers through FFmpeg, and composes them over every final frame at its timestamp with per-layer opacity and optional chroma-key removal (the default branding video banner is green-keyed so final exports ignore the green). Nested `RenderState { Idle, Rendering, Draining, Mp4Stage2 }`. Driven by `MyApp::renderOfflineFrame()` from `VulkanApp::drawFrame()`; start is deferred to `MyApp::postSubmit()` so no acquired swapchain frame is active during target resize. Per-sequence renders evaluate `AnimationSequence` tracks at local 0-based time, apply/deterministically reset effect tracks before pre-roll, force unique output directories/slugs, and continue a batch only after each sequence's render/MP4 encode returns to Idle (the host returns from `driveOfflineFrame` for the transition frame so no interactive frame is recorded into the new offline session).

### `AnimationAppSceneHost` (`AnimationAppSceneHost.hpp`)

Implements `AnimationSceneHost` over `MyApp`:
- `hostName()` returns `"myapp-live"`; `hostReset(recipe,error)` validates/reconstructs (non-referenced recipes clear non-global octrees without frame-fence waits, clear collectors, mark raymarch dirty and rebuild base layers; referenced legacy recipes preserve live scene identity and apply initial environment/state); `hostConfigureScene`, `hostLayerOperation`, `hostObjectOperation`, `hostMaterialOperation` (logical sidecar records), `hostBrushOperation` (stable-id `BrushEntry` map using `brushEntryFromJson`/`brushEntryToJson`; edits never reapply; `apply` uses the command's complete snapshot and calls `MyApp::applyBrushEventToLayer`), `hostEnvironmentOperation` (sky/atmosphere/clouds/wind/water/snow/sun/light/moon/weather preset/time/season/enabled), `hostCameraOperation`, `hostRenderOperation`, `hostPropertyOperation`, `hostApplySimulation` (applies deterministic seeded fixed-step state to live weather/sky/cloud/fog/wind/water/snow/sun), optional `hostReadBrush`, `hostLogicalStateHash`.
- Accessors `findBrush(id)`, `renderSettingsOverrides()`, `simulationState()`, `appliedBrushCount()`.

### `AnimationEngineSnapshot` (`AnimationEngineSnapshot.hpp`)

`void capture(MyApp&)`, `void restore(MyApp&) const`, `bool valid() const`. Snapshots/restores Settings, camera pose/speeds, cloud and dust wind drift accumulators, Sky/Cloud/Atmosphere/Wind settings, water params, SDF smoke/bullet effect config, light collection blob, WeatherSystem blob, per-layer enabled/impostor flags and procedural material settings.

### SDF wall destruction integration

Volumetric sunlight integration: `MyApp::applyVolumetricEnvOverrides()` mirrors the `Settings::volumetricSunlight` block/presets/debug views for headless runs and is re-asserted after scene/profile restores; `preRenderPass()` idle-recreates scaled `VolumetricSunlightRenderer` targets on resolution change and calls `prepareFrame()` after the scene UBO is finalized; the solid-shade task records `VolumetricSunlightRenderer::recordPass()` after solid depth is published and before `tlSolid` is signaled; `drawSceneComposite()` passes the output view, active flag and debug flag into `PostProcessRenderer::render()` (post binding 22; 96-byte push block). `VULKAN_SUN_DRIFT` rotates the primary directional light for moving-sun validation.
Matrix Digital Rain Sphere integration: `MyApp` owns `MatrixSphereRuntime matrixSphereRuntime_`; `activeSceneIsMatrixSphere()`, `syncMatrixSphereRuntime(const MatrixSphereSettings&, double)` and `syncCinematicSceneRuntime()` configure/update it from `sceneConfiguration.matrixSphere` (or sequence tracks via `AnimationStudioController::syncMatrixSphereRuntime`). `preRenderPass()` lazily calls `MatrixSphereRenderer::init()`/`prepareFrame()` for the active matrix scene; the solid-shade task records `recordPrepass()` before and `drawScene()` inside the solid colour/depth scope; `drawSceneComposite()` builds `MatrixLensFlareUniform` and passes it with `MatrixSphereRenderer::sourceMaskView(frameIdx)` to `PostProcessRenderer::render()` (bindings 42/43). `VULKAN_ANIMATION_AUTOTEST=matrix_sphere`/`matrix-sphere` requests `scene::kMatrixSphereType`, builds/saves the 4 s 30 FPS 1280×720 project `matrix_sphere.vkanim` (empty overlays, all `matrixSphere.*` constant tracks, Catmull-Rom orbit/push-in camera + FOV/roll), and starts the existing offline render. Optional validation env overrides in that mode: `VULKAN_MATRIX_DISABLE_SHADOWS`, `VULKAN_MATRIX_DISABLE_FLARE`, `VULKAN_MATRIX_DISABLE_GLYPHS`.

`MyApp` owns `SdfWallDestructionSimulation wallDestructionSimulation_`; `void syncWallDestruction(const SdfWallDestructionSettings&, double localTimeSeconds)` clamps/configures the simulation (reset on settings content-hash change), seeks via whole fixed steps/checkpoints and disables it when `enabled` is false; `bool wallDestructionRenderActive() const` and `const SdfWallDestructionSimulation& wallDestructionSimulation() const` expose the runtime state. `AnimationStudioController::addWallDestructionSequence(std::string* error)` creates a 4 s sequence with enabled `SdfWallDestructionSettings` and camera push-in tracks. `prepareOutputFrame()`, `applySequenceShot()`, `applyInteractiveState()` and `applyActiveSequenceAtTime()` call `syncWallDestructionRuntime(sequenceIndex, localTime, values)` after applying tracks; it merges `destruction.*` track values over the sequence settings and calls `MyApp::syncWallDestruction(settings, localTime)` (fixed 120 Hz steps, checkpoint seek; timeline temporal sub-samples never advance physics). `MyApp::update()` publishes the dynamic SDF snapshot via `OctreeRaymarchRenderer::uploadDynamicSdf()`. `MyApp` also owns `std::unique_ptr<AnimationEditorApi> animationEditor_`, installs its render callbacks into the existing `AnimationStudioController` (`loadProject`/`startRender`/diagnostics/cancel), publishes `AnimationEditorRenderStatus` snapshots via `publishAnimationEditorRenderStatus()` from `update()` and `renderOfflineFrame()` (plus consuming cancel requests in `renderOfflineFrame()`), and passes the bridge pointer through `AgentContext::animationEditor`. `VULKAN_ANIMATION_AUTOTEST=wall_destruction` requests the dedicated `wall-destruction` scene, saves the per-sequence `.vkanim` to `assets/animations/brick_wall_destruction.vkanim` by default (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides the project directory; `scene.path` points at `assets/scenes/wall-destruction.vkscene`), renders 120 frames at 30 FPS in Maximum quality and writes `brick_wall_destruction.mp4` under `VULKAN_ANIMATION_OUTPUT` (default `output/animations`).

## Cinematic scene runtime

`MyApp` owns `BrickTextRuntime brickTextRuntime_`, `ProceduralBiomeTextRuntime biomeTextRuntime_`, a dedicated `ProceduralTextureLabState biomeTextLabState_` and the save/restore bookkeeping for the diorama grass scale. `bool activeSceneIsBrickText() const` / `bool activeSceneIsBiomeText() const` test the active registered scene type. `void syncCinematicSceneRuntime(float sceneTimeSeconds)` runs at the start of `MyApp::update()` (before the Lab table upload and dynamic-SDF upload): for `brick-text-cinematic` it configures (once) and updates `BrickTextRuntime`, and `update()` passes `brickTextRuntime_.bodies()` to `OctreeRaymarchRenderer::setDynamicSdfBodiesOverride()`; for `procedural-biome-text` it lazily initializes and applies the 8-biome composition to `biomeTextLabState_`, which `syncLabCompositionTable()` uploads (the user's `labState_` is untouched) and `setActiveLabComposition` activates the shading-only zero-relief path (`maxReliefMeters = 0`; the shade body adds screen-space normal bump from graph height). Both cinematic scenes temporarily save/override the vegetation renderer's `billboardScale` (0.9 m brick scene, 0.7 m biome scene) and restore it on leaving. `VULKAN_ANIMATION_AUTOTEST=brick_text` and `=procedural_biomes` request the registered `brick-text-cinematic` / `procedural-biome-text` scenes, build deterministic 4 s / 30 FPS Maximum-quality projects (`brick_text_v050.vkanim` / `procedural_biomes.vkanim`) with cinematic camera tracks (plus weather/sun/wind/water/cloud tracks for the brick scene, and for the biome scene a partly-cloudy afternoon environment with sun azimuth/elevation, sky warmth/horizon/zenith colors, three-tier drifts and wind), save the projects to `assets/animations/brick_text_v050.vkanim` / `assets/animations/procedural_biomes.vkanim` by default (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides the project directory; `scene.path` and `sceneRecipe.sceneConfiguration.sourceScene` point at the matching `assets/scenes/*.vkscene` document), and render `brick_text_v050.mp4` / `procedural_biomes.mp4` under `VULKAN_ANIMATION_OUTPUT` (default `output/animations`). `VULKAN_ANIMATION_PREVIEW_FRAME=<n>` renders only frame `n` as a PNG sequence frame (with optional `VULKAN_ANIMATION_PREVIEW_DEBUG=<debug id>`) for diagnostics.


## Surface effects integration

`MyApp` owns the `SurfaceEffectStore` (material slots 0..286), loads/saves `surface_effects.json`, packs/uploads the sidecar buffers through `MaterialManager::syncSurfaceEffects()`, restores V8 scene documents in `contentLoadFinished()`, passes the current store document on UI/agent `.scene` saves, configures the reserved 33 lab material slots at startup and configures/clears the `surface-effects-lab` stacks on scene activation. It includes the geometric stack bound in `ubo.displacementMaxBound`/root scheduling; Graph layers, masks and Graph-driven geometry evaluate through the generic Graph runtime compiled into the flat path, so only an active live procedural material (outside virtual-debug/wall-destruction views) requests the full procedural shading variant. `MyApp::prepareContentLoad()` reconciles the non-global extra layers declared by the tab's `.vkscene` document (`ensureDocumentLayers` with the tab's `previousDocument()` snapshot) generically by stable id/name/renderer, removes no-longer-declared layers, respects disabled forest/plant declarations and keeps the scene forest as the trailing root tail; global forest declarations remain owned by `GlobalTrees` via `installGlobalLayersForTab()`. `contentLoadFinished()` honours scene-document startup policy such as `displacementDefault` unless overridden by `VULKAN_DISPLACEMENT`. The Scene File picker defaults to `.vkscene` (Save Scene serializes the active tab's document recipe via `saveActiveSceneDocument()`) while accepting `.scene` for editable V8 binary snapshots; `VULKAN_SCENE`/`--scene` and agent `scene.load` accept either.

### Football stadium autotest and authored live environment

- `MyApp::applyAuthoredSceneEnvironment(scene::SceneTab&)` — on first activation of a tab whose `.vkscene` document contains an `initialEnvironment` object, applies it through `SceneInitialEnvironmentApplicator` (weather first, then explicit blocks), captures the resulting look into `SceneEnvironment`, logs `[SceneEnvironment] applied authored initialEnvironment for '<type>'` and returns true. Called from `contentLoadFinished()` and `finishTabSwitch()` before restoring scene-specific environment/lighting.
- `VULKAN_ANIMATION_AUTOTEST=football_stadium|football-stadium` — requests `kFootballStadiumType`, waits for content/raymarch/procedural readiness, builds/saves `assets/animations/football_stadium_spring_flyby.vkanim` by default (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides the project directory; single `Spring Stadium Flyby` sequence, 4.0 s, 30 FPS, 120 frames, 1920x1080 default, H.264 MP4, audio disabled, `Custom` quality with `-1` overrides; `scene.path` = `assets/scenes/football-stadium.vkscene`; recipe copied from the built-in document including dynamic layers, materials, environment, seeds and dependency versions; saved copies normalize `outputDirectory` to `output/animations`; the sequence's `overlayLayers` are cleared so the flyby has no default branding overlay cloud while authored sky/atmosphere/clouds remain), starts the offline renderer (video still under `VULKAN_ANIMATION_OUTPUT`) and exits cleanly after encoding. `VULKAN_ANIMATION_WIDTH/HEIGHT` and `VULKAN_ANIMATION_PREVIEW_FRAME` override resolution and single-frame PNG previews.
- `MyApp` data-driven graphics policy: for any document with `sceneConfiguration.program`, `contentLoadFinished()` parses the program after the headless preset and applies `graphicsPolicy` keys `droplets`, `windParticles`, `windRaymarch`, `vegetation`, `grassMode` (`bladed`/`none`), `displacement` and `tessellation`; explicit env gates win (`VULKAN_DROPLETS`/`VULKAN_NO_DROPLETS`, `VULKAN_WIND_RAYMARCH`, `VULKAN_DISPLACEMENT`, `VULKAN_TESSELLATION`, `VULKAN_GRASS`/`VULKAN_NO_VEG`). Football Stadium disables droplets/wind particles/wind-raymarch debug, generic vegetation/grass, displacement and legacy tessellation (fixes the Maximum concrete 32 m height-map displacement sky-hole artifact) while keeping Maximum shadows/reflections/refractions/GI/clouds and live procedural material shading. `prepareLoadOptions()` warms each program's `proceduralMaterialBases()` before content build; `VULKAN_SCENE_LOADED_MATERIALS` forces loaded material bases. `VULKAN_GENERATE_SCENE=football-stadium`, `VULKAN_GENERATE_SCENE=matrix-sphere` (alias `matrix_sphere`/`matrix`) and `VULKAN_FOOTBALL_STADIUM_SCENE=1` select the scene at startup.
- `AnimationStudioController::applyRenderSettingsOverrides()` disables `Settings::windRaymarchEnabled` for every offline render so the interactive wind-velocity debug overlay never contaminates exported frames; cloud `raymarchSteps`/`lightSteps` follow RenderSettings overrides or quality preset.
- `AnimationAppSceneHost::hostReset()` applies recipe weather before explicit `sky/atmosphere/clouds/wind/water/sun/moon/snow/fog` blocks, including cloud `raymarchSteps`/`lightSteps`, and layer resolution accepts numeric string layer ids for dynamic layers created by name/idempotent addition.
- `OfflineFrameCapture::pollCompleted()` calls `vmaInvalidateAllocation()` on the staging buffer before reading pixels.
