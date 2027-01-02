# `src/app/`

Application-level controllers composed by `MyApp`. Each one owns a long-lived
job, GPU resource or process-wide guard behind a small interface so the frame
code only calls `update`, `dispatch` or `draw`, and none of them implement UI or
scene loading.

**API reference:** [API.md](API.md)

> **Layout:** controllers and helpers live in `src/app/controllers/`;
> application-side scene lifecycle lives in `src/app/scenes/`;
> `GraphicsSettingsCommand.hpp` lives in `src/app/commands/`; `MyApp.cpp/.hpp`
> stay at the app root; `ImGuiTheme` lives in `src/core/theme/`.


## Contents

| File / folder | Purpose |
|---|---|
| `AnimationStudioController.hpp/.cpp` | Owns the Animation Studio project/clock/property registry, preview playback + engine snapshot lock, live property application (including `effects.smoke.*`/`effects.bullet.*`/`effects.particles.*`/`destruction.*`/`masonry.*` ownership), offline render job state machine (render extent override, target resize, deterministic target/cache/particle/video preparation, offscreen capture, crossfade two-shot linear-light dissolve, encoder queue, automatic resumable exports with manifest identity/per-frame validation/checksums, resume/restart/MP4-only re-encode/batch recovery, frame range/cancel/two-stage MP4 including EXR input, per-sequence local-timeline MP4 rendering and batch queue, Bullet Animation/Particle Physics/Voronoi Wall Destruction/Real Brick Wall Destruction preset builders), diagnostics and scripted `VULKAN_ANIMATION_AUTOTEST` hook. |
| `AnimationEngineSnapshot.hpp/.cpp` | Consistent snapshot/restore of editable engine state (Settings, camera pose/speeds, cloud and dust wind drift, sky/cloud/atmosphere/wind/water, lights, weather state, layer visibility, SDF smoke/bullet effect config, procedural material profiles) for preview and offline render isolation. |
| `controllers/BrickTextRuntime.hpp/.cpp` | Deterministic time-authored dynamic-SDF construction of the "v0.5.1" brick sign (including the `1` glyph; 64 cells / 128 bodies): mortar backings filling bottom-up by row, jittered clay bricks dropping/settling left-to-right within each row, `kBrickBlock`/`kMortarBlock` records with conservative world bounds. |
| `controllers/ProceduralBiomeTextRuntime.hpp/.cpp` | Eight-biome natural Lab composition animation for the "procedural" word: initializes the 8-entry rotated-Object-mapped, deep-palette, zero-relief procedural state and animates overlapping left-to-right biome bands, strengths/amounts and the packed flow phase on a 4 s loop. |
| `controllers/SdfVegetationSceneBuilder.hpp/.cpp` | Vulkan-free CPU builder for the SDF-repetition vegetation scene: `buildGrassScene()` packs one `SDF_PRIM_GRASS` patch per occupied `patchSize` grid cell from biome `VegetationBucket` samples with material-derived 5-entry palettes and occupancy/lean/flower/plant/height parameters; `buildLeafScene()` creates one `SDF_PRIM_LEAF_CLUSTER` per `FoliageCluster` of every `LayerFoliage` tree transform (normal-aligned, shared def/material per model, ~0.62 m world leaf cells) plus scene-authored `sceneConfiguration.leafCanopies` volumes; `buildScene()` merges both. |
| `BenchCameraController.hpp/.cpp` | Deterministic benchmark camera paths (`static`, `pan5`, `pan60`, `dolly`, `strafe`) selected with `VULKAN_CAMERA_PATH`; captures the start pose and rebases when a new scene loads. |
| `BlenderExportController.hpp/.cpp` | Owns the background Blender export thread, its cooperative cancel flag and the progress/phase/status snapshot polled by the main thread. |
| `DropletController.hpp/.cpp` | Owns the GPU droplet simulation, its `DropletRenderer` and the per-scene SDF collision region; dispatches physics, draws the ray-marched droplets and throttles stats readback; deterministic offline reset (`resetForDeterministicRender`, fixed seed 1) and one-step-per-output-frame `advanceOfflineSimulation`, while `dispatch(..., simulate=false)` only prepares the count for temporal sub-samples. |
| `GpuProfiler.hpp/.cpp` | GPU timestamp profiler with one query pool per frame in flight, interval markers and readback into `Times` (octree traversal/shading, split solid/water shading `octreeSolidShade`/`octreeWaterShade` from slots 4/5 and 6/7, sky, solid, vegetation, video, cull, brush preview, leaf cards, tree impostors, SDF, post, ImGui, CPU update/record with the cull/UBO/descriptor/barrier record sub-timers). The legacy `depthPrepass`/`water` fields stay for the Profiling widget but are no longer measured. |
| `ImGuiTheme.hpp/.cpp` | Project editor themes: the default futuristic navy/cyan style with Rajdhani body/heading fonts and the classic stock ImGui dark style/font, switchable at runtime. |
| `SingleInstanceLock.hpp/.cpp` | Process-wide application lock: an exclusive `flock` on a fixed per-user lock file in `/tmp` (`/tmp/vulkan-engine-app-<uid>.lock`) so only one app instance runs at a time, including across copied folders, working directories and `XDG_RUNTIME_DIR` values; a second launch logs the owner PID and blocks until the first exits. |
| `CommandLine.hpp/.cpp` | Argument and `VULKAN_*` environment parsing for `main()`; the entry point only applies the options and runs `MyApp`. |
| `VehicleLabController.hpp/.cpp` | Vulkan-free Vehicle Lab runtime owner: configures from `sceneConfiguration.vehicle`/`vehicleLibrary`, loads the vehicle and reusable-part libraries, maintains independent instances, applies inspection-mode filtering, opening-panel/wheel/steering interaction baselines, paint/material/transform edits, creator operations, part installation/preview and camera view presets; `applyScenario` parses the semicolon-separated headless control commands used by the validation capture. |
| `AgentController.hpp/.cpp`, `AgentContext.hpp` | Owns the agent command queues, JSON dispatch and one-shot replies; `AgentContext` borrows the app state and MyApp-owned callbacks, including the `AnimationEditorApi*` bridge. Routes `animation.*` Graph Editor commands (pure CPU project commands directly on transport thread; `animation.render.start` on render thread; status/cancel via thread-safe snapshot) and `vehicle.scenario` (Vehicle Lab capture control forwarded to `AgentContext::applyVehicleScenario`). Drained from `update`/`updateBoot` and `postSubmit`. See [docs/specs/agent-api.md](../docs/specs/agent-api.md) and [docs/specs/animation-graph-editor.md](../docs/specs/animation-graph-editor.md). |
| `RaymarchBuildResult.hpp`, `RaymarchSamplesResult.hpp`, `PendingRaymarchSamples.hpp` | Header-only POD results of the two-stage raymarch-table / vegetation-sampling pipeline extracted from `MyApp`. |
| `FoliageLayerRange.hpp` | Header-only per-layer rendered-card count for the `FoliageRenderer` draw ranges, extracted from `MyApp`. |
| `AgentJsonHelpers.hpp/.cpp` | Stateless JSON/vector/quaternion readers and result builders shared by the agent command and render handlers. |
| `BrushSdfFactory.hpp/.cpp` | Primitive SDF creation (delegates to the single dispatch in `sdf/composition`), SVG cache, effect application and conservative brush bounds. |
| `BrushUndoHistory.hpp/.cpp` | Per-layer compressed base snapshots and ordered brush events; owns the data used by CPU undo/replay. |
| `BrushMaterialSync.hpp/.cpp` | Pushes the brush's secondary-SDF fields into the authored material table and re-uploads only the changed material. |
| `BrushPreviewController.hpp/.cpp` | Streams the selected brush (including revision-cached compiled composites) into the preview renderer's per-frame buffers. |
| `SceneMaterialOverrides.hpp/.cpp` | Applies the `VULKAN_PATTERN_*` / `VULKAN_BLEND_TEST*` A/B overrides to the material table. |
| `ProceduralTextureLabGpu.hpp/.cpp` | Owns the Procedural SDF Texture Studio fixed-size host-coherent GPU table (binding 46, 215776 B): revision-gated packing via `src/geometry/procedural/lab/LabGpuPack`, diffed uploads of changed header+biome/336-byte entry records/113 definition graphs (first publish)/1760-byte entry graphs, timings and upload counters for the lab profile bar. |
| `VegetationSampler.hpp/.cpp` | Pure CPU grass sampling over the raymarch table; owns the immutable bucket types and the scoped/full placement algorithm. Skips both biome tree roots (`isTreeLayer`) and desert plant roots (`isPlantLayer`) so plant capsules never seed grass. Candidate samples are accepted by the deterministic world-space `vegetation::clumpAt()` field (`src/world/vegetation/VegetationClump.hpp`), producing natural clumps/clearings while preserving scoped/full rebuild equality. Optional Phase 10 `const EcosystemField*` multiplies ground-cover density by the ecosystem placement multiplier, applies ecosystem spatial/clump gating, world-space seed and SDF density weights; `PendingRaymarchSamples` shares the active scene field with background sampling. |

## Notes

- The raymarch/sampling result records and `FoliageLayerRange` are PODs: they
  stay header-only, with no `.cpp` invented just to match the pattern.
