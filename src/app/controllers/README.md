# `src/app/controllers/`

Application-level controllers and CPU helpers composed by `MyApp`.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `AgentContext.hpp` | Borrowed state for the agent controller plus callbacks (including `surfaceEffectStoreDocument` for V8 `scene.save` and `animationEditor` for the Animation Graph Editor transport bridge). MyApp owns every referenced object |
| `AgentController.cpp` | The engine is driven from tools (LLM agents, scripts) over the same web transport, including `animation.*` Graph Editor routing to `ctx_.animationEditor` (CPU project commands direct; render start queued; status/cancel thread-safe) and the animation video GET handler. |
| `AgentController.hpp` | Owns the agent command queues and the JSON command dispatch. Transport |
| `AnimationEngineSnapshot.cpp` | cpp source |
| `AnimationEngineSnapshot.hpp` | Consistent snapshot/restore of editable engine state including cloud/dust wind drift, camera pose/speeds, weather/lights/layers, SDF smoke/bullet effect config and procedural material profiles. |
| `AnimationStudioController.cpp` | cpp source |
| `BrickTextRuntime.cpp/.hpp` | Deterministic dynamic-SDF runtime for the "v0.5.1" brick-sign cinematic (default layout 64 cells / 128 bodies): authors 5x7 (2x7 period) block glyph cells, emits one mortar backing block per filled cell (rising bottom-to-top row by row) and one hand-jittered clay brick per cell (staggered drop/settle left-to-right within each row) as `kMortarBlock`/`kBrickBlock` 192-byte dynamic records; supports configurable cell/depth/joint/origin and placement timing, deterministic seek/update and visible counts/finish time. |
| `MatrixSphereRuntime.cpp/.hpp` | Deterministic Matrix Digital Rain Sphere runtime: configures logical settings from `sceneConfiguration.matrixSphere`, owns the CPU stream descriptor table/revision (rebuilt only when settings contentHash changes), updates absolute animation time with no per-glyph CPU state or wall-clock dependence. |
| `HumanCharacterStudioController.cpp/.hpp` | Human Character Studio application runtime: owns `CharacterGeometryLibrary` + `CharacterInstance` (with multilayer `CharacterAnatomyDeformer`), configures default/scene `CharacterDefinition` (expanded skeleton/regions/anatomy profile including `CharacterBiomechanicsProfile` and `CharacterMorphologyProfile`), edits profile copies with per-region dirty masks (`commitAnatomyEdit`), applies stable `Character.*` animation channels (bones via shared `CharacterPropertyChannels` mapping, structured facial expression/action/jaw/blink/gaze properties, hand gestures/thumb/tendons, foot toe/arch, posture, body/fat/proportions/morphology/biomechanics, muscle activations, breathing/heartbeat/sway), skips redundant body rebuilds when only scene time changes with no geometry-version change, filters the active visualization mode/layer/region primitives and builds one shared `CharacterSdfModel` grouped combined field, packs its GPU word buffer (`characterSdfWords()`, 112 B primitive / 64 B sweep-segment / 64 B BVH/domain records) and appends the compact 212-word v2 `CharacterSkinGpuSidecar` (effective global/regional skin parameters including thickness and the appended pore-frequency/pore-intensity/micro-normal/fine-detail/macro-colour/follicle/freckle controls, deformation wrinkle drivers from `SkinParameters::wrinkleField()`, 20 posed nail frames, and the compact skin inspection mode id passed from `characterVisualizationSkinInspectionMode(profile.visualizationMode)`; sidecar offset stored in `cutMax.z`), publishing a single 192 B `DynamicSdfBodyGpu` `kCharacterField` body record (2048-body capacity) through the existing dynamic SDF path without octree rebuilds; exposes pose/joint/expression/gesture presets, biomechanics controls (`resetBiomechanicsControls`, `clearMuscleActivationOverrides`, `setVisualizationLayers`, effective activation queries), self-intersection analysis/report, pose correction count, validation cameras, landmarks and joint axes, and measures combined-field word/BVH/query and biomechanics timing/rebuild diagnostics for the widget. Also owns the opt-in unified `CharacterInteractionRuntime` (120 Hz fixed step: locomotion + interaction controllers under one clock; configured from `editProfile_.interaction` and the scene interaction environment): `interactionRuntime()`, `interactionIntent()/setInteractionIntent()`, `interactionEnvironment()`, `interactionSample()`, `locomotionState()`, `setLocomotionEnabled/resetLocomotion/setLocomotionPaused/seekLocomotion/setLocomotionIntent/setLocomotionGround/applyLocomotionBalanceImpulse/clearLocomotionBalancePerturbation`; parses static scene objects + `sceneConfiguration.interaction.objects`, emits dynamic prop `DynamicSdfBodyGpu` records (`kBox`/`kSphere`/`kCapsule`/`kRoundedBox`) alongside the character combined-field body, applies `Character.Interaction.*` and `Character.Interaction.Object.<id>.Position/Rotation` tracks through `applyAnimationValues`/`currentPropertyValue`, advances deterministically from `update(sceneTimeSeconds)` deltas, applies interpolated `SkeletonPose` + grouped activation channels only when enabled, keeps per-frame updates lightweight, and publishes locomotion + interaction diagnostics into `CharacterDiagnostics`. |
| `StadiumHumanWalkProject.cpp/.hpp` | CPU-only 8 s stadium human-walk cinematic project builder: merged `football-stadium-human-walk` scene recipe (nine stadium model programs + embedded human character definition), 27-key Catmull-Rom camera entrance-tunnel/orbit-human/swoop-to-west-goal/roof-exit path, per-frame human-goal-stadium target keys, linear FOV/roll, 135 full-anatomy `Character.*` tracks via `HumanWalkAnimation::appendGaitTracks()`, spring daylight environment/simulation weather tracks, 480 px transparent WebM branding banner, 1280x720 H.264 `stadium_human_walk_8s_banner.mp4` Custom-quality render settings with -1 overrides, autotest aliases and human/root/target trajectory helpers. See `docs/specs/stadium-human-walk.md`. |
| `MadeiraCinematicProject.cpp/.hpp` | CPU-only Madeira river cinematic project builder: deterministic 8 s / 30 FPS / 240-frame Catmull-Rom camera path from a high Atlantic aerial view into the Ribeira da Janela valley, editable FOV/roll, tropical afternoon environment tracks (sun/sky/clouds/atmosphere/wind/water), scene-recipe copy from `madeira-river-cinematic.vkscene`, default 480 px transparent WebM branding-banner overlay, 1920x1080 H.264 MP4 `_banner.mp4` Custom-quality render settings with -1 overrides, simulation weather block, autotest mode-alias helper and scene-forest-readiness predicate. Also documented in `docs/specs/madeira-river-cinematic.md`. |
| `ProceduralBiomeTextRuntime.cpp/.hpp` | Time-evolving 8-biome Lab composition for the "procedural" word cinematic: initializes `ProceduralTextureLabState` with the natural catalogue biomes (Sand_007, Grass_001, Forest_Floor_004, Mud_001, Rock_Moss_001, Canyon_Rock_001, Rough_rock_001, Snow_001), deep saturated per-biome palettes (with graph `MaterialTint`/`EdgeWear` strengths trimmed so realism layers do not wash the palette), rotated Object mapping (`kLabObjectRotationDeg = (16, -12, 0)` why the flat letter front face slices diagonally through the 3D graph volume instead of one iso-surface), `mappingScale = kLabMappingScale (0.14)` with the scene's real-world `1.0` painter scale (inverse of the old 0.01/14 tuning), per-entry `scale = 0.30` (≈0.256 material q units/metre), `noiseScale = 0.0012`, `domainWarp = 0.05`, tight band softness (`0.02`), 8 active entries, shading-only zero SDF relief and flow-time packing (`flowTimeSeconds = t * 6`); `apply(time,state)` animates overlapping left-to-right biome bands (half-width ≈0.070 ±0.004 around the 8 centres, drift .015/.004), intensities/amounts and the shader flow phase on a smooth 4 s loop. |
| `SdfVegetationSceneBuilder.cpp/.hpp` | Vulkan-free CPU builder for the SDF-repetition vegetation scene uploaded via `SdfRenderer::setVegetationScene()`: `buildGrassScene()` groups biome `VegetationBucket` samples by `patchSize` grid, picks a 5-entry biome palette from the dominant source material indices, and emits one `SDF_PRIM_GRASS` instance per occupied patch (occupancy/density, height, flowers/small plants, lean gain, spatial containers, `maxPatches` deterministic sampling); `buildLeafScene()` emits one `SDF_PRIM_LEAF_CLUSTER` per `tree::FoliageCluster` of every `LayerFoliage` tree transform (aligned to cluster normal, shared definition/material per tree model, ~0.62 m constant world leaf cell, radius/height scaling) plus scene-authored `sceneConfiguration.leafCanopies` entries `{center, radii, shape: ellipsoid|cone, density, color}`; `buildScene()` merges grass+leaf scenes; `buildFootballPitchScene(document)` / `buildFootballPitchScene(config, surfaceY)` build the dedicated `SDF_PRIM_PITCH_GRASS` football pitch from `sceneConfiguration.pitchGrass` (dense mown 25-45 mm curved SDF blades in 12.5 cm cells, painted base slab with analytic football markings, mowing stripes, wear and LOD; one tight container). |
| `AnimationAppSceneHost.hpp/.cpp` | `AnimationSceneHost` adapter for `MyApp`: reconstructs/clears recipe layers and applies command log operations (scene/layer/object/material/stable-id brush snapshots, environment/weather/light/sky/clouds/wind/water/snow/fog, camera, render overrides, seeded simulation state) into the live engine and existing octree brush helper; never reads the selected UI brush at replay time. |
| `AnimationStudioController.hpp` | Owns the Animation Studio project/clock/registry, `AnimationCommandRuntime` + confirmed `AnimationAppSceneHost`, preview snapshot lock, deterministic seek/rebuild/validate/portable export and offline render/encode state machine (recipe/command/simulation reconstruction per render, crossfade shot pairs, EXR sequences, two-stage encode, per-sequence local-timeline MP4 rendering + batch queue, automatic crash-safe export resume/restart with manifest identity + per-frame file/checksum validation, MP4-only re-encode without re-rendering, batch resume skipping completed sequences, effect-track/preset ownership of smoke/bullet/particles and wall/masonry destruction, deterministic fixed-step/time sync + `destruction.*`/`masonry.*` overrides, diagnostics). |
| `AgentJsonHelpers.cpp` | cpp source |
| `AgentJsonHelpers.hpp` | hpp source |
| `BenchCameraController.cpp` | The path is defined at the nominal 60 fps benchmark cadence: one step |
| `BenchCameraController.hpp` | Deterministic benchmark camera paths (VULKAN_CAMERA_PATH). Kept out of |
| `BlenderExportController.cpp` | cpp source |
| `BlenderExportController.hpp` | Owns the background Blender export worker and its progress/status snapshot. |
| `BrushHistoryEvent.hpp` | One brush stamp recorded for undo/replay. Stored by value so the history is |
| `BrushMaterialSync.cpp` | cpp source |
| `BrushMaterialSync.hpp` | Pushes the brush's GPU-only secondary-SDF fields into the authored material |
| `BrushPreviewController.cpp` | No brush or `BrushEntry::renderEnabled == false`: zero-radius bounds disable both the preview and the solid PAINT/REMOVE intersection (the sweep state still advances); otherwise streams the selected brush transform/bounds/composite program into the preview renderer. |
| `BrushPreviewController.hpp` | Streams the selected brush (single primitive or compiled composite) into the |
| `BrushSdfFactory.cpp` | Parsed-SVG cache for the SVG brush (sdfType 10). Keyed by the path as typed |
| `BrushSdfFactory.hpp` | Vulkan-free helpers shared by the brush preview, the CPU apply path and the |
| `BrushUndoHistory.cpp` | cpp source |
| `BrushUndoHistory.hpp` | Owns the per-layer undo snapshots and event lists. The CPU brush composition |
| `CommandLine.cpp` | cpp source |
| `CommandLine.hpp` | Parsed process arguments. `main()` stays a thin wrapper: it applies these to |
| `DropletController.cpp` | Region: a vertical column around the spawn XZ wide enough for the spawn |
| `DropletController.hpp` | Owns the GPU droplet simulation/renderer and the per-scene collision region. |
| `SurfaceWaterController.hpp/.cpp` | App coordinator for the sparse surface-water/GPU-rain sim: toroidal camera tile-window maintenance (chunk/LOD independent), flattened `OctreeGpuNode` region rebuilds on window/terrain edits, per-frame `SurfaceWaterParams`/tile headers, SkyUniform tail values, octree set-2 buffer binding and deterministic-offline reset/step hooks. |
| `FoliageLayerRange.hpp` | Per-layer rendered-card count in the FoliageRenderer's ordered draw ranges, |
| `GpuProfiler.cpp` | Core vkCmdWriteTimestamp2 needs Vulkan 1.3; the engine enables the |
| `GpuProfiler` slots | 0/1 octree traversal, 2/3 combined octree shading, 4/5 solid shading, 6/7 water shading (split attribution; subsets of shading/solid), 8/9 sky, 10/11 solid, 12/13 vegetation, 14/15 retired raster water, 16/17 post, 18/19 ImGui, 20/21 video, 22/23 SDF, 24/25 cull, 26/27 brush preview, 28/29 leaf cards, 30/31 tree impostors. `[Bench]` appends `shade_solid` and `shade_water` means from slots 4/5 and 6/7. |
| `GpuProfiler.hpp` | GPU timestamp profiler: owns the per-frame query pools, the readback and the |
| `LayerBrushHistory.hpp` | Compressed base octree snapshot plus the ordered brush events that replay it. |
| `PendingRaymarchSamples.hpp` | An in-flight stage-2 sampling job: the table revision it samples, the |
| `ProceduralTextureLabGpu.cpp` | Keep hasUploaded_ false so the first upload publishes the header, |
| `ProceduralTextureLabGpu.hpp` | Owns the fixed-size host-coherent GPU composition table (set 0 binding 46) |
| `RaymarchBuildResult.hpp` | Stage-1 result of an asynchronous raymarch-table build: the built table plus |
| `RaymarchSamplesResult.hpp` | Stage-2 result: counts and the immutable bucket set produced from a published |
| `SceneMaterialOverrides.cpp` | cpp source |
| `SceneMaterialOverrides.hpp` | Applies the VULKAN_PATTERN_* / VULKAN_BLEND_TEST* A/B overrides to the |
| `SingleInstanceLock.cpp` | Per-user lock file in /tmp, so every build, checkout or copied folder of the |
| `SingleInstanceLock.hpp` | Cross-process guard that allows only one application instance at a time. |
| `VegetationSampler.cpp` | Same placement rule as grass::kDensity (area-weighted slots), scaled up by Phase 3/8 environmental and optional Phase 10 ecosystem or Phase 14 ecological-snapshot ground-cover placement multipliers/gates; world-space seed preserves scoped/full equality. |
| `VegetationSampler.hpp` | One immutable bucket payload, shared between the published snapshot and the background/scoped jobs; optional `const EcosystemField*` and `const EcologicalRenderSnapshot*` parameters. |

