# Command-driven Animation Project (`.vkanim` v2)

The Animation Studio project document is an executable, deterministic recipe.
It describes scene construction, discrete commands, continuous property
tracks, simulation and render configuration; it never serializes octree nodes,
topology, generated SDF arrays, GPU buffers or cached geometry.

## Five layers

1. **Scene Recipe** (`AnimationSceneRecipe`) — scene type/name, world bounds,
   chunk size, seed, JSON configuration blocks (`sceneConfiguration`,
   `terrainConfiguration`, `initialEnvironment`, `proceduralSeeds`,
   `materials`, `dependencyVersions`), `dynamicLayers`, `objects`,
   `requiredFeatures` and the `assets` manifest. `validate()` and
   `containsForbiddenState()` reject octree/nodes/children/topology/SDF-array/
   GPU-buffer/cache keys. A legacy v1 project migrates to sceneType
   `referenced` with its original path/title/contentVersion retained in
   `sceneConfiguration.sourceScene`. The same recipe fields are also the
   top-level schema of standalone `.vkscene` scene documents
   (`docs/specs/scene-document.md`), whose built-in library lives in
   `assets/scenes/`; a `.vkscene` recipe can be embedded as `sceneRecipe` in
   `.vkanim` and both formats share the portable asset manifest contract.
2. **Command Log** (`AnimationCommandLog`) — ordered first-class commands with
   `id`, `type`, `schemaVersion`, `time`, `frame`, `sequence`, `target`,
   `parameters` (typed JSON object), `dependencies`, `randomSeed`,
   `description`, `group`, `metadata`, `enabled`, `recorded`, `status`
   (`pending/validated/executing/completed/failed/cancelled/skipped`), `error`
   and `validation` text. Ordering is strictly `(time, sequence, id)`; same-time
   commands keep explicit sequence order. Dependencies form a DAG checked by
   `executionOrder()`. Commands are catalogue-driven through
   `AnimationCommandRegistry`; unknown types and unsupported schema versions
   fail with explicit diagnostics. Recording happens once at the validated
   execution boundary (`AnimationCommandRuntime::submit/submitImmediate`), and
   `recordExternal()` is idempotent by command id for the
   `CommandManager -> CommandRouter -> AnimationCommandSubmittedEvent` bridge.
3. **Animation Tracks** (`AnimationSequence`/`AnimationTrack`) — continuous
   property tracks with stable `targetId` (fallback `propertyId`), `valueType`,
   keyframes, deterministic interpolation (constant/linear/smoothstep/ease/
   cubic Bézier/Hermite/Catmull-Rom and quaternion slerp), `enabled`,
   extrapolation (`hold/linear/loop/ping_pong`) and deterministic post
   constraints (`clamp/min_max/limit/range`, `wrap`, `quantize/step/snap`,
   `normalize`). Discrete structural changes remain commands.
4. **Simulation Timeline** (`AnimationSimulationConfig`) — fixed timestep
   (`fixedTimeStep`, 0 = exact frame duration), `seed`, `deterministic`,
   `checkpointsEnabled` and JSON blocks `weather`, `wind`, `water`, `clouds`,
   `fog`, `snow`, `dayNight`, `particles`. `AnimationSimulationRuntime` is a
   pure function of fixed-step index and seed: `seekTo(t)` computes the exact
   step count from zero, independent of wall clock and render frame rate.
   `AnimationSimulationState` records simulation time/step/seed, preset/season/
   time-of-day, rain/snow/fog/cloud/wind/water/temperature/daylight/sun
   channels and extra channels; repeated runs with the same seed are identical.
   The live `MyApp` host applies this deterministic state to the scene's
   `WeatherSystem`-owned sky/cloud/atmosphere/wind/water/snow/sun blocks.
5. **Render Configuration** (`RenderSettings`) — resolution, output mode/
   format/codec, quality preset/overrides, temporal sampling/motion blur,
   shutter angle, frame range, output/manifest/video paths, queue/ring/resume/
   cache and encoder options; validated with the rest of the project.

## Per-sequence SDF wall destruction