- `MyApp` owns the `AnimationEditorApi` bridge (`animationEditor_`, `src/server/AnimationEditorApi.hpp/.cpp`) and its existing-renderer callbacks (`loadProject`/`startRender`/diagnostics/cancel) plus `publishAnimationEditorRenderStatus()` called from `update()` and every offline frame.
- Vehicle Lab runtime hooks: `MyApp::syncVehicleLabRuntime()` configures the controller on scene entry, animates panels, and re-stamps the dedicated `Vehicle` layer on revision changes; `stampVehicleLabLayer()` sizes the octree root cube from the placed world bounds of every instance (including previews), updates the reserved automotive material slots 287..547 (table count raised to `kAutomotiveMaterialLimit`=548 in `setupTextures`, with automotive channel packing into the unchanged 320-byte `Material` record), and material-only edits update the material table without restamping or rebuilding the raymarch table. Vehicle Lab tabs request `setVehicleCompactFlatShader(true)` per frame (also per scene-view pane), selecting the compact automotive flat shading module; other tabs keep the standard modules. `VULKAN_VEHICLE_LAB_SCENARIO` applies the same scenario string at startup, and `MyApp::applyVehicleLabScenario()` additionally handles the `view=` camera preset and `widgetsection=` UI section commands. `AgentController` exposes `vehicle.scenario` over the agent WebSocket for the repeatable validation capture.
- `AgentController` never touches Vulkan or ImGui directly: transport threads
  park commands in its queues, `drainTasks()` runs before input in
  `update`/`updateBoot`, and brush edits are applied by `processBrushTasks()`
  from `postSubmit()` after the frame is presented. Each command wakes exactly
  one waiting transport thread; the JSON wire format is unchanged (see
  [docs/specs/agent-api.md](../docs/specs/agent-api.md)).
- Active tree parameter edits classify geometry, material/binding and light changes explicitly: geometry reloads the TestShape, material-only changes use a temporary explicit TestShape reload fallback (cache-free restamping is deferred), and light-only changes update the emitter without geometry rebuild.
- `BenchCameraController` holds the start pose while content is still building
  (`update(..., frozen)`), so A/B runs align on the ready period.
- Scene tab switching is click-driven: the tab strip queues
  `SwitchSceneTabCommand` only for a real mouse press and uses
  `ImGuiTabItemFlags_SetSelected` one-way to mirror `SceneManager::activeIndex_`
  into ImGui. Never translate `BeginTabItem` returning true into a switch
  request; the lagging ImGui selection would echo back during programmatic
  switches and ping-pong two tabs, discarding the active raymarch table and
  restoring the other tab's camera every frame. See
  [docs/specs/scene-windows.md](../../docs/specs/scene-windows.md).
- `DropletController::destroy()` drops only the simulation on a scene or tab
  change; `shutdown()` also releases the renderer. `MyApp::ensureDroplets()` is gated by `Settings::dropletsEnabled`, and Animation Studio effect tracks/presets enable it per sequence instead of the Main scene preset. See
  [docs/specs/water_droplets.md](../docs/specs/water_droplets.md).
- `BlenderExportController` is copy-disabled, joins in its destructor, and
  hands the finished `blender_export::Stats` to the UI exactly once; the file
  set is documented in [docs/specs/blender_export.md](../docs/specs/blender_export.md).
- `GpuProfiler` uses 32 timestamps and 3 frame slots; a zero
  `timestampPeriod` leaves the pools uncreated and profiling disabled.
- Interval boundaries use `vkCmdWriteTimestamp2` with
  `VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT` when core synchronization2 is
  available, so a start mark waits for prior work instead of absorbing the
  previous frame's queue tail. Devices without it fall back to the legacy
  top/bottom-of-pipe calls. Slots 4/5 (solid shading) and 6/7 (water shading)
  are split attribution intervals recorded around `drawSolidShading()` and
  `drawWaterShading()`; slots 14/15 (legacy raster water) are retired, never
  written and never read. Live slots are 0-1 (octree traversal), 2-3
  (combined octree shading), 4-5 (solid shading), 6-7 (water shading), 8-9
  (sky), 10-11 (solid), 12-13 (vegetation), 16-17 (post), 18-19 (ImGui),
  20-21 (video), 22-23 (SDF), 24-25 (cull), 26-27 (brush preview), 28-29
  (leaf cards) and 30-31 (tree impostors). Cards and impostors are recorded
  inside solid, so `gpuTotal()` adds cull, brush and video but not
  cards/impostors.
- The `[gpu]` line reports `total sky solid veg post imgui octreeT octreeS
  sdf cull brush video cards impostors fps`. It is a slow-frame signal: only
  frames above 40 ms print. With `VULKAN_BENCH_REPORT=1` it keeps the fixed
  every-32nd-readback cadence used by the benchmark logs; ordinary runs are
  limited to one line per second (T12).
- `MyApp` owns the shared `WorldGenerationCache` passed into Open World `LoadOptions`; `applyOpenWorldTerrain()` clears cancellation and queues coordinated generation, `syncOpenWorldTerrainWidget()` forwards surface-formation/manifest/progress state and the cancel callback, and `saveActiveSceneDocument()` writes the active Open World `terrainConfiguration` (including `worldGenesis`/`surfaceFormation`) back into saved `.vkscene` recipes.
- With `VULKAN_BENCH_REPORT=1` the shutdown line keeps the mean keys
  `[Bench] frames=... gpu=... post=... sky=... cpu_update=... cpu_record=...
  cull=... brush=... video=... cards=... impostors=... traversal=... solid=...
  veg=...` and appends `gpu_median`, `gpu_p95`, `cpu_update_median`,
  `cpu_update_p95`, `cpu_record_median`, `cpu_record_p95` (linear-interpolation
  percentiles over the same ready frames as the means) plus the T6
  `cpu_record_cull`, `cpu_record_ubo`, `cpu_record_desc` and
  `cpu_record_barrier` means, then appends the split-shading attribution
  `shade_solid` and `shade_water` means. The frame count is tied to the
  update-side ready counter, so `VULKAN_BENCH_EXIT_AFTER=N` reports `frames=N`
  (T9).
- With `VULKAN_TILE_LOCAL_PRIMARY_BENCH=1` (Task M7 opt-in) the shutdown
  output also prints one `[M7 Bench] frames=... tile_local=... stats=...
  traversal_mean/median/p95/min/max/stddev/iqr=... gpu_... solid_shade...
  water_shade...` line over the same ready-frame samples; the env only adds
  summary samples and never changes rendering. The production default
  `[Bench]` fields are unchanged.
- **Sky-probe cache signature (19 December 2026):** `MyApp::preRenderPass()`
  replaced the hand-maintained sky/cloud/atmosphere field list with an FNV-1a
  hash of the actual `SkyUniform` bytes (zeroing `invScreenSize` and
  `auroraFrame`) plus camera position, light direction/elevation/colour and
  debug mode. The equirect sky probe is re-rendered when that exact signature
  changes or while an IFS aurora layer is active, so static-camera/static-clock
  runs with volumetric clouds enabled now keep the cached 2048x1024 probe.
- **Renderer primary-view hook (19 December 2026):** `MyApp::preRenderPass()`
  calls `OctreeRaymarchRenderer::setPrimaryView()` every frame with the view
  projection, camera position, displacement/tessellation state, displacement
  bound and dynamic snow active/height bound (mirroring `Snow.glsl`), feeding
  the renderer's per-revision CPU primary frustum mask and O(1) sky-clear
  predicate. `VULKAN_RAYMARCH_OPT` and `VULKAN_SHADE_DEPTH_REJECT` control the
  new exact traversal/shading switches (see
  [`src/render/passes/octree/README.md`](../render/passes/octree/README.md)).
- `SingleInstanceLock` is acquired by `main()` before `MyApp` is constructed
  and is held until the process exits. `flock` is released by the kernel even
  on a crash, so the lock file is never deleted (a waiter may still hold the
  old inode; unlinking it would let a new process bypass the waiter). It is a
  per-user lock at a fixed `/tmp` path, shared by every build, checkout and
  copied folder regardless of the working directory or `XDG_RUNTIME_DIR`, and
  the descriptor is `O_CLOEXEC` so spawned helpers (Blender, sound scripts)
  cannot keep it alive.
  If the lock file cannot be created the app logs a warning and starts anyway.
- **Compressed SDF GPU table host path.** `MyApp::refreshCompressedTable(frameIndex)`
  runs after `upload()` each ready frame. It maps the active scene's live
  compressed layer documents (keyed by `Layer::Id`) to the current raymarch
  root order and packs one combined table through
  `SdfCompressedSceneGpuPacker::pack()`. It packs a new word buffer and
  increments the compressed table version only when a change key changes:
  raymarch table version, `compressedDocumentRevision()`,
  `sdfCompressionRevision()`, remote flag and the raymarch root layer ids; then
  it calls `OctreeRaymarchRenderer::uploadCompressed()` every ready frame,
  which reuses the matching revision when unchanged. Logs
  `[raymarch] compressed GPU table revision ...`. `clearCompressedTable()`
  clears the host state and uploads empty words to every frame slot on scene
  reset/tab switch.
  Headless hook: `VULKAN_SDF_COMPRESSION=<algorithm name|1>` (with
  `VULKAN_SDF_COMPRESSION=0`/unset disabled) compresses every non-global layer
  once after content is ready, stores the aggregate stats, publishes the
  documents via `Scene::setCompressedLayerDocuments()` and enables the config;
  `1` keeps the default config algorithm (Hybrid). Optional
  `VULKAN_SDF_COMPRESSION_DEBUG=<view name|index>` selects the debug view
  (unknown names warn and keep the current view) and
  `VULKAN_SDF_COMPRESSION_LOD=<level>` forces explicit LOD when `level >= 0`
  (sets `explicitLod`, clears `automaticLod` and stores `explicitLodLevel`).