### Football stadium / offline environment notes
- **Football pitch SDF grass** — `assets/scenes/football-stadium.vkscene` authors `sceneConfiguration.pitchGrass` (real 105 x 68 m pitch, `surfaceY` 0.1 m matching `pitchTopY`, `baseLift` 0.006 m, blade lengths 25-45 mm, blade widths 3-5 mm, 48 blades per 0.125 m cell = 3072 blades/m², coverage 1, mowing stripe colours/width 5.25 m, green variation, 12 cm white line paint with wear, subtle wind and 25/90 m blade LOD). The main stadium model no longer contains raised white line SDF boxes/capsules/torus (only the real-size pitch box remains); all markings are analytic and flush in the SDF pitch base and blades. Dedicated CPU support lives in `src/geometry/sdf/types/SdfPitchGrass.{hpp,cpp}` / `SdfPitchGrassConfig.hpp`, shader support in `shaders/includes/sdf/SdfPitchGrass.glsl`, and the scene builder in `SdfVegetationSceneBuilder::buildFootballPitchScene()`.
- **Exact MyApp integration points for the pitch scene** (MyApp is owned by the main session; no MyApp edit is made here):
  1. Add cache members next to `sdfGrassScene_`/`sdfLeafScene_` in `MyApp.hpp`: `sdf_gpu::SdfScene sdfPitchScene_; bool sdfPitchSceneBuilt_ = false; uint64_t sdfPitchSceneSig_ = 0;` and clear them wherever a scene reset/tab switch clears the grass/leaf caches and calls `clearVegetationScene()` (also on `VULKAN_TEST_SCENE_CLEAN`/deterministic reset paths if pitch must be hidden there).
  2. In `MyApp::syncSdfVegetationScene()` (after resolving the active `SceneDocument*` the same way as `sdfLeafSceneSignature()`), parse `const SdfPitchGrassConfig pitchCfg = SdfPitchGrass::configFromConfiguration(document->sceneConfiguration);` and treat `pitchActive = document && pitchCfg.enabled`. Use `documentJsonHash(document->sceneConfiguration)` (or a hash over `pitch` + `pitchGrass`) as `sdfPitchSceneSig_`. Rebuild `sdfPitchScene_ = app::SdfVegetationSceneBuilder::buildFootballPitchScene(document);` when `pitchActive && (!sdfPitchSceneBuilt_ || sig != sdfPitchSceneSig_)`, set `changed = true`; when `!pitchActive` clear the cache and set `changed = true` if it was non-empty. This block must **not** be gated on `sdfGrassSceneReady()`, `settings.grassMode == Sdf`, or `settings.sdfVegetation.enabled`: the stadium has no biome raymarch samples/table, and `buildFootballPitchScene` needs neither. Its own `pitchGrass.enabled` flag is the gate.
  3. Merge the pitch scene into the uploaded vegetation scene: `const bool hasPitch = !sdfPitchScene_.containers().empty();` then merge `grass + leaves + pitch` in any order via `sdf_gpu::SdfScene::merge()` (all indices rebase), pass to `setVegetationScene(std::move(merged))`, include `pitchInstances` in the `[sdf-veg]` log and `sdfVegLastInstances_`. Since `SdfRenderer` already enables the march on any vegetation container (`vegetationMarching_`) and treats `SDF_PRIM_PITCH_GRASS` as opaque in every render mode, no SdfRenderer/MyApp render-mode change is needed.
  4. `assets/models/stadium/football-stadium.vkmodel` now sets `graphicsPolicy.vegetation = true` and `graphicsPolicy.grassMode = "sdf"`, so `MyApp::applySceneGraphicsPolicy()` enables SDF grass mode after the headless preset. Keep the pitch build independent of the biome grass readiness gate so `sdfGrassSceneReady()` returning false (no raymarch table) cannot block the first upload; if a `VULKAN_NO_VEG`/clean capture must also hide the pitch, additionally gate `pitchActive` on `sdfVegetation.enabled` (recommended default: pitch follows only `sceneConfiguration.pitchGrass.enabled`).