Each `AnimationSequence` owns a serializable `wallDestruction` object (`SdfWallDestructionSettings`: `enabled`; `wall` width/height/thickness/brickWidth/brickHeight/mortar/mortarRecess/brickDensity/mortarDensity/irregularity/seed; `sphere` radius/density/startPosition/initialVelocity/initialAngularVelocity; `fracture` seedCount/resolution/randomSeed/irregularity/materialAwareStrength/affectedWidth/affectedHeight/impactImpulseFraction; `physics` gravity/simulationFrequency/solverIterations/substeps/restitution/staticFriction/dynamicFriction/contactTolerance/sleepingLinearThreshold/sleepingAngularThreshold/sleepTime/continuousCollision; `visual` fragmentDetail/dustIntensity/secondaryDebris/shadowQuality/dustEnabled/debrisEnabled/shadowsEnabled). It is serialized in `writeSequence`/`readSequence`, validated by `AnimationProject::validate`, and included in `contentHash()` through the serialized document. `AnimationPropertyRegistry::registerBuiltins()` exposes `SDF Destruction` `destruction.*` tracks (enabled, gravity, solverIterations, restitution, staticFriction, dynamicFriction, seedCount, randomSeed, impactFraction, affectedWidth, affectedHeight, dustIntensity, debrisAmount, sphereRadius, sphereSpeed); the controller merges those evaluated values over the sequence settings when syncing the live simulation. `addWallDestructionSequence()` creates a 4 s sequence with enabled defaults and camera push-in tracks, and the Animation Studio widget provides the **Add Wall Destruction** preset plus an editable SDF Wall Destruction section. `VULKAN_ANIMATION_AUTOTEST=wall_destruction` creates a 30 FPS / 4.0 s project (120 frames), requests the dedicated `wall-destruction` scene, saves `brick_wall_destruction.vkanim`, and renders `brick_wall_destruction.mp4` in the active (Maximum) graphics quality without overriding `VULKAN_GRAPHICS_QUALITY`; physics is fixed 120 Hz and timeline temporal sub-samples do not advance physics.

## Cinematic scenes and autotest modes

Two built-in `.vkscene` documents and scene loaders host the 4 s cinematic exports:

- **`brick-text-cinematic`** (`BrickTextCinematicLoader`, `assets/scenes/brick-text-cinematic.vkscene`) — alpine lake diorama with mountain/snow range, grass island + stone plinth, ten layered conifers (fine-leafed bark trunks/exposed limbs + five tapering crown tiers), sand shoreline, shoreline rocks, six snow-albedo cumulus cloud banks peeking above the mountain shoulders in the upper frame corners, and a real transparent water slab (top y=0). The "v0.5.0" sign is authored per frame by `BrickTextRuntime` (`src/app/controllers/BrickTextRuntime.hpp/.cpp`) on the dynamic SDF layer: 5x7 (2x7 period) block glyphs produce 70 cells; each cell emits a `kMortarBlock` mortar backing (rising/sweeping row by row bottom-to-top) followed by a `kBrickBlock` clay brick (staggered left-to-right drop/settle within each row, tiny deterministic hand-laid jitter). Final frame count is 140 bodies (<512 dynamic SDF cap) and the sign finishes at ≈2.83 s. `VULKAN_ANIMATION_AUTOTEST=brick_text` builds a 30 FPS / 4.0 s project with an elevated Catmull-Rom dolly glide (keeps lake foreground + reflection in frame), weather-preset cycle (Partly Cloudy → Overcast → Rain → Storm → Partly Cloudy), sun azimuth/elevation, wind, water wave amplitude and explicit three-tier cloud coverage/time-scale/exposure tracks; saves `brick_text_v050.vkanim` and renders `brick_text_v050.mp4` in the active (Maximum) graphics quality.
- **`procedural-biome-text`** (`ProceduralBiomeTextLoader` + `ProceduralBiomeTextLayout.hpp`, `assets/scenes/procedural-biome-text.vkscene`) — multi-glyph `text::TextObject`/`TextDistanceFunction` word "procedural" (Rajdhani SemiBold, 42 x 9.5 x 2 m, bounds x ±21, y 1.4..10.9, z ±1) stamped with the reserved Lab brush over a stone plinth and four natural rock outcrops. `ProceduralBiomeTextRuntime` (`src/app/controllers/ProceduralBiomeTextRuntime.hpp/.cpp`) configures a dedicated 8-entry natural Lab composition (Sand_007 desert, Grass_001 grassland, Forest_Floor_004 forest, Mud_001 wetland, Rock_Moss_001 mossy highlands, Canyon_Rock_001 canyon, Rough_rock_001 alpine, Snow_001 snow tundra) with rotated Object mapping scaled to the word (`objectScale = wordWidth/256`, `objectRotationDeg = (16, -12, 0)`, `mappingScale = 14`, `noiseScale = 0.0012`), deep saturated per-biome palettes with trimmed graph `MaterialTint`/`EdgeWear` strengths, per-entry `scale = 0.30` (≈0.256 material q units/metre), `domainWarp = 0.05`, tight band softness (`0.02`), shading-only zero SDF relief and flow-time packing (`flowTimeSeconds = t * 6`; the octree shade body adds a screen-space normal bump derived from the live graph height field). The small rotation tilt makes the flat letter front face sample a diagonal slice through the 3D graph volume instead of one iso-surface. Over the 4 s shot `apply()` animates overlapping normalized `[start,end]` biome bands left-to-right across the word, per-biome intensity/amount and `flowTimeSeconds` (packed to shader `biome.z` and applied by `procLabFlowOffset()` to detail/distribution coordinates while band X anchors remain fixed). `VULKAN_ANIMATION_AUTOTEST=procedural_biomes` builds the matching camera orbit/push-in + FOV/roll tracks plus a partly-cloudy afternoon environment (sun azimuth/elevation, sky warmth plus explicit horizon/zenith colors, three-tier drifting cloud coverage, cloud time scale and wind speed), saves `procedural_biomes.vkanim` and renders `procedural_biomes.mp4` in the active (Maximum) quality (shading variant, waiting for the async procedural shading pipeline before the offline render starts). `VULKAN_ANIMATION_PREVIEW_FRAME=<n>` renders only frame `n` as a PNG sequence frame (with optional `VULKAN_ANIMATION_PREVIEW_DEBUG=<debug id>`) for quick diagnosis of either cinematic mode. `scripts/render_cinematics.sh` renders both final 1280x720 Maximum MP4s, validates the streams/logs and exports them to `output/animations/`.