## Human character walk and anatomy validation autotests

- **Walking demo (`human_walk` / `human_walk_in_place`):** `VULKAN_ANIMATION_AUTOTEST=human_walk` (aliases `human-walk`, `human_character_walk`, `human-walk-in-place` for in-place) requests `human-character`, builds the 4 s / 30 FPS / 120-frame multilayer-anatomy project from `HumanWalkAnimation::buildProject()` (150 tracks: all 86 gait-articulated skeleton bones, gait-sampled/derived muscle activations, toe curl/arch, hand tendon/thumb channels, subtle fat envelope modulation, breathing/heartbeat, camera/environment, default branding banner overlay), saves `assets/animations/human_walk_4s.vkanim` (or `human_walk_in_place_4s.vkanim` with `VULKAN_HUMAN_WALK_WRITE_IN_PLACE=1` / the in-place mode; `VULKAN_ANIMATION_PROJECT_OUTPUT` redirects the project directory) and renders `human_walk_4s_banner.mp4` / `human_walk_in_place_4s_banner.mp4` under `VULKAN_ANIMATION_OUTPUT` without replacing the legacy clean MP4s. `VULKAN_ANIMATION_WIDTH/HEIGHT/PREVIEW_FRAME` apply.
- **Procedural locomotion validation (`human_locomotion_validation`):** `VULKAN_ANIMATION_AUTOTEST=human_locomotion_validation` (aliases `human-locomotion-validation`, `human_locomotion`) requests the `human-locomotion-validation` scene (`assets/scenes/human-locomotion-validation.vkscene`: same human character configuration + flat, 6° incline, 6° decline and 0.12 m step lanes), builds `HumanLocomotionValidationProject::buildProject()` with 18 deterministic 30 FPS sequences covering walk three-quarter/side/front/rear views, running, walk/run/walk, stop, turn, sit/squat/kneel, single-leg balance, perturbation recovery, gesture/object reach and incline/decline/step terrain, saves `human_locomotion_validation.vkanim` and renders either all sequences (`startRenderAllSequences(false)` → one output folder per sequence slug) or a single sequence via `VULKAN_HUMAN_LOCOMOTION_SEQUENCE=<key|index>`; `VULKAN_HUMAN_LOCOMOTION_SCENE=1` selects the scene at setup, `VULKAN_ANIMATION_WIDTH/HEIGHT/PREVIEW_FRAME` apply, and the project tracks bake the 120 Hz fixed-step runtime poses/interpolation into `Character.*`, camera and environment tracks.
- **Compact character flat module for human validation:** human/anatomy startup controls (`VULKAN_ANIMATION_AUTOTEST=human_anatomy_validation`, `VULKAN_HUMAN_ANATOMY_VIEW`, `VULKAN_HUMAN_ANATOMY_VIEWS`, `VULKAN_HUMAN_ANATOMY_SWEEP`, `VULKAN_HUMAN_CHARACTER_SCENE`) request `setCharacterCompactFlatShader(true)` before SceneRenderer async init, and human-character tabs/scene panes request it per frame; `syncHumanCharacterValidationState()` keeps it enabled for human scenes. The renderer builds `OctreeRaymarchShadeFlatCharacter.frag.spv` (full dynamic character field + skin sidecar + hair block/BVH retained; non-character dynamic bodies and the heavy static material graph compiled out into a compact Lambert/sky background) so Maximum runs cold-compile without the RADV ACO SIGSEGV of the full flat module. `VULKAN_OCTREE_COMPACT_CHARACTER_SHADE=0` opts out.
- **Dedicated validation scene (`human_anatomy_validation`):** `VULKAN_ANIMATION_AUTOTEST=human_anatomy_validation` (aliases `human-anatomy-validation`, `human_anatomy`) requests the registered `human-anatomy-validation` scene (`assets/scenes/human-anatomy-validation.vkscene`: neutral studio key/fill/rim/bounce lights, clean cloud-disabled neutral-grey sky, explicit average-adult `character.anatomy` profile, calibrated 1.75 m close-up targets, `anatomyValidation` metadata with all 288 catalogue views (Original 17 preserved in order, facial/skin/nail/muscle close-ups, 34 skeletal/dental/brain views, 7 integration views, 21 Task 05 vertebral, 15 Task 06 thoracic, 15 Task 07 pelvic, 15 Task 04 shoulder, 15 Task 08 upper-limb, 15 Task 09 lower-limb and 29 Task 02 craniofacial views + 35 Task 03 deep-validation views), default `three-quarter`, relaxed neutral pose and complete visualization mode). It builds `HumanAnatomyValidationProject::buildProject()` as a clean PNG `ImageSequence` (no branding overlay) with constant per-frame camera tracks: all 288 catalogue views render as `frame_000000.png`..`frame_000252.png` (legacy front..closeup-leg-left plus closeup-eye-front/three-quarter/eyelid-margin/eyelash/blink, closeup-nails-hand-left/nail-thumb/nail-finger/nail-side/nail-cuticle/nails-toes, closeup-skin-forehead/nose/cheek/eyelid/finger/hand-forearm, closeup-muscle-shoulder/thigh, the 18 appended eye/canthus/lash/nail/hand-dorsal/foot-dorsal views 14 dedicated musculature full-body/regional views and the 19 facial views), writes `human_anatomy_validation.vkanim` + `manifest.json` under `VULKAN_ANIMATION_OUTPUT`, and exits. Set `VULKAN_HUMAN_ANATOMY_VIEW=<key>` for a one-frame view; `VULKAN_ANIMATION_PREVIEW_FRAME=<n>` selects a single frame (view index `n` when rendering all views, `0` for a single-view project) and `VULKAN_ANIMATION_WIDTH/HEIGHT` override resolution. `VULKAN_HUMAN_ANATOMY_SWEEP=1` (or `=facial` to select only the 36 `facial_*` frames) builds a 185-frame batched validation sweep project in one process, applying profile edits per frame through `commitAnatomyEdit` while `HumanAnatomyValidationProject::buildProject` uses a per-frame view sequence: the original 49 frames first (skin low/high parameter pairs, nose pores, blink sequence, lash density, toe curl, normals mode, tissue modes, muscle modes, poses and key-light directions), then 14 new skin-detail low/high pairs (`pore_frequency`, `pore_intensity`, `micro_normal`, `fine_detail`, `macro_colour`, `follicle`, `freckle` at `closeup-skin-cheek`), then 7 skin inspection frames (`skin_albedo`, `skin_pores`, `skin_normals_material`, `skin_roughness`, `skin_pigmentation`, `skin_sss` at `closeup-skin-cheek`; `skin_regions` at `front`), then 2 appended lighting frames: `keydir_grazing_cheek` at `closeup-skin-cheek` (key dir `0.95,-0.12,-0.02`) and `keydir_backlight_eyelid` at `closeup-skin-eyelid` (key dir `0.10,-0.25,0.92`), then 16 eye/nail states: `eye_squint`, `eye_wide_open`, fold/margin/tearline low/high pairs at `closeup-eye-upper-lid` / `closeup-eye-lower-lid`, four gaze directions (`eye_gaze_left/right/up/down`) at `closeup-eye-front`, three eye expression poses at `closeup-eye-front`, and `nail_grazing_left` at `closeup-nail-finger-left`; then 14 dedicated musculature frames in `muscles` mode (full anterior/posterior/side, chest, abdomen, shoulder girdle, upper arm, forearm, gluteal, quadriceps, hamstrings, calf, Achilles; back view in `superficial-muscles` mode) and five articulated muscle poses (`arms-raised`, `elbow-flexion`, `squatting`, `forward-bending`, `head-rotation`), then 36 facial anatomy frames (all 18 `FacialExpression` presets at `head-front`, asymmetric left/right smile/brow/blink actions, three combined action frames, structural asymmetry positive/negative, jaw-open/lip-round/nostril-flare action frames and six facial key-light directions), then 42 appended `biomech_*` movement frames (shoulder/elbow/forearm/wrist/hand, hip/knee/ankle/toe, torso bend/extension/lateral/rotation, relaxed standing/arms extended/deep squat/lunge/kneeling/sitting/one-leg balance, shoulder/elbow/wrist/hip/knee/ankle/neck joint close-ups, expression during head turn and four walk/two run gait phases); key-light overrides are restored to the scene baseline on sweep frames without a key direction. `VULKAN_HUMAN_ANATOMY_SWEEP=biomech_` selects only the 42 movement frames; `VULKAN_HUMAN_ANATOMY_BIOMECH_OFF=1` applies a zeroed biomechanics profile for deterministic before/after ablation.
- **Interactive validation hooks:** `VULKAN_HUMAN_ANATOMY_SCENE=1` (or `VULKAN_HUMAN_ANATOMY_VALIDATION_SCENE=1`) selects the validation scene at startup; `VULKAN_HUMAN_ANATOMY_VIEW=<key>` overrides the live camera with a catalogue view (position/target/FOV), `VULKAN_HUMAN_ANATOMY_POSE=<pose-key>` applies a `PosePresetCatalogue` preset (all 36 keys including the 14 original presets plus relaxed-standing, arms-extended, deep-squat, lunge, kneeling, one-leg-balance, backward-extension, lateral-bending, torso-rotation, combined-bend-rotation, shoulder-abduction/rotation, forearm-pronation/supination, wrist-flexion/extension, pinch, hip-abduction/extension, ankle-dorsiflexion/plantarflexion and head-combined), and `VULKAN_HUMAN_ANATOMY_MODE=<mode-key>` selects a visualization mode (complete, skeleton, muscles, tendons, fascia, fat, skin, facial, hand, foot, ..., plus the appended `skin-albedo`, `skin-pores`, `skin-normals`, `skin-roughness`, `skin-pigmentation`, `skin-sss`, `skin-regions`, `skin-eumelanin`, `skin-pheomelanin`, `skin-blood` and `skin-carotenoid` inspection modes and the Task 11 muscular modes `intermediate-muscles`, `muscle-origins-insertions`, `muscle-fibers`, `muscle-left-right` and `muscle-contraction`, Task 12 connective modes `ligaments`, `aponeuroses`, `deep-fascia`, `superficial-fascia`, `connective-tissue`, `connective-attachments`, `connective-left-right` and `connective-isolation`; `VULKAN_HUMAN_ANATOMY_ISOLATE=<structure-id>` selects the isolated structure id for `connective-isolation`; Task 13 integumentary modes `superficial-adipose`, `deep-adipose`, `dermis-layers`, `epidermis-layers`, `skin-appendages`, `adipose-only`, `skin-only` and `skin-cross-section`; and Task 14 cardiopulmonary modes `cardiopulmonary`, `heart-only`, `heart-external`, `heart-chambers`, `heart-valves`, `heart-layers`, `heart-conduction`, `coronary-arteries`, `coronary-veins`, `coronary-circulation`, `pulmonary-circulation`, `systemic-arteries`, `systemic-veins`, `lungs-only`, `lung-lobes`, `bronchial-tree`, `alveoli`, `pleura-pericardium`, `cardiopulmonary-cross-section` and `circulation`, plus Task 15 digestive modes `digestive`, `digestive-oral-cavity`, `digestive-tongue`, `digestive-teeth`, `digestive-salivary-glands`, `digestive-pharynx-esophagus`, `digestive-stomach`, `digestive-small-intestine`, `digestive-large-intestine`, `digestive-liver`, `digestive-biliary`, `digestive-pancreas`, `digestive-peritoneum-mesentery`, `digestive-tract-only`, `digestive-accessory-organs`, `digestive-internal-lumens`, `digestive-process` and `digestive-cross-section`, Task 05 vertebral inspection modes `vertebral-column`, `vertebral-cervical`, `vertebral-thoracic`, `vertebral-lumbar`, `vertebral-sacrum-coccyx`, `vertebral-discs`, `vertebral-foramina`, `vertebral-canal`, `facet-joints`, `spinal-ligaments`, `vertebral-cross-section` and `vertebral-context`; capture-only `VULKAN_HUMAN_ANATOMY_VERTEBRA_ISOLATE=<bone-key|display-name>` isolates one vertebral bone group in vertebral modes; and Task 06 thoracic modes `thoracic-cage`, `ribs`, `true-ribs`, `false-ribs`, `floating-ribs`, `costal-cartilages`, `sternum`, `thoracic-articulations`, `thoracic-ligaments`, `thoracic-cross-section` and `thoracic-context`, with capture-only `VULKAN_HUMAN_ANATOMY_THORAX_ISOLATE=<rib5|rib5.left|left|right|bone-key|display-name>` and `VULKAN_HUMAN_ANATOMY_THORACIC_SIDE=left|right` isolation, Task 07 pelvic modes `pelvic-girdle`, `left-hip-bone`, `right-hip-bone`, `ilium`, `ischium`, `pubis`, `acetabula`, `obturator-foramina`, `sacroiliac-joints`, `pubic-symphysis`, `pelvic-ligaments`, `pelvic-floor`, `pelvic-inlet`, `pelvic-outlet` and `pelvic-cross-section` with capture-only `VULKAN_HUMAN_ANATOMY_PELVIS_ISOLATE=<left|right|ilium|ischium|pubis|ilium.left|bone-key|display-name>` and `VULKAN_HUMAN_ANATOMY_PELVIC_SIDE=left|right` isolation, Task 08 upper-limb modes `upper-limbs-complete`, `left-upper-limb`, `right-upper-limb`, `humeri`, `radius-ulna`, `elbow-joints`, `radioulnar-joints`, `carpals`, `wrist-joints`, `metacarpals`, `phalanges`, `thumb`, `finger-joints`, `forearm-flexors`, `forearm-extensors`, `intrinsic-hand-muscles`, `hand-tendons-retinacula`, `carpal-tunnel`, `upper-limb-ligaments-fascia`, `upper-limb-landmarks`, `upper-limb-articulation` and `upper-limb-lod-comparison` with capture-only `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_ISOLATE=<left|right|humerus|radius|ulna|forearm|carpals|wrist|metacarpals|phalanges|elbow|thumb|index|middle|ring|little|bone-key|display-name>`, `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_SIDE=left|right`, `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_DIGIT=<thumb|index|middle|ring|little|1..5>`, `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_ELBOW_CROSS_SECTION=1`, `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_WRIST_CROSS_SECTION=1`, `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_CARPAL_TUNNEL=1`, `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_MOTION=<comma-separated elbow-flexion|elbow-extension|pronation|supination|wrist-flexion|wrist-extension|radial-deviation|ulnar-deviation|finger-flexion|finger-extension|finger-abduction|finger-adduction|thumb-opposition|thumb-reposition|grasp|combined>` and `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_DETAIL=<0.25|0.5|1.0>`, plus `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_ELBOW_CROSS_SECTION=1` sagittal elbow cutaway, `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_WRIST_CROSS_SECTION=1` wrist cutaway and `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_CARPAL_TUNNEL=1` carpal-tunnel inspection; Task 09 lower-limb modes `lower-limbs-complete`, `left-lower-limb`, `right-lower-limb`, `femora`, `patellae-knees`, `tibiae-fibulae`, `ankle-joints`, `tarsal-bones`, `metatarsals`, `phalanges-toes`, `hip-joints`, `knee-joints`, `ankle-articulation`, `foot-arches`, `foot-plantar`, `foot-dorsal`, `lower-limb-ligaments-fascia`, `lower-limb-muscle-attachments`, `lower-limb-tendons`, `lower-limb-lod-comparison` and `lower-limb-cross-section` with capture-only `VULKAN_HUMAN_ANATOMY_LOWER_LIMB_ISOLATE=<left|right|femur|patella|tibia|fibula|tarsals|metatarsals|phalanges|foot|hip|knee|ankle|hallux|toe2|toe3|toe4|toe5|bone-key|display-name>`, `VULKAN_HUMAN_ANATOMY_LOWER_LIMB_SIDE=left|right`, `VULKAN_HUMAN_ANATOMY_LOWER_LIMB_DIGIT=<hallux|toe2|toe3|toe4|toe5|1..5>`, `VULKAN_HUMAN_ANATOMY_LOWER_LIMB_HIP_CROSS_SECTION=1`, `VULKAN_HUMAN_ANATOMY_LOWER_LIMB_KNEE_CROSS_SECTION=1`, `VULKAN_HUMAN_ANATOMY_LOWER_LIMB_ANKLE_CROSS_SECTION=1`, `VULKAN_HUMAN_ANATOMY_LOWER_LIMB_FOOT_CROSS_SECTION=1`, `VULKAN_HUMAN_ANATOMY_LOWER_LIMB_MOTION=<comma-separated hip-flexion|hip-extension|hip-abduction|hip-adduction|hip-rotation|knee-flexion|knee-extension|tibial-rotation|ankle-dorsiflexion|ankle-plantarflexion|foot-inversion|foot-eversion|foot-abduction|foot-adduction|toe-flexion|toe-extension|hallux-flexion|standing|walking|squat|sit|toe-off|heel-contact|foot-placement|single-leg|combined>` and `VULKAN_HUMAN_ANATOMY_LOWER_LIMB_DETAIL=<0.25|0.5|1.0>`; Task 04 shoulder modes `shoulder-girdle-complete`, `left-shoulder-girdle`, `right-shoulder-girdle`, `clavicles`, `scapulae`, `scapular-anterior`, `scapular-posterior`, `scapular-spine`, `acromion`, `coracoid`, `glenoid`, `sternoclavicular-joints`, `acromioclavicular-joints`, `glenohumeral-joints`, `coracoclavicular-ligaments`, `glenohumeral-ligaments`, `rotator-cuff`, `scapulothoracic`, `shoulder-landmarks` and `shoulder-lod-comparison` with capture-only `VULKAN_HUMAN_ANATOMY_SHOULDER_ISOLATE=<left|right|clavicle|scapula|acromion|coracoid|glenoid|spine|clavicle.left|bone-key|display-name>`, `VULKAN_HUMAN_ANATOMY_SHOULDER_SIDE=left|right`, `VULKAN_HUMAN_ANATOMY_SHOULDER_CROSS_SECTION=1` (sagittal scapulothoracic cutaway) and `VULKAN_HUMAN_ANATOMY_SHOULDER_MOTION=elevation|depression|protraction|retraction|scapular-rotation|flexion|extension|abduction|adduction|internal-rotation|external-rotation|combined`, capture-only `VULKAN_HUMAN_ANATOMY_DETAIL=<0.25..1.0>` LOD override, and `VULKAN_HUMAN_ANATOMY_SHOULDER_MOTION` posing through `CharacterShoulderGirdleArticulation`, and Cartesian `VULKAN_HUMAN_ANATOMY_RESPIRATORY_PHASE` respiratory phase inspection). `VULKAN_HUMAN_ANATOMY_DIGESTIVE_PHASE=<turns>`, `VULKAN_HUMAN_ANATOMY_DIGESTIVE_LOD=<0.25..1>`, `VULKAN_HUMAN_ANATOMY_DIGESTIVE_SPEED=<0.05..4>`, `VULKAN_HUMAN_ANATOMY_DIGESTIVE_DISTENSION=<0.5..1.5>`, `VULKAN_HUMAN_ANATOMY_DIGESTIVE_STAGE=<names>` and `VULKAN_HUMAN_ANATOMY_DIGESTIVE_ISOLATE=<structure-id>` set digestive process/detail/isolation controls. `VULKAN_HUMAN_ANATOMY_BODY_TYPE=<key>` (e.g. `very-lean`, `average`, `obese`) applies a deterministic `BodyTypePreset` before capture. `VULKAN_HUMAN_ANATOMY_CARDIAC_PHASE=<turns>` and `VULKAN_HUMAN_ANATOMY_RESPIRATORY_PHASE=<turns>` set deterministic cardiac/respiratory cycle phases; `VULKAN_HUMAN_ANATOMY_ALVEOLAR_LOD=<0.25..1>`, `VULKAN_HUMAN_ANATOMY_FLOW_SPEED=<0.05..4>` and `VULKAN_HUMAN_ANATOMY_CARDIO_ISOLATE=<structure-id>` set alveolar detail, flow speed and isolated cardiopulmonary structure selection. Validation-capture overrides for skin/eyelash parameters (`VULKAN_HUMAN_ANATOMY_MELANIN/ROUGHNESS/PORE/SSS/OILINESS/WRINKLE/PORE_FREQUENCY/PORE_INTENSITY/MICRO_NORMAL/FINE_DETAIL/MACRO_COLOUR/FOLLICLE/FRECKLE`, Task 04 `VULKAN_HUMAN_ANATOMY_USE_PIGMENT_MODEL` and `EUMELANIN/PHEOMELANIN/OXY_HAEMOGLOBIN/DEOXY_HAEMOGLOBIN/CAROTENOID`, `UPPER_LASH/LOWER_LASH`, `BLINK_LEFT/BLINK_RIGHT`, `SQUINT`, `TOE_CURL`) commit through the Studio dirty-region/rebuild path so the GPU sidecar updates (`MELANIN` alone selects the legacy palette path); `VULKAN_HUMAN_ANATOMY_INDIVIDUAL=<neutral|ansur2-male|ansur2-female>:<seed>` generates a deterministic Task 03 individual before manual pigmentation overrides; `VULKAN_HUMAN_ANATOMY_KEY_DIR=x,y,z` overrides the primary directional key light for illumination-direction skin evidence. Task 02 craniofacial capture-only isolation `VULKAN_HUMAN_ANATOMY_SKULL_ISOLATE=<vault|face|mandible|hyoid|ossicles|basicranium|bone-key|display-name>` (optional `left`/`right`) filters skull primitives. Scene-authored `anatomyValidation.defaultView`/`pose`/`visualizationMode` defaults apply once on scene configuration; selecting a validation camera in the Human Character Studio widget also moves the live camera. `VULKAN_GENERATE_SCENE=human-anatomy-validation` accepts headless generation. See `docs/specs/human-anatomy-validation.md` for exact render commands.