- **Pitch validation views (Maximum only, `VULKAN_GRAPHICS_QUALITY=maximum`)**:
  - Blade macro/line close-up: `position=[0.9, 0.28, 1.8]`, target `[0.0, 0.12, 2.9]`, FOV ~45° — shows individual curved 25-45 mm SDF blades rooted over the painted halfway line, white paint on blades and turf base, mowing stripe edge, subtle wind.
  - Painted markings test: `position=[31.0, 2.2, 12.0]`, target `[38.0, 0.11, 0.0]`, FOV ~50° — shows penalty arc, 16.5 m box front, 11 m penalty spot and penalty-area lines flush on the turf with wear grain.
  - Corner/centre circle check: `[7.0, 1.4, 5.0] -> [9.15, 0.11, 0.0]` and `[46.0, 1.6, 28.0] -> [52.5, 0.11, 34.0]`.
  - Wide field: `position=[0.0, 26.0, 56.0]`, target `[0.0, 0.1, 0.0]`, FOV ~55° — full 105 x 68 m pitch, stripes, all markings, bowl/roof unchanged; at this distance LOD evaluates the painted base (blades fade out from 25 m to 90 m).
  - Re-render both stadium sequences (`football_stadium_spring_flyby.vkanim`, `football_stadium_night_flyby.vkanim`) in Maximum mode and export to new `*_banner.mp4` files under `output/animations/` without replacing existing videos. Save captures/logs under `logs/stadium-pitch/`.