## Animation Studio effects and per-sequence MP4 export

The Main scene no longer auto-enables the smoke/bullet cloud or GPU droplet
particle physics. `SdfSmokeConfig::enabled` and
`SdfBulletConfig::autoFire` default to false, Maximum keeps
`Settings::dropletsEnabled=false`, and the Raymarch/Physics widgets plus
`VULKAN_DROPLETS` remain explicit manual diagnostics. Animation Studio owns
these effects per sequence through registered `effects.smoke.*`,
`effects.bullet.*` and `effects.particles.*` tracks. Preset builders
`addBulletAnimationSequence()` and `addParticlePhysicsSequence()` create
editable camera + constant effect tracks (and MP4 render settings), and
`AnimationEngineSnapshot` saves/restores the full SDF smoke/bullet config on
preview and render exit.

Every sequence exports to MP4 independently of the combined timeline:
`startRenderSequence(index, forceMp4=true)` evaluates camera/effect tracks at
local 0-based sequence time over the sequence duration, clamps frames to the
sequence render settings, uses unique output paths
`<outputDirectory>/<sequence-slug>/<video>` (disambiguating duplicate slugs)
and keeps the project soundtrack aligned via the sequence start offset.
`startRenderAllSequences(forceMp4=true)` queues every sequence; each completed
render/encode starts the next only when the controller is idle. The existing
`startRender()` combined timeline export remains available.

## `.vkanim` v2 JSON and compatibility

Top-level v2 fields: `format: "vulkan-animation"`, `version: 2`,
`compatibilityFormat: "vulkan-engine-animation-project"`, `metadata`
(name/description/engineVersion/createdUtc), legacy `name`/`scene`/`timeline`/
`frameRate`/`duration`/`looping`/`resolution`/`renderSettings`/
`activeSequence`/`sequences`/`audioTracks`, plus `sceneRecipe`, `commandLog`
and `simulation`. Unknown v2 top-level fields are preserved in
`extraFields` on re-export. Version 1 documents using
`vulkan-engine-animation-project` remain loadable and migrate recipe/log/
simulation defaults safely. Future project versions, unsupported command types
or schema versions, malformed commands/dependencies/frame-time mismatches,
invalid simulation/render settings and forbidden recipe payloads are rejected
with non-empty errors. Serialization is deterministic human-readable pretty
JSON; the content hash covers all five layers plus asset metadata and per-sequence `overlayLayers`.

## 2D overlay layers

Each `AnimationSequence` carries `overlayLayers`: an ordered array of editable
image and text layers composited by `OverlayCompositor` over the final exported
frames (PNG/EXR/MP4, including preview-frame stills) with per-layer opacity.
Coordinates use bottom-left output pixels (`x` from left, `y` bottom edge,
`width`/`height` in pixels; image `0` keeps intrinsic aspect). Image layers
reference `imagePath`; text layers carry `text`, `fontPath`, `fontSize`,
`lineHeight`, `color` and optional `shadow`. New sequences and older documents
without the field get `OverlayLayer::brandingDefaults()`: a 128x128
`assets/branding/logo.png` layer at bottom-left (16 px margins) followed by
`developed by:\nhdlopesrocha` at 32 px per line (two lines = 64 px block,
vertically centred on the logo, 12 px gap). An explicit empty `overlayLayers`
array stays empty. Layers remain editable per sequence in the Animation Studio
**2D Overlays (Image / Text)** section; the field is validated and included in
the deterministic JSON/content hash.