## Weather climate profiles and simulation notes

- `MyApp` owns a `WeatherDocumentLibrary` (`weatherDocumentLibrary_`) loaded lazily by `ensureWeatherLibrary()` from `VULKAN_WEATHER_LIBRARY` or the staged/source `assets/weather` directories. On first content/tab activation, `applyDocumentWeatherProfile(tab, preserveLook)` resolves the active `.vkscene` `weatherProfile` reference (default `../weather/mediterranean.vkweather` / `mediterranean`; disabled references detach the profile), applies the scene `weatherSimulation` configuration (default 24-minute day, speed 1, seed 12345), preserves authored/legacy live look data during migration, and logs `[Weather] climate profile '<id>' attached to scene '<type>' dayDuration=<min>min simulationSpeed=<speed>`.
- The active scene's `WeatherSystem` advances the deterministic `WeatherSimulation` each frame unless paused/auto-advance is off; scene switches preserve each tab's profile/reference, date/time, day duration, speed, seed, pause state and weather/aurora event progress. `WeatherWidget` receives the library via `setWeatherLibrary()` and the active system/lights via `setActiveScene()`, adds the **Climate & Simulation** page and climate-aware Overview/Aurora readouts, and exports the current look under a new `.vkweather` ID/path without overwriting built-ins.
- Headless climate overrides: `VULKAN_WEATHER_LIBRARY` (library directory), `VULKAN_WEATHER_PROFILE` (installed profile ID override), `VULKAN_DAY_DURATION_MINUTES` (clamped 1..1440; default 24), `VULKAN_SIM_SPEED`, `VULKAN_SIM_DATE=YYYY-MM-DD`, `VULKAN_SIM_TIME=HH:MM` and `VULKAN_SIM_PAUSED` (0/1). They are re-applied after scene loads/tab switches by `applyPersistentEnvOverrides()`.
- Visible precipitation/lightning is emitted by the existing post-process pass: `MyApp` passes the active climate snapshot's rain/snow intensities and lightning flash into `PostProcessRenderer::render()` (96 B push constant including volumetric active/debug flags and the Phase 9 terrain fog-map view at post binding 44), and the fragment shader draws the Phase 9 depth-layered GPU-procedural overlay at step 8.5; no CPU particle spawner or extra GPU buffer is created. Lightning also modulates live sun/sky values in `WeatherSystem`. When no `.vkweather` profile supplies snow intensity, the legacy **Snow** preset drives the GPU snowfall overlay from `snow.amount` (`clamp(amount*0.85, 0.85, 1.6)`), with a cold snow-ground fallback (`0.35..1.6`) when snow is enabled, amount > 0.05 and `temperatureC <= 0`.
- **Phase 9 atmosphere overrides:** `MyApp::applyAtmosphereEnvOverrides()` extends the atmosphere pass with `VULKAN_ATMOSPHERE_MODEL=physical|artistic` (also `gradient`), `VULKAN_ATMOSPHERE_QUALITY=low|medium|high|ultra`, `VULKAN_ABSORPTION=<0..4>`, `VULKAN_MULTI_SCATTER=<0..2>`, `VULKAN_SKY_EXPOSURE=<x>`, `VULKAN_SUN_ATTENUATION=<0..1>`, `VULKAN_AMBIENT_SKY=<0..1>` and `VULKAN_LOCAL_FOG_DENSITY`/`VULKAN_LOCAL_FOG_HEIGHT`/`VULKAN_LOCAL_FOG_RANGE`; values are clamped and re-asserted after scene loads/tab switches like the existing atmosphere overrides. The `[MyApp] atmosphere:` log line reports `model`, `absorption`, `multiScatter`, `skyExposure`, `localFog` and `quality` in addition to the legacy fields.
- **Open World climate/fog bridge:** `syncActiveClimate()` maps `ClimateWeatherModifiers::visibilityScale` into the live `PrecipitationSettings::visibilityScale` (clamped 0.05..1), re-asserts the climate-selected weather preset/precipitation when it drifts (for example after a `.vkweather` profile attachment or manual preset edit), and builds the 64×64 `AtmosphereFogMap` from the applied `ClimateField` and hands it to `SkyRenderer::setAtmosphereFogMap()`; leaving Open World clears the map. `SceneDocumentScene` now forwards `environmentField`/`vegetationDensityField`/`linearFeatureNetwork`/`hydrologyField`/`climateField`/`erosionField` from its active component, so document-loaded and procedurally generated Open World scenes feed the same widget and fog-map paths. `syncOpenWorldTerrainWidget()` also wires the live Phase 9 atmosphere/cloud/sky/weather/wind/light/debug blocks and camera-altitude callbacks into `OpenWorldTerrainWidget::setAtmosphereWeatherLive()`.
- **Volumetric sunlight:** `MyApp::applyVolumetricEnvOverrides()` parses `VULKAN_VOLUMETRIC*` and is re-asserted after scene/profile loads; `preRenderPass()` recreates scaled volumetric targets under an idle guard on resolution change and calls `VolumetricSunlightRenderer::prepareFrame()` after the scene UBO is final; the async solid-shade command buffer records `recordPass()` after solid colour/depth become shader-readable and before `tlSolid` signals; `drawSceneComposite()` passes its output view, active flag and debug flag to `PostProcessRenderer::render()` (binding 22, 96 B push block). `VULKAN_SUN_DRIFT=<deg/s>` optionally rotates the primary sun for moving-sun validation.
- **Cinematic / brick-text updates:** the `brick-text-cinematic` scene document now stores 90 `sceneConfiguration.leafCanopies` entries (no crown-sphere objects), disables `weatherProfile`, and its `brick_text` autotest emits smooth Linear explicit sun/cloud/fog/sky/wind/water environment tracks (no `environment.weatherPreset` cycle) with the default transparent VP9-alpha WebM branding-banner overlay; the `procedural-biome-text` scene uses non-displacing natural rock brush indices 74/47/48/74. Both cinematic scenes still temporarily override the legacy bladed `billboardScale` (0.9 m brick / 0.7 m biome).
- **Matrix Digital Rain Sphere:** `MyApp::syncCinematicSceneRuntime()` configures `MatrixSphereRuntime` from `sceneConfiguration.matrixSphere` and updates it from absolute scene time; `AnimationStudioController::syncMatrixSphereRuntime()` merges `matrixSphere.*` track values overlaying `AnimationSequence::matrixSphere`. `preRenderPass()` lazily initializes `MatrixSphereRenderer` and calls `prepareFrame()` (UBO + stream SSBO updated only on rain revision change); the async solid-shade task records `recordPrepass()` (six alpha-tested glyph shadow faces + sphere-only source mask) before the solid scope and `drawScene()` (analytic back shell/background, GPU-instanced glyph rain, translucent front shell) inside it; `drawSceneComposite()` passes `MatrixLensFlareUniform` and the source-mask view to `PostProcessRenderer::render()` (post bindings 42/43). `VULKAN_ANIMATION_AUTOTEST=matrix_sphere` builds the 4 s 30 FPS project **Matrix Digital Rain Sphere** with editable property tracks, saves `assets/animations/matrix_sphere.vkanim` and renders 120 frames at 1280×720 Maximum quality. Validation-only autotest toggles: `VULKAN_MATRIX_DISABLE_SHADOWS`, `VULKAN_MATRIX_DISABLE_FLARE`, `VULKAN_MATRIX_DISABLE_GLYPHS`.