- Generic data-driven scene `graphicsPolicy` (`droplets`, `windParticles`, `windRaymarch`, `vegetation`, `grassMode`: `"sdf"|"bladed"|"none"`, `displacement`, `tessellation`) and the `VULKAN_TESSELLATION=0|1` override are applied by `MyApp` on scene activation after the headless preset; controllers only apply per-sequence render overrides. In graphicsPolicy, `vegetation=true` selects `GrassMode::Sdf` with `vegetationEnabled=false`, and `vegetation=false` selects `None` and disables `sdfVegetation`. `proceduralMaterialBases` warming and `VULKAN_SCENE_LOADED_MATERIALS` live in `MyApp::prepareLoadOptions()`/`SceneProgramScene`.
- **Resumable animation exports:** non-streaming exports write an atomic manifest identity marker at start, validate every finalized frame file (PNG/EXR structure + byte size + FNV-1a checksum) before marking it complete, and keep all committed frames on cancellation/failure. On export start the controller validates the previous manifest against animation/sequence/scene/settings/mode/resolution/frame-rate/quality/temporal/range identity, scans each frame in range for missing/corrupt files, reuses valid frames, resumes at the first missing frame, refuses mismatched manifests with an explanation, stages MP4-only re-encoding when the image sequence is complete but the MP4 is not, and skips already complete sequences in a resumed batch. `exportResumeInfo()` reports recoverability/progress/settings for both the combined export and the active sequence's standalone MP4 export; `startResumeExport()` continues preserving the output directory; `startRestartExport()` discards manifest-listed frames/manifest/video/temp files after caller confirmation and renders fresh. Skipped prefix frames still step deterministic pre-roll/command/simulation state so physics, particles, weather, wind/water and temporal/crossfade sampling match uninterrupted renders. See `docs/specs/animation-export-resume.md`.
- `AnimationStudioController::applyRenderSettingsOverrides()` disables `windRaymarchEnabled` for all offline renders and honors scene-authored cloud raymarch/light step settings when no explicit override is set. `overrideVegetation` selects `GrassMode::Sdf`/`None` with `vegetationEnabled=false`.
- Live animation track application in `AnimationStudioController::applyValues()`: `environment.timeOfDay`/`environment.season`/`environment.weatherPreset` now call the smooth `WeatherSystem` setters without `applyImmediately()` (the default transition clock blends the change; explicit environment tracks pin the shot fields deterministically); `environment.clouds.densityScale` is applied to `CloudSettings::densityScale`; `settings.vegetation` toggles between `None` and `Sdf` (current value is true unless `None`, and the legacy `vegetationEnabled` mirror stays bladed-only).
- Every completed MP4 encode calls `writeMp4ExportStats()` and writes `<video basename>.json` (`format: "vulkan-mp4-stats"`, version 1) with render/encode timing, mean frame ms/fps, process resident memory, GPU heap usage/budget, total octree nodes/memory and per-layer octree/impostor/foliage stats.
- Autotest/cinematic projects are saved under `assets/animations/` by default (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides), with `scene.path`/`sceneRecipe.sceneConfiguration.sourceScene` pointing at `assets/scenes/<scene>.vkscene`; MP4s/manifests remain under `VULKAN_ANIMATION_OUTPUT` (`output/animations`).
- `AnimationAppSceneHost::hostReset()` applies weather first and then explicit `initialEnvironment` blocks (including cloud `raymarchSteps`/`lightSteps`, dust and optional volumetric sunlight), and resolves dynamic layer ids given as numeric strings while adding by name idempotently. Every cinematic/autotest project, including the Football Stadium flyby, the Madeira river cinematic (`MadeiraCinematicProject`, `VULKAN_ANIMATION_AUTOTEST=madeira_river|madeira-river|madeira_cinematic|madeira-cinematic`) and the stadium human-walk cinematic (`StadiumHumanWalkProject`, `VULKAN_ANIMATION_AUTOTEST=stadium_human_walk|stadium-human-walk|stadium_walk|stadium-walk|football_stadium_human_walk|football-stadium-human-walk`), keeps the default single bottom-left 480 px tall transparent VP9-alpha WebM `branding-banner` overlay (authored sky/atmosphere/clouds remain) and exports new `*_banner.mp4` videos; legacy clean MP4s stay untouched. The Madeira mode waits for `MyApp::sceneForestAssetsReady()` (late-bound scene forest assets/revision settled) before starting the offline renderer.