## Assets

`AnimationAssetManifest` lists logical key, type, relative path, optional hash/
size and required flag. `validate(baseDir)` reports missing required assets as
errors and missing optional assets as warnings. `exportReferenced()` validates
and saves path references. `exportPortable(directory, baseDir)` copies
file-backed assets under `assets/<key>/<file>`, rewrites manifest paths,
writes `project.vkanim` and returns that path. Asset types representing
generated octree/topology/GPU data are rejected.

## Deterministic replay, checkpoints and rendering

`AnimationCommandRuntime` resets the host to the recipe, executes each enabled
command once at its boundary, advances fixed-step simulation, and reports
`pending/validated/executing/completed/failed/cancelled/skipped` lifecycles.
Seeking forward advances; seeking backward resets to the recipe and replays the
prefix; repeated seeks never duplicate brush stamps or other effects. A
failing command records its error and stops with command id/type/time/frame
context (dependents fail with dependency diagnostics). Undo/redo rebuilds from
logic (recipe + command prefix) rather than octree snapshots. Logical
checkpoints store only time/frame, executed command cursor/IDs, log hash,
simulation step/state hash, property evaluation time, procedural seed metadata
and host logical state hash; forbidden octree/GPU/topology keys are rejected on
serialization/restore.

Brush commands use stable string IDs. `CreateBrush`/`EditBrush`/`MoveBrush`/
`RotateBrush`/`ScaleBrush`/`SetBrushOperation`/`SetBrushFalloff`/
`SetBrushMaterial` mutate the named brush record only; they never apply
geometry. `ApplyBrush` embeds a complete effective `BrushEntry` JSON snapshot
(including effect, secondary-SDF, two-SDF interpolation target and recursive
composite brush) plus sweep start, target layer, operation and seed. Later
edits cannot change an earlier application; `RemoveBrush` deletes only the
named record. `BrushEntryJson` is the canonical codec.

Offline rendering validates/reconstructs the recipe/command/simulation state
at the exact frame timestamps before capture; current-frame, selected-range and
full-range renders are supported. Failures report frame index and command/
simulation context. The CPU `AnimationCpuSceneHost` mirrors the same logical
contract in tests; the `AnimationAppSceneHost` maps commands to the live scene
and existing octree brush apply helper without reading the selected UI brush.

## Animation Graph Editor integration

The Animation Graph Editor in `src/server/web/` is a visual editing workspace
over this same document, not a second project model. It reads/writes the raw
`.vkanim` JSON through `AnimationEditorApi` (see
[`animation-graph-editor.md`](animation-graph-editor.md)); edits preserve
unknown fields, timeline command drags update `timeSeconds`/`frameIndex` with
the project rational frame rate without dropping dependencies, and keyframe
drags preserve values. Graph layout positions/collapsed groups are editor-only
`localStorage` metadata keyed by project identity and are never serialized
into `.vkanim`. Engine validation (`AnimationProject::deserialize/validate` +
command registry validators) remains authoritative for save/render gating.

## Tests

`scripts/test_animation_studio.sh` runs:

- `animation_clock_test`, `animation_project_test` (243 checks, including
  branding overlay defaults/validation/round-trip/hash), `animation_offline_test`
  (existing contracts preserved) and `animation_overlay_test` (20 checks:
  logo compositing, 32 px two-line credit, opacity blending, custom text and
  layer ordering);
- `animation_command_test` (367 checks): command serialization/validation/
  registry/migration, log ordering/dependencies, runtime lifecycle/once-only/
  seek/undo/redo/failure/recording/bridge idempotency/seeds, complete brush
  snapshots and replay, track extrapolation/constraints, simulation
  determinism, project v2/v1 migration/assets/portable export/unknown fields/
  unsupported versions/commands/no-octree inspection, repeated CPU acceptance
  sampling, CommandManager bridge;
- `animation_weather_test` (15 checks): `WeatherSystem` fixed-step transition
  determinism, slicing independence and seeded simulation channels;
- with `--gpu` in Maximum graphics mode: existing PNG/EXR/MP4/crossfade/motion/
  resume tests plus a default-Main assertion that smoke/bullet/droplets stay off,
  the `sequences` acceptance mode creating Bullet Animation + Particle Physics
  preset sequences and batch-rendering distinct local-timeline MP4s, and the
  `vkanim` acceptance mode loading a `.vkanim` recipe/command project into a
  clean process, rebuilding, rendering a 3-frame H.264 MP4 twice and comparing
  decoded frames within tolerance, with logs/captures under
  `logs/animation-studio/`.