## Football stadium autotest and environment notes

- `VULKAN_ANIMATION_AUTOTEST=football_stadium` (alias `football-stadium`) requests the registered `football-stadium` scene through `SceneManager`, waits for content, raymarch-table and procedural-shading pipeline readiness, builds the single 8 s / 30 FPS / 240-frame **Spring Stadium Flyby** project (1920x1080 H.264 MP4, audio disabled, `Custom` quality with all overrides at `-1`, spring environment/wind/cloud tracks ending at 8 s and Catmull-Rom camera/target/FOV/roll, plus the default 480 px transparent WebM branding-banner overlay; authored sky/atmosphere/clouds remain). The camera enters the +Z main entrance (x=0, y≈3.2) from z=112→85, glides through the tunnel (z 85→40, staying inside the x±2.7, y 0.2..6.2 opening) into the bowl to pitch centre (0, 2.2, 0) by 3.0 s, holds near-stationary for 3.0–6.0 s while `camera.target` orbits a full 360° in nine 45° keys (20 m radius, y=4.0, starting facing -Z into the field), then climbs/backs out through the open central roof (above the ~23.5 m roof once past z=43.5) to an aerial view at (0, 68, 122) by 8.0 s with the target settled on the stadium centre (0, 2, 0). It copies the built-in document recipe/configuration/materials/environment/seeds/dependencies/dynamic-layer declarations into `sceneRecipe` and aligns the deterministic simulation weather block with the same Spring/Partly Cloudy/Afternoon snow-free selection so weather tracks cannot re-enable residual snow after the recipe reset, sets `scene.path` to `assets/scenes/football-stadium.vkscene` with `sceneConfiguration.sourceScene` metadata, saves the project to `assets/animations/football_stadium_spring_flyby.vkanim` by default (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides the project directory) while render output stays under `VULKAN_ANIMATION_OUTPUT`, starts the existing offline renderer, prints `[AnimationStudioTest] complete ...` and exits through `requestClose()`.
- Tracked `.vkanim` projects live under `assets/animations/` (staged to `bin/assets/animations/`); all cinematic/autotest modes save there by default and render their MP4s/manifests under `output/animations/`. Every project's `scene.path` and `sceneRecipe.sceneConfiguration.sourceScene` point at `assets/scenes/<scene>.vkscene`; `AnimationProject`/`AnimationStudioController` resolve and load that document when the project is opened.
- `VULKAN_ANIMATION_PREVIEW_FRAME=<n>` works for this mode and writes one PNG frame; `VULKAN_ANIMATION_WIDTH/HEIGHT` override resolution.
- `VULKAN_ANIMATION_AUTOTEST=main|main_forest|main_grass_forest|main-forest` requests the Main scene and waits for content, raymarch samples, SDF grass/leaf scenes and global trees; it gathers tree roots/crown centers and SDF grass patch centers, chooses a hero cork/pine tree with eye-level 18–30 m orbit candidates scoring grass foreground/flowers/neighbours, and builds **Main Grass and Forest** (1280x720, 30 FPS, 4 s, 120 frames, default branding-banner overlay, Catmull-Rom orbit/target + FOV/roll, constant `environment.timeOfDay=4`, atmosphere distance haze, cloud coverage/densityScale/exposure/timeScale and wind amplitude tracks), saves `assets/animations/main_grass_forest_4s.vkanim` and renders `main_grass_forest_4s_banner.mp4`. `VULKAN_ANIMATION_PREVIEW_FRAME` works in this mode too.
- **SDF-repetition vegetation host path:** `MyApp::syncSdfVegetationScene()` runs every update after `refreshTreeFoliageAssets()` and rebuilds/caches `sdfGrassScene_` (from published raymarch biome buckets; readiness requires `raymarchSamplesPublished_` and no pending/future sample job) and `sdfLeafScene_` (tree layers + document `leafCanopies`) only when their input/settings signatures change, then merges them into `SdfRenderer::setVegetationScene()`. `sdfLeavesActive_` hides the instanced leaf-card draw when SDF leaf clusters are active. Grass visibility is `grassMode == Sdf && sdfVegetation.enabled`; leaves are `sdfVegetation.enabled && sdfVegetation.sdfLeaves`. Bladed placement in `generateVegetationFromRaymarchTable()` runs only for `GrassMode::Bladed`. Scene reset/tab switch clears both cached scenes and the renderer vegetation scene; the Lab saves/restores `grassMode` + `sdfVegetation` and forces both off; deterministic clean-test overrides (`VULKAN_DISPLACEMENT_TEST`, `VULKAN_VISIBILITY_TEST`, `VULKAN_PATTERN_TEST`, `VULKAN_BLEND_TEST`, `VULKAN_TEST_SCENE_CLEAN`) disable grass and SDF vegetation. Headless selection: `VULKAN_GRASS_MODE=sdf|bladed|none` (`VULKAN_GRASS=1` keeps the legacy `Bladed` path; `VULKAN_NO_VEG` disables grass and `sdfVegetation.enabled`).
- **Semantic tree material activation:** `MyApp` owns the scene generation token (`treeMaterialGeneration_`). It installs `BiomeTreeCache::setMaterialActivationCallback` once the procedural generator is ready, bumps the token and calls `beginActivationGeneration()` in `prepareLoadOptions()`, drains `activatePendingBrushes()` from `update()` and `preRenderPass()` on the main/render thread through `drainTreeMaterialActivation()`, logs checked activation failures once per generation, and calls `endActivationGeneration()` before generator shutdown. Failed drains keep requests pending for retry and leave `treeMaterialActivationReady()` false; `update()` then skips raymarch-table publication/upload and `preRenderPass()` clears active scene procedural brushes until activation is ready, so ungenerated tree materials are never sampled. Workers only enqueue plain raw brush IDs; no Vulkan/generator slot state is touched off the owning thread. `TreeWidget` export callbacks forward successful in-process `.vktree`/`.vkfoliage` writes to `biomeTreeCache_->invalidateAuthoredLibrarySnapshot()`, so the next authored model lookup reloads even if file size/mtime metadata did not change.
- `MyApp::applyAuthoredSceneEnvironment()` applies a tab document's `initialEnvironment` via `SceneInitialEnvironmentApplicator` on first content completion/tab switch (including dust/volumetric-sunlight blocks) and captures the result in that tab's `SceneEnvironment`. The post composite reads `initialEnvironment.cinematicToneMapping` per active document and enables opt-in ACES filmic exposure/tone mapping only there; both wall destruction scenes author it. `syncRealBrickDestruction()` drives the individual-brick masonry simulation and uploads via `setDynamicSdfMasonrySimulation()`.
- **Top-bar FPS:** the right-aligned main-menu status line shows `<fps> FPS | <ms> ms` to the left of the controller context readouts (`Keyboard CAM: ... | Gamepad ... | Wiimote ...`), updated from `profiler_.times().fps`.
- **MP4 stats JSON:** every completed MP4 encode writes `<video basename>.json` next to the video with render/encode times, mean frame ms/fps, process RSS and GPU memory budgets, total octree nodes/memory, and per-layer octree/impostor/foliage stats (`SceneStatistics`).
- **Model-program scenes:** `SceneDocumentScene` routes `modelPrograms: true` scenes (Football Stadium) to `SceneProgramScene`, which loads each referenced `sceneConfiguration.models` `.vkmodel`, resets the shared root once, executes embedded programs sequentially, merges impostor bindings and stamps flat models. `MyApp::prepareLoadOptions()`/policy application inspect the model programs too.
- **Data-driven `graphicsPolicy`:** for any document with `sceneConfiguration.program`, `MyApp` parses the program after the headless graphics preset and applies recognized `graphicsPolicy` keys: `droplets`, `windParticles`, `windRaymarch`, `vegetation`, `grassMode` (`"sdf"`/`"bladed"`/`"none"`), `displacement` and `tessellation`. `vegetation=true` selects `GrassMode::Sdf` with `vegetationEnabled=false`; `vegetation=false` selects `None` and disables `sdfVegetation`. Explicit headless env overrides win: `VULKAN_DROPLETS`/`VULKAN_NO_DROPLETS`, `VULKAN_WIND_RAYMARCH`, `VULKAN_DISPLACEMENT`, `VULKAN_TESSELLATION` (`0|1`, also honored by `applyGraphicsPreset()`), `VULKAN_GRASS_MODE`/`VULKAN_GRASS`/`VULKAN_NO_VEG`. For Football Stadium the policy disables droplets, wind particles, wind-raymarch debug, generic grass/vegetation (`vegetationEnabled=false`, `grassMode=None`, `sdfVegetation.enabled=false`), true displacement and legacy tessellation (the legacy tessellation disable fixed the Maximum concrete 32 m height-map displacement sky-hole artifact), while Maximum shadows/reflections/refractions/GI/clouds and live procedural material shading (`trace=flat shade=procedural`) stay on. `MyApp::prepareLoadOptions()` also warms every program document's `proceduralMaterialBases()` in the procedural material cache before the content build; `VULKAN_SCENE_LOADED_MATERIALS` (read by `SceneProgramScene`) forces all program materials to loaded bases for A/B diagnosis. `MyApp` scopes `setStadiumCompactShader(true)` to Football Stadium so RADV Mesa 25.2.8 uses the compact live-stadium procedural module (`OctreeRaymarchShadeStadium.frag.spv`) instead of the crashing full 1.85 MB module; other drivers/scenes keep the full module. `VULKAN_DISABLE_PROCEDURAL_SHADING=1` keeps the flat/baked-procedural shading module for drivers that cannot compile the very large live procedural shade module (RADV 25.2/Rembrandt); `applyGraphicsPreset()` re-asserts the process-level `VULKAN_SERVE`/`VULKAN_SERVE_PORT` gates after loading a Maximum/Minimal profile so headless agent-server captures work with `VULKAN_GRAPHICS_QUALITY=maximum`.
- `AnimationStudioController::applyRenderSettingsOverrides()` always clears `windRaymarchEnabled` for offline renders, preserving the caller's remaining Maximum gates (`Custom` + `-1`).
- `AnimationAppSceneHost::hostReset()` applies the recipe weather first, then explicit environment blocks including the cloud `raymarchSteps`/`lightSteps` fields, and preserves/prepares the dynamic layer id/name mapping for recipe rebuilds.
- `OfflineFrameCapture::pollCompleted()` invalidates the staging allocation with `vmaInvalidateAllocation()` before CPU readback so non-coherent VMA memory is safely read.