## Social interaction integration

`HumanCharacterStudioController` parses `sceneConfiguration.social` through
`CharacterSocialRuntime::parseSceneConfiguration`, creates additional
`CharacterInstance`s (up to 16 participants; up to four packed GPU character
fields within the 65,536-word buffer), and packs each active character's
combined SDF field and 212-word skin sidecar into one shared
`characterSdfWords()` buffer with independent field offsets. It owns a
`CharacterSocialRuntime` and exposes `socialRuntime()`, `socialConfigured()`,
`socialEnabled()/setSocialEnabled()`, `socialPaused()/setSocialPaused()`,
`resetSocial()`, `seekSocial()`, `socialParticipantCount()`,
`socialCharacter(index)`, `socialProfile(index)`, `socialSample(index)`,
`socialState(index)`, `socialConfig()/setSocialConfig()`,
`setSocialParticipantProfile()`, `triggerSocialAction()`,
`triggerSocialGesture()`, `triggerSocialGreeting()`,
`setSocialParticipantAttention()`, `setSocialParticipantExpression()`,
`setSocialConversationEnabled()`, `startSocialConversation()`,
`stopSocialConversation()`, `buildSocialDebugOverlay()`,
`socialCharacterActive()/setSocialCharacterActive()`,
`addSocialParticipant()` and `removeLastSocialParticipant()`.

