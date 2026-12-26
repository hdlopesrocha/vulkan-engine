# `src/core/animation/`

Tier-0, Vulkan-free Animation Studio model: deterministic clock, typed values,
keyframes/interpolation, procedural modifiers, property registry, cinematic
camera splines/presets, multi-sequence project documents, render settings,
audio clip metadata and deterministic JSON project serialization. Version 2
adds the five-layer command-driven project model: Scene Recipe, Command Log,
Animation Tracks (stable target/extrapolation/constraints), Simulation Timeline
(fixed-step deterministic weather/wind/water/cloud/fog/snow/day-night) and
Render Configuration. The CPU scene host and command runtime are fully
Vulkan-free and never store octree/GPU/topology payloads. No project
namespaces; one public type per header.

**API reference:** [API.md](API.md)

## Files

| File | Purpose |
|---|---|
| `AnimationClock.hpp/.cpp`, `AnimationClockMode.hpp` | Rational frame rate, frame->time (`t = frame*den/num`), deterministic/realtime modes, loop/range/evaluateTime. |
| `AnimationValue.hpp/.cpp`, `AnimationValueType.hpp` | Typed float/vec2/vec3/vec4/color/quat/bool/int value with component access and normalization. |
| `AnimationKeyframe.hpp`, `InterpolationMode.hpp` | Keyframe fields (time, value, per-segment interpolation, Hermite tangents, Bezier handles) and interpolation-mode names. |
| `AnimationTrack.hpp/.cpp`, `AnimationTrackConstraint.hpp`, `AnimationExtrapolationMode.hpp` | Ordered keyframes, per-property default interpolation, constant/linear/smoothstep/ease/bezier/Hermite/Catmull-Rom + quaternion slerp evaluation, deterministic modifiers, stable targetId/valueType, hold/linear/loop/ping-pong extrapolation and constraints (clamp/min_max/limit, wrap, quantize/step/snap, normalize); keyframe add/remove/move/copy helpers. |
| `AnimationModifier.hpp/.cpp`, `AnimationModifierType.hpp`, `AnimationModifierBlend.hpp` | Deterministic procedural modifiers: Sine, Oscillation, Perlin, FBM, Circular, Spring/Damping, Smooth Random, Deterministic Random with Add/Multiply/Replace blending. |
| `MatrixSphereRain.hpp/.cpp` | Deterministic Matrix digital-rain CPU model/GPU stream descriptor generator (64-byte stream layout, X/Z columns, world-vertical speed/phase/length/brightness/change interval/trail/seed), absolute-time glyph position/character selection, containment fade and direct-seek parity helpers. |
| `AnimationPropertyDescriptor.hpp`, `AnimationPropertyRegistry.hpp/.cpp` | Property metadata and extensible registry (camera, sun/environment/clouds incl. `environment.clouds.densityScale` [0.1..4], wind/water/settings, Animation Studio `effects.smoke.*`/`effects.bullet.*`/`effects.particles.*` and `destruction.*` SDF wall-destruction built-ins, the `matrixSphere.*` Matrix sphere/rain/shadow/lens-flare/camera controls, and the `Character.*` human-anatomy channels: facial/expression/gaze, hand/foot/posture/body/fat, breathing/heartbeat/micro-motion, named muscle activation aliases and a `Character.<CompactDisplayName>.Rotation` descriptor for every articulated skeleton bone; scene lights/layers/procedural properties added dynamically by the controller). The `settings.vegetation` property is true for any non-`None` grass mode and toggles between `Sdf` and `None` in the controller. |
| `AnimationSequence.hpp/.cpp`, `AnimationCameraConfig.hpp`, `SequenceTransition.hpp` | Named sequence with duration, camera config, render settings, transition, per-sequence `wallDestruction` `SdfWallDestructionSettings`, per-sequence `matrixSphere` `MatrixSphereSettings`, editable 2D `overlayLayers` (default: bottom-left 480 px tall, proportionally wide looping green-screen animated video banner `assets/branding/developed-by-banner.mp4` with chroma key enabled) and tracks; evaluation helpers. |
| `OverlayLayer.hpp/.cpp`, `OverlayLayerType.hpp/.cpp` | Editable 2D overlay layer model (image, video or multiline text; bottom-left pixel coordinates, opacity, size, font/line height/color/drop shadow; video loop/start offset and dominant-channel chroma-key colour/similarity/smoothness); validation, serialization and `brandingDefaults()` (single enabled green-keyed video layer at x=0, y=0, width=0, height=480) for every animation. |
| `CameraPreset.hpp`, `CameraPresetFactory.hpp/.cpp` | Eight editable camera presets (Flythrough, Orbit, Dolly, Landscape Reveal, Forest Flight, Sunrise/Sunset, Close-up, Wide Establishing) generating normal keyframes. |
| `RenderSettings.hpp`, `OutputMode.hpp`, `ImageFormat.hpp`, `VideoCodec.hpp`, `RenderQualityPreset.hpp` | Export/quality settings and enums (PNG/EXR, H.264/H.265, streaming/two-stage, temporal sampling, custom overrides). |
| `AnimationExportStage.hpp`, `AnimationExportResumeInfo.hpp` | UI/controller snapshot of a detected interrupted export: `None/RenderFrames/EncodeMp4` stage, detected/recoverable/complete/mismatch/corrupt flags, animation/sequence identity, completed/remaining/missing/invalid frame counts, previous resolution/fps/format/mode/quality/temporal settings, output paths and mismatch diagnostics. |
| `AudioClip.hpp`, `AudioTrack.hpp` | Timeline audio clip/track metadata (position, trim, volume, fades, waveform peak cache). |
| `AnimationProject.hpp/.cpp` | Version 2 `.vkanim` project document: metadata, legacy scene identity, timeline, Scene Recipe, Command Log, sequences/tracks, audio, Simulation Timeline and Render Configuration; clamped `CrossFade` timeline queries and blended `evaluateAtTime`; validation, v1 legacy migration, unknown-field preservation, referenced/portable asset export, deterministic pretty-JSON save/load and content hash; canonical `.vkscene` scene-reference resolution/sync helpers (`sourceScene` metadata) and `assets/animations` project-library path helpers. |
| `AnimationJson.hpp/.cpp` | Deterministic GeoJSON helpers shared by codecs: write/string/member/read/finite checks/equality/parse/hash and vec3 conversion. |
| `AnimationAsset.hpp/.cpp`, `AnimationAssetManifest.hpp/.cpp` | Logical asset entries (key/type/path/hash/size/required), referenced validation with missing-required errors and optional warnings, portable copy+path rewrite, octree/generated-payload rejection. |
| `AnimationSceneRecipe.hpp/.cpp` | Initial scene recipe (scene config/bounds/seed, terrain, initial environment, procedural seeds, materials, objects, dynamic layers, asset manifest, required features, dependency versions) with no-octree validation and content hash. |
| `AnimationCommand.hpp/.cpp`, `AnimationCommandStatus.hpp/.cpp`, `AnimationRecordingMode.hpp/.cpp` | First-class serializable command data (id/type/schema/time/frame/sequence/target/JSON parameters/dependencies/seed/description/group/metadata/enabled/recorded/status/error/validation), lifecycle names and recording modes. |
| `AnimationCommandLog.hpp/.cpp` | Ordered command log (`(time, sequence, id)`), stable IDs/sequences, add/remove/duplicate/move/edit/enable/disable/group operations, dependency-aware execution order, validation, JSON codec and content hash. |
| `AnimationCommandRegistry.hpp/.cpp` | Data-driven command catalogue with schema/version validation, migration hooks, categories, execution functions for scene/layer/object/material/brush/environment/weather/render/camera/property commands. |
| `AnimationSceneHost.hpp` | Execution backend interface decoupling commands from MyApp (`hostReset`, scene/layer/object/material/brush/environment/camera/render/property/simulation hooks, optional brush readback and logical state hash). |
| `AnimationCpuSceneHost.hpp/.cpp` | Deterministic CPU logical scene host storing canonical JSON state (layers/objects/materials/brushes/immutable brush application snapshots/environment/camera/render/properties/simulation) for tests/imports/headless replay. |
| `AnimationSimulationConfig.hpp/.cpp`, `AnimationSimulationState.hpp/.cpp`, `AnimationSimulationRuntime.hpp/.cpp` | Fixed-step simulation config/state/clock with recorded seed; deterministic seeded weather/wind/water/cloud/fog/snow/day-night channels independent of wall clock/frame rate; state codec/hash. |
| `AnimationLogicalCheckpoint.hpp/.cpp` | Logical checkpoint metadata (time/frame, executed command cursor/ids, log hash, simulation step/state hash, property/procedural/host hashes) with forbidden-state rejection and JSON codec. |
| `AnimationCommandRuntime.hpp/.cpp` | Playback/replay engine: reset to recipe, execute each command once, dependency readiness/failure context, forward/backward deterministic seek, recording boundary/idempotent external recording, undo/redo via logical rebuild, fixed-step simulation sync and checkpoint capture/restore. |
| `AnimationStudioRenderState.hpp`, `AnimationStudioDiagnostics.hpp` | Shared render-job state enum and diagnostics snapshot used by the controller and UI (including active sequence index and batch-active flag). |