Thunderstorm/surface-water integration: `MyApp` prepares the `app::SurfaceWaterController` on the main thread in `preRenderPass` (window/region/params/SkyUniform tail), records its compute passes in the solid command buffer before shading, polls `WeatherSystem::popThunderEvent()` for delayed thunder one-shots and resets/steps the simulation deterministically in offline rendering. Loading/transition frames that skip prepare call `SurfaceWaterController::cancelPending()`, so a stale prepared frame (including its previous frame-slot timestamp context) is never recorded during scene switches (Task H validation-clean fix).
- **Human-environment interaction validation (`human_environment_interaction_validation`):** `VULKAN_ANIMATION_AUTOTEST=human_environment_interaction_validation` (aliases `human-environment-interaction-validation`, `human_environment_interaction`, `human_interaction`) requests `human-environment-interaction-validation` (`assets/scenes/human-environment-interaction-validation.vkscene`), builds/saves `HumanEnvironmentInteractionValidationProject` (12 demonstrations × four front/side/rear/three-quarter views = 48 sequences: pick small object, precision pinch, power grasp, one/two-hand carry, hand transfer, push/pull, place on table, chair sit/stand, wall lean, kneel/recover, uneven-ground carry; baked 30 FPS `Character.*`, 132-bone, 24-muscle, camera/environment and dynamic object transform tracks plus `Character.Interaction.Enabled` false playback metadata), renders all sequences or one via `VULKAN_HUMAN_INTERACTION_SEQUENCE=<key|index>`, supports `VULKAN_HUMAN_INTERACTION_STILLS=1` single representative frame per sequence, `VULKAN_ANIMATION_WIDTH/HEIGHT/PREVIEW_FRAME`; `VULKAN_HUMAN_INTERACTION_SCENE=1` selects the scene at setup, `VULKAN_GENERATE_SCENE=human-environment-interaction-validation` is accepted, and `VULKAN_HUMAN_INTERACTION_*` intent overrides (`ENABLE`, `TARGET`, `ACTION`, `GRASP`, `LEFT_HAND`, `RIGHT_HAND`, `TWO_HANDED`, `CONTACT`, `GRASP_ACTIVE`, `ENVIRONMENT`, `ENV_OBJECT`, `STRENGTH`, `MASS_SCALE`, `REACH_TARGET=x,y,z`) drive the live Studio runtime.
- **Human social interaction validation (`human_social_interaction_validation`):** `VULKAN_ANIMATION_AUTOTEST=human_social_interaction_validation` (aliases `human-social-interaction-validation`, `human_social_interaction`, `human-social-interaction`, `human_social`, `human-social`) requests `human-social-interaction-validation` (`assets/scenes/human-social-interaction-validation.vkscene`), builds/saves `HumanSocialInteractionValidationProject` (12 demonstrations × four front/side/rear/three-quarter views = 48 sequences: noticing, approach and eye contact, wave greeting, coordinated handshake, conversation, explaining, listening, four-person group conversation, joining, leaving, pointing at an object and supportive physical greeting; baked 30 FPS primary `Character.*` and additional `Character.Social.Participant.<n>.*` tracks for root/pelvis, all 236 non-root bones, 47 facial actions, gaze/blink/jaw, social metadata, camera/environment, with `Character.Social.Enabled=false` baked playback metadata), renders all sequences or one via `VULKAN_HUMAN_SOCIAL_SEQUENCE=<key|index>`, supports `VULKAN_HUMAN_SOCIAL_STILLS=1` single representative frame per sequence and `VULKAN_ANIMATION_WIDTH/HEIGHT/PREVIEW_FRAME`; `VULKAN_HUMAN_SOCIAL_SCENE=1` / `VULKAN_HUMAN_SOCIAL_INTERACTION_SCENE=1` selects the scene at setup and `VULKAN_GENERATE_SCENE=human-social-interaction-validation` is accepted. The Human Character Studio widget adds a 22nd Social Interaction section with multi-character runtime/authoring controls and optional debug visualization.
- **Human voice and speech validation (`human_voice_speech_validation`):**
  `VULKAN_ANIMATION_AUTOTEST=human_voice_speech_validation` (aliases
  `human-voice-speech-validation`, `human_voice_speech`,
  `human-voice-speech`, `human_voice`, `human-voice`) requests
  `human-voice-speech-validation`
  (`assets/scenes/human-voice-speech-validation.vkscene`), builds/saves
  `HumanVoiceSpeechValidationProject` (12 demonstrations × four close-up/medium
  views = 48 sequences: short sentence, vowels, bilabial/labiodental
  consonants, longer pauses, speaking with gesture, emotional delivery,
  listener reaction, two-character conversation, multiple speakers including
  Portuguese, laughing return, speaking while moving and recorded playback)
  with speech clips/timing/audio assets and baked facial/speech tracks; renders
  all sequences or one via `VULKAN_HUMAN_VOICE_SEQUENCE=<key|index>`, supports
  `VULKAN_HUMAN_VOICE_STILLS=1`, `VULKAN_HUMAN_VOICE_AUDIO=1` (MP4 with
  synchronized speech audio for a selected sequence),
  `VULKAN_HUMAN_VOICE_SCENE=1`/`VULKAN_HUMAN_SPEECH_SCENE=1` and
  `VULKAN_GENERATE_SCENE=human-voice-speech-validation`. The Human Character
  Studio widget adds a 23rd Voice & Speech section; Animation Studio adds a
  Speech & Dialogue section.