`applyAnimationValues()` handles primary `Character.*` tracks plus
`Character.Social.*` metadata/controls and additional
`Character.Social.Participant.<n>.*` tracks (Active, root/pelvis, all bone
rotations, all 47 facial actions, gaze/blink/jaw and social metadata). Baked
playback sets `Character.Social.Enabled=false` so the live runtime does not
overwrite recorded tracks. `update()` advances the social runtime when enabled
and refreshes all active character deformers/bodies. `CharacterDiagnostics`
includes social enabled/participant/contact/penetration/overlap/personal-space/
gaze/event/phase/expression/gesture/attention/eye-contact fields.

## Voice, speech and audio backend integration

`HumanCharacterStudioController` owns a `CharacterSpeechRuntime` and
`SpeechRecognitionService`, configures them from `sceneConfiguration.voice`
(alias `speech`) or explicit default per-participant voice profiles, applies
speech articulation/expression/breath/head movement over the social character
profiles/poses, and exposes speech synthesis, caching, playback, authoring,
conversation, recognition, microphone-capture and diagnostics APIs. It
supports baked `Character.Face.Speech.*`, `Character.Speech.*` and
`Character.Social.Participant.<n>.Face.Speech.*` channels.

`MiniaudioSpeechAudioBackend` provides lazy 16-voice 3D playback with
attenuation, listener pose, pause/resume/stop and graceful failure.
`MiniaudioMicrophoneCapture` provides opt-in capture after explicit user
enablement. `AnimationStudioController` implements speech clip generation,
regeneration, preview, audio-track attachment and facial-track baking for the
Speech & Dialogue editor. See `docs/specs/human-voice-and-speech.md`.

Phase 14: `VegetationSampler` accepts an optional shared
`const EcologicalRenderSnapshot*`; when valid its ground-cover density/tint/
species/seed replace the Phase 10 ecosystem ground-cover source in the existing
bucket/SDF placement path (environmental density still multiplies it when
present). `PendingRaymarchSamples::ecologicalSnapshot` carries the active
scene snapshot through `MyApp::startRaymarchSamples`; null preserves prior
placement.