Phase 12: `MyApp::syncOpenWorldTerrainWidget()` also forwards the active
builder's `geologicalEvolution()` to `OpenWorldTerrainWidget::setGeologicalEvolution()`
(and clears it on non-Open World scenes) and Task 29 runtime diagnostics via
`setGeologicalHistoryDiagnostics()`; applied `.vkscene` saves include
`terrainConfiguration.geologicalTime`.

Task 27-29 runtime closure: `MyApp` owns one app-wide
`MemoryBudgetController`, publishes it to `VulkanApp`/`VulkanResourceManager`,
passes it through `LoadOptions::memoryBudgetController` to
`World`/`LocalScene`/every layer octree, `GlobalTrees`, `BiomeTreeCache`, the
Open World `GeologicalTimeMachine` and the chunk-residency hook, and publishes
its CPU/GPU accounting, pressure, admission/eviction, region/cache and octree
pool rows in `StatsWidget` (`VULKAN_MEMORY_WIDGET=1` auto-shows the panel;
constrained budgets use `VULKAN_MEMORY_*`). `VULKAN_GEOLOGY_VALIDATION_VIEW`
builds `GeologicalHistoryDiagnostics` (Task 29 timeline API) and opens the
compact geology validation overlay in `OpenWorldTerrainWidget`
(`VULKAN_GEOLOGY_SNAPSHOT_INDEX`/`VULKAN_GEOLOGY_DEBUG_CHANNEL`/
`VULKAN_GEOLOGY_DEBUG_RES`). Runtime evidence/captures:
`scripts/capture_memory_geology_validation.py` and
`docs/memory_geology_runtime_validation_closure.tex`; bounded CPU stress/perf:
`scripts/test_memory_geology_runtime_stress.sh`.

Phase 13: `MyApp::syncOpenWorldTerrainWidget()` also forwards the active Open
World builder's `hydrologicalEvolution()` result to
`OpenWorldTerrainWidget::setHydrologicalEvolution()` (and clears it for other
scenes); Stage E/legacy dynamic evolution fields remain CPU preprocessing and
do not add per-frame GPU work or resources.

Phase 14: `MyApp` forwards the active Open World builder's
`ecologicalWorld()` to `OpenWorldTerrainWidget::setEcologicalWorld()` (cleared
on other scenes) and carries `SceneContentBuilder::ecologicalRenderSnapshot()`
through `PendingRaymarchSamples` into `buildVegetationSamples` for the
background grass/SDF placement job. No per-frame ecological simulation or GPU
allocation is added.


Phase 15: `MyApp` forwards the active Open World builder's `wildlifeWorld()`
to `OpenWorldTerrainWidget::setWildlifeWorld()` (cleared for other scenes),
steps the persistent wildlife world from a bounded runtime accumulator
(`deltaTime * simulationSpeed * runtimeTimeScale`, max 2 steps/frame), rebuilds
an immutable snapshot when `stateRevision()` changes, and calls
`WildlifeRenderer::build()` into a reusable shared `DynamicSdfBodyGpu` vector.
The existing dynamic-SDF override selects wildlife bodies only when no brick
text/human character override is active; no new GPU pass/allocation is added.

**Diagnostic-only anatomy baseline capture (`wildlife-anatomy-baseline`):**
`assets/scenes/wildlife-anatomy-baseline.vkscene` authors neutral studio
lights/sky and a ground slab plus `sceneConfiguration.wildlifeBaseline`.
`MyApp::updateWildlifeRuntime()` detects that configuration and delegates to
`WildlifeBaselineRuntime`, which feeds an explicit immutable
`WildlifeRenderSnapshot` through the unmodified `WildlifeRenderer` into the
shared dynamic-SDF override for either one catalogue species or the complete
13-species overview (`overview_true_scale`, `overview_normalized` display-only
layout). Env overrides: `VULKAN_WILDLIFE_BASELINE_LAYOUT`, `_SPECIES`,
`_BEHAVIOR`, `_SCALE`, `_SPEED`, `_PHASE`, `_ALTITUDE`, `_RENDER_QUALITY`,
`_NEAR_LOD`, `_FAR_LOD`, `_MAX_BODIES`. This path is never used by
Open World/World Genesis wildlife and changes no simulation, population or
renderer geometry. Captures are produced by
`scripts/capture_wildlife_anatomy_baseline.py`; evidence and the Task 01 audit
live in `docs/reports/wildlife_anatomy_biomechanics_baseline_audit.tex` and
`docs/reports/wildlife_anatomy_biomechanics_baseline_assets/`.


## Phase 16 insect ecology runtime

`MyApp` owns `InsectRenderer`, insect runtime snapshot/revision/accumulator
state, and combined animal dynamic-SDF bodies. `updateInsectEcologyRuntime()`
steps the active Open World's persistent insect/soil/fungal world with a
bounded accumulator, republishes immutable snapshots on revision change and
builds insect bodies; wildlife and insect bodies are combined under the shared
2048-record dynamic-SDF override. `syncOpenWorldTerrainWidget()` publishes the
active builder's `insectEcologyWorld()`. See
`docs/specs/insect-ecology-pollination-soil-networks.md`.

Phase 5: `RendererChunkQuiescenceGate` (`controllers/RendererChunkQuiescenceGate.*`) is a CPU-only production gate/listener owned by `MyApp`. `MyApp::bindChunkResidency`/`unbindChunkResidency`/`pumpChunkResidency` connect it to an explicitly enabled active `LocalScene`; raymarch results carry content epoch + scene identity and stale results are discarded/retried; page-out/page-in invalidate pointer caches, mapping/water/compressed state and schedule full rebuilds. `VULKAN_RESIDENCY_TEST=1` is the explicit headless Maximum-quality runtime probe; default builds remain non-paging.


## Progressive residency integration (Phase 6B Task E)

`controllers/progressive/` contains the CPU-only coordinator bridge between
Task C hierarchical scheduling, Task D progressive representation transitions
and Phase 5B chunk residency (`ChunkResidencyManager`, lifecycle events, reader
leases, `RendererChunkQuiescenceGate` via `MyApp::bindChunkResidency`/`pumpChunkResidency`).
It adds no default paging/runtime behavior and no GPU publication; see
[`controllers/progressive/README.md`](controllers/progressive/README.md).


## Task F progressive GPU streaming integration

`MyApp::pumpProgressiveGpuStreaming(frameIndex)` runs in the frame update flow
only when the renderer's opt-in `VULKAN_PROGRESSIVE_GPU_STREAMING=1` is active.
It consumes the Task E coordinator's current immutable progressive
representation/source identity and invokes
`OctreeRaymarchRenderer::uploadProgressive` only when version/source changed;
after publication it pumps frame-safe slot rebinding while skipping ordinary
full-table uploads so progressive frames are not overwritten. With no Task E
coordinator, the explicit diagnostic env
`VULKAN_PROGRESSIVE_GPU_STREAMING_TEST=1` captures an initial layer base via
Task D `ProgressiveOctreeCapture::captureInitialNodeSet` to exercise the
production upload path. Default behavior is unchanged (opt-in off) and source
invalidation/fresh recovery remain owned by Tasks D/E. Task G/H's headless
validation driver extends `VULKAN_PROGRESSIVE_GPU_STREAMING_TEST=1` to run real
Task D direct-child captures through Task E/F publication
(`VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_STAGE=initial|first|intermediate|further|converged`,
optional `..._MAX_STEPS`, `..._PUBLISH_CHUNK` for bounded groups per published
revision, `..._INVALIDATE`/`..._INVALIDATE_CYCLES` for repeated source-epoch/
fresh-base recovery). Task H batches the captured direct-child expansions through
`ProgressiveNodeSet::expandParentChildrenBatch`/`applyRefinementBatch` so
multi-root water convergence uses one immutable candidate per published boundary
instead of per-parent O(N^2) copies. The driver gates a production `GpuProfiler`
timestamp benchmark (`..._BENCH_FRAMES`, `..._BENCH_WARMUP`) after the requested
stage and frame-slot warmup, and `VULKAN_TASK_H_FRAME_TRACE=1` records per-frame
`[Task H Frame]` production timestamps for stress runs. The driver and benchmark
are opt-in diagnostics only; default full-table behavior and real Task E
coordinator consumption are unchanged.
- **Civilization labs runtime:** `MyApp` owns `CivilizationLabController` and the four Scene-category lab widgets (`ArchitectureLabWidget`, `ReligiousLabWidget`, `GardenLabWidget`, `AgricultureLabWidget`). `syncCivilizationLabRuntime()` configures the active lab recipe from its `.vkscene` configuration, auto-shows only the matching widget, and exposes deterministic diagnostics; `applyCivilizationLabRecipe()` writes the edited recipe to a copied `SceneDocument` and calls `SceneManager::requestReplaceDocument()` to rebuild live in the same tab with the camera preserved; `applyCivilizationLabView()` frames selected/all/exterior/interior views. Menus: `File > New Scene Tab / Generate Scene > Civilization Labs`; headless selection aliases and `VULKAN_CIVILIZATION_LAB_AUTOTEST_SEED`/`_COMPARE`/`VULKAN_CIVILIZATION_LAB_VIEW` hooks support regression captures. Runtime captures and validation are documented in `docs/civilization_labs_runtime_validation_closure.tex`.

## Lunar terrain scene

`VULKAN_MOON_SCENE=1` (or `VULKAN_MOON_SURFACE_SCENE=1`) selects the built-in
`moon-terrain` scene (`assets/scenes/moon-terrain.vkscene`). `VULKAN_MOON_VIEW`
selects the initial framing tier (`far`, `regional`, `local`, `surface`); an
explicit `VULKAN_CAMERA` still overrides it. The scene uses the existing octree
raymarcher, SDF shadows and material/lighting path; `scripts/capture_moon_octree.sh`
captures Maximum-quality evidence under `logs/moon-persistent-octree/`.

The `earth-global` scene (`assets/scenes/earth-global.vkscene`, selected by
`VULKAN_EARTH_SCENE=1`, framed by
`VULKAN_EARTH_VIEW=space|globe|orbit|limb|upper|entry|clouds|descent|regional|local|surface|ocean|coast`)
is prepared by `MyApp` through `SceneRenderer::earthGlobeRenderer`: the
persistent Earth body/global map from `EarthGlobalScene` is uploaded only on
map revision change, and the full-screen pass combines the global globe
radial-graph surface, a spherical Earth atmosphere (Rayleigh/Mie/ozone/haze,
curvature, optical depth/transmittance, single + multiple scattering),
three planet-fixed spherical procedural cloud layers and a coherent
star/Moon background. It is drawn inside the existing solid color+depth scope
after local octree shading with a far depth sentinel, keeping zero terrain
chunks at space/global distances while closer local refined chunks stay on
top near the surface. The frame state is built from the live
WeatherSystem-authored `AtmosphereSettings`/`CloudSettings` plus
`EarthAtmosphereOverrides` (Animation Lab/headless parameters:
`VULKAN_EARTH_DENSITY`, `VULKAN_EARTH_VISIBILITY_KM`,
`VULKAN_EARTH_CLOUD_COVERAGE`, `VULKAN_EARTH_CLOUD_ALTITUDE`,
`VULKAN_EARTH_CLOUD_DENSITY`, `VULKAN_EARTH_WEATHER=clear|thin|dense|storm|rain|haze|sunrise-sunset|night`).
`VULKAN_EARTH_ZERO_TERRAIN=1` is an explicit capture/isolation hook that
suppresses Earth octree refinement to prove atmosphere/cloud independence from
terrain chunk residency. Camera-relative double precision is split into
hi/lo floats for the GPU; no astronomical coordinate reaches the GPU as
float32. `VULKAN_EARTH_SCENE=1` and `VULKAN_EARTH_VIEW` are also accepted
scene/UI selection hooks.
