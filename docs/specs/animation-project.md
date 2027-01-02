# Command-driven Animation Project (`.vkanim` v2)

The Animation Studio project document is an executable, deterministic recipe.
It describes scene construction, discrete commands, continuous property
tracks, simulation and render configuration; it never serializes octree nodes,
topology, generated SDF arrays, GPU buffers or cached geometry.

## Project library and scene references

Tracked `.vkanim` projects live in `assets/animations/` (staged to
`bin/assets/animations/`), while rendered MP4s and render manifests remain in
`output/animations/`. Every project's canonical scene reference lives in
`scene.path` and is mirrored in
`sceneRecipe.sceneConfiguration.sourceScene` as `{path, title, contentVersion}`
pointing at its `assets/scenes/<scene>.vkscene` document. Legacy bare scene
type names (for example `wall-destruction`) and legacy
`output/animations/*.vkanim` files remain resolvable: `AnimationProject`
provides `canonicalSceneReferencePath`, `resolveSceneReferencePath`,
`sceneReferencePath`, `resolvedSceneReferencePath`, `setSceneReference`,
`syncSceneSourceMetadata`, `animationProjectDirectory` and
`animationProjectPath`. `AnimationStudioController` normalizes loaded scene
references and exposes `resolvedProjectScenePath`/`requestProjectSceneLoad`.
The cinematic/autotest modes save their projects to `assets/animations/` by
default (`VULKAN_ANIMATION_PROJECT_OUTPUT=<dir>` redirects them) while
`VULKAN_ANIMATION_OUTPUT` stays the render output directory (default
`output/animations`).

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
   cubic Bézier/time-aware Hermite/Catmull-Rom (Hermite form with per-key central-difference time slopes, identical to uniform Catmull-Rom on evenly spaced keys but C1-continuous in time on non-uniform spans, so cameras do not jolt at uneven key gaps) and quaternion slerp), `enabled`,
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

## Planetary camera trajectory

An `AnimationSequence` may carry an optional double-precision physical camera
trajectory (`planetaryTrajectory`) for continuous Moon-to-Earth navigation.
Keys store time, explicit `PlanetaryReferenceFrame` (`astronomical-inertial`,
`earth-centred`, `earth-fixed`, `moon-centred`, `moon-fixed`, `local-tangent`,
`camera-relative`), optional tangent anchor (`body`, latitude/longitude,
elevation, radius), double position, `[w,x,y,z]` quaternion orientation (camera
axes to frame axes; forward = local `-Z`), FOV, speed and interpolation mode
(`constant/linear/smoothstep/ease_in/ease_out/ease_in_out/hermite/catmull_rom`).
Mixed-frame segments interpolate continuously in astronomical double space;
exact key timestamps retain their key frame; evaluation is a pure function of
time (`evaluate`/`evaluateAtFrame`, direct seek equals sequential playback) and
allocates no heap memory. The field is serialized under `"planetaryTrajectory"`
(version 1) only when it has keys or is explicitly disabled, so existing
`.vkanim` files keep their bytes and load with an empty trajectory; it stores
only physical coordinates/frames/camera parameters and never octree, terrain,
GPU or cached geometry payloads. `AnimationProject::normalize()` sorts keys,
`validate()` rejects malformed/duplicate keys and local-tangent keys without
anchors, `contentHash()` covers the serialized trajectory, and
`AnimationSequence::evaluatePlanetaryTrajectory()` evaluates against a
`PlanetaryFrameSystem` (with optional `PlanetaryRenderOrigin` for local float
render-relative poses). The core frame architecture is specified in
[`planetary-coordinate-navigation.md`](planetary-coordinate-navigation.md).

## Lunar body reference

An optional top-level `lunarBody` block (`LunarBodyReference`) references the
persistent lunar body used by a Moon-to-Earth Animation Lab project. It stores
only stable logical/physical identity and recipe data: `body: "moon"`,
`persistentBodyId`, `radiusMeters` (1,737,400 m), `terrainSeed`, crater class
counts, base/rough relief scales, Global/Regional/Local/Maximum LOD cell sizes
and `startCoordinate` (latitude/longitude/elevation/radius). Camera motion
remains `AnimationSequence::planetaryTrajectory`. The block is written only
when `enabled` is true so existing `.vkanim` files stay byte-compatible;
`validate()` checks Moon body identity, radius, LOD ordering and coordinate
validity; `contentHash()` includes it. Generated octree nodes, SDF corner
arrays, chunk payloads and GPU buffers are never serialized, and
`LunarBodyReference::readJson` rejects `octree`/`octreeNode`/`nodes`/
`gpuBuffers`/`sdf`/`chunks`/`triangles` keys. The persistent octree/world
resource is owned by the lunar body runtime; `.vkanim` only references it.

## Resumable exports

Non-streaming exports maintain an atomic `manifest.json` v2 beside the
persistent `frame_XXXXXX.png/.exr` image sequence (and two-stage MP4), recording
project/sequence/scene/settings identity, resolution, frame rate, format/mode,
quality/temporal settings, frame range, per-frame byte counts/checksums, missing
frames and MP4 completion. Starting an export validates the manifest identity
and every frame file individually, reuses valid completed frames, resumes at
the first missing/corrupt frame, re-encodes the MP4 without re-rendering when
only encoding remains, and refuses mismatched identities with an explanation.
The Animation Studio shows a recoverable-export panel with Resume Export and
confirmed Restart Export; cancellation/crash/power loss preserve committed
frames and manifest, batch exports skip completed sequences and resume the
interrupted one, and deterministic pre-roll reconstructs physics/temporal
state for skipped frames. Full contract, file locations, MP4 recovery and test
coverage are in [animation-export-resume.md](animation-export-resume.md).

## Per-sequence SDF wall destruction

`AnimationPropertyRegistry::registerBuiltins()` also registers the `Brush Preview` group (`brush.preview.enabled`, `position`, `rotation`, `scale`, `sdfType`, `brushMode`, `materialIndex`, `opacity`, `hsv`, `minSize`, `useEffect`, `effectType`, `effectAmplitude`, `effectFrequency`, `effectThreshold`, `effectCellSize`, `effectContrast`, `sweep`, `sweepStart`). `AnimationStudioController::applyValues()` writes them to the selected `MyApp::brushManager` entry so the existing SDF preview renderer and solid PAINT/REMOVE test show the selected brush without ImGui; `AnimationAppSceneHost::hostBrushOperation` mirrors recorded brush entries into the same entry so offline previews match replay. `AnimationSequence` owns a serializable `wallDestruction` object (`SdfWallDestructionSettings`: `enabled`; `wall` width/height/thickness/brickWidth/brickHeight/mortar/mortarRecess/brickDensity/mortarDensity/irregularity/seed; `sphere` radius/density/startPosition/initialVelocity/initialAngularVelocity; `fracture` seedCount/resolution/randomSeed/irregularity/materialAwareStrength/affectedWidth/affectedHeight/impactImpulseFraction; `physics` gravity/simulationFrequency/solverIterations/substeps/restitution/staticFriction/dynamicFriction/contactTolerance/sleepingLinearThreshold/sleepingAngularThreshold/sleepTime/continuousCollision; `visual` fragmentDetail/dustIntensity/secondaryDebris/shadowQuality/dustEnabled/debrisEnabled/shadowsEnabled). It is serialized in `writeSequence`/`readSequence`, validated by `AnimationProject::validate`, and included in `contentHash()` through the serialized document. `AnimationPropertyRegistry::registerBuiltins()` exposes `SDF Destruction` `destruction.*` tracks (enabled, gravity, solverIterations, restitution, staticFriction, dynamicFriction, seedCount, randomSeed, impactFraction, affectedWidth, affectedHeight, dustIntensity, debrisAmount, sphereRadius, sphereSpeed); the controller merges those evaluated values over the sequence settings when syncing the live simulation. `addWallDestructionSequence()` creates a 4 s sequence with enabled defaults and camera push-in tracks, and the Animation Studio widget provides the **Add Wall Destruction** preset plus an editable SDF Wall Destruction section. `VULKAN_ANIMATION_AUTOTEST=wall_destruction` creates a 30 FPS / 4.0 s project (120 frames), requests the dedicated `wall-destruction` scene, includes the default transparent VP9-alpha WebM branding banner overlay, saves `assets/animations/brick_wall_destruction.vkanim` by default (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides the project directory) with `scene.path` pointing at `assets/scenes/wall-destruction.vkscene`, and renders `brick_wall_destruction_banner.mp4` (default under `VULKAN_ANIMATION_OUTPUT`, `output/animations`) in the active (Maximum) graphics quality without overriding `VULKAN_GRAPHICS_QUALITY`; physics is fixed 120 Hz and timeline temporal sub-samples do not advance physics. Its scene authors the improved cinematic light rig (shadow-casting warm key, cool fill, cool rim, warm floor bounce, impact fill), low-density volumetric ground dust and opt-in ACES filmic tone mapping; dynamic brick/fragment shading adds cavity/edge AO, floor-contact darkening, roughness/Fresnel specular, exposed-fracture highlights, illuminated dust scattering and updated ray-marched fragment shadows. `AnimationSequence` also owns `realBrickDestruction` (`SdfMasonryWallDestructionSettings`: `enabled`; `wall` width/height/thickness/brickLength/brickHeight/brickDepth/mortar/mortarRecess/brickDensity/mortarDensity/irregularity/seed; `sphere` radius/density/startPosition/initialVelocity/initialAngularVelocity; `structure` mortarStrength/directImpactRadius/damageRadius/crackSpeed/supportDelay/neighborLoad/bondFailureLoad/impactImpulse/randomSeed; `physics` gravity/simulationFrequency/solverIterations/substeps/restitution/staticFriction/dynamicFriction/contactTolerance/sleeping thresholds/sleepTime/continuousCollision; `visual` dustIntensity/secondaryDebris/dustEnabled/debrisEnabled/shadowsEnabled), serialized under `"realBrickDestruction"`, validated and included in `contentHash()`. `Real Brick Destruction` `masonry.*` tracks (enabled, gravity, solverIterations, restitution, static/dynamic friction, mortarStrength, directImpactRadius, damageRadius, crackSpeed, supportDelay, neighborLoad, bondFailureLoad, randomSeed, sphereRadius, sphereSpeed, dustIntensity, debrisAmount) merge over sequence settings. `addRealBrickWallDestructionSequence()` creates a 12 s / 30 FPS sequence with the default branding banner overlay and editable camera position/target/FOV keys (0/2/5/8/12 s), and the widget provides the **Add Real Brick Wall** preset plus a dedicated editor section. `VULKAN_ANIMATION_AUTOTEST=real_brick_wall` builds/saves `assets/animations/real_brick_wall_destruction.vkanim` referencing `assets/scenes/real-brick-wall-destruction.vkscene` and renders 360 frames / 12 s in Maximum quality to `real_brick_wall_destruction_banner.mp4` (set `VULKAN_ANIMATION_RESUME=1` with the same output directory to skip completed frames from an interrupted render's `manifest.json`); the individual-brick simulation is documented in `docs/brick_destruction_lighting_and_masonry.tex` and the owning folder README/API docs.

## Cinematic scenes and autotest modes

Built-in `.vkscene` documents (generic `SceneDocumentScene` objects, including Main), the dedicated `matrix-sphere` and `procedural-biome-text`, and the data-driven `football-stadium` program document host the cinematic exports:

- **`brick-text-cinematic`** (`SceneDocumentScene`, `assets/scenes/brick-text-cinematic.vkscene`) — alpine lake diorama with mountain/snow range, grass island + stone plinth, ten layered conifers (fine-leafed bark trunks/exposed limbs), sand shoreline, shoreline rocks, six snow-albedo cumulus cloud banks peeking above the mountain shoulders in the upper frame corners, and a real transparent water slab (top y=0). Tree crowns are no longer stamped sphere objects: the scene authors 90 `sceneConfiguration.leafCanopies` entries (`center`, `radii`, `shape: ellipsoid|cone`, optional `density`, `color`) that `SdfVegetationSceneBuilder::buildLeafScene()` converts into wind-reactive SDF leaf clusters; the scene keeps the default Mediterranean `weatherProfile` reference (`enabled=true`, `autoAdvance=true`) with `initialEnvironment.snow` explicitly disabled, and the autotest's explicit environment tracks pin the look (no weather-preset cycle). The "v0.5.1" sign is authored per frame by `BrickTextRuntime` (`src/app/controllers/BrickTextRuntime.hpp/.cpp`) on the dynamic SDF layer: 5x7 (2x7 period) block glyphs (including the `1` glyph) produce 64 cells; each cell emits a `kMortarBlock` mortar backing (rising/sweeping row by row bottom-to-top) followed by a `kBrickBlock` clay brick (staggered left-to-right drop/settle within each row, tiny deterministic hand-laid jitter). Final frame count is 128 bodies (<512 dynamic SDF cap) and the sign finishes at ≈2.79 s. `VULKAN_ANIMATION_AUTOTEST=brick_text` builds a 30 FPS / 4.0 s project with the default transparent VP9-alpha WebM branding banner overlay with an elevated Catmull-Rom dolly glide (keeps lake foreground + reflection in frame) and smooth Linear explicit environment tracks instead of a weather-preset cycle: sun azimuth/elevation, wind time scale/amplitude, water wave amplitude, explicit three-tier cloud coverage plus `densityScale`/timeScale/exposure, fog/atmosphere density+distanceDensity/color and sky warmth/horizon/zenith colors; saves `assets/animations/brick_text_v051.vkanim` (referencing `assets/scenes/brick-text-cinematic.vkscene`) and renders `brick_text_v051_banner.mp4` in the active (Maximum) graphics quality.
- **`main` / Main grass-forest cinematic** (`VULKAN_ANIMATION_AUTOTEST=main|main_forest|main_grass_forest|main-forest`) — requests the Main scene and waits for content, published raymarch samples, SDF grass/leaf scenes and global trees. It gathers global forest tree roots/crown centers and SDF grass patch centers, scores hero cork/pine trees and eye-level 18–30 m orbit candidates for visible neighbours, relatively flat ground, SDF grass foreground/near patches and flowers, then builds **Main Grass and Forest**: 1280x720, 30 FPS, 4 s / 120 frames, default transparent WebM branding-banner `overlayLayers`, Catmull-Rom `camera.position`/`camera.target` + linear FOV/roll, constant golden-hour `environment.timeOfDay=4`, atmosphere density/distanceDensity haze, cloud coverage/mid/high + `densityScale`/exposure/timeScale, and wind amplitude tracks. It saves `assets/animations/main_grass_forest_4s.vkanim` (referencing `assets/scenes/main.vkscene`) and renders `main_grass_forest_4s_banner.mp4`; `scripts/render_cinematics.sh main` renders the tracked 4 s deliverables.
- **`stadium-human-walk`** (`StadiumHumanWalkProject`, `assets/scenes/football-stadium-human-walk.vkscene`, `VULKAN_ANIMATION_AUTOTEST=stadium_human_walk|stadium-human-walk|stadium_walk|stadium-walk|football_stadium_human_walk|football-stadium-human-walk`) — 8 s / 30 FPS / 240-frame Maximum-quality stadium human-walk cinematic. The 33rd built-in scene document combines the nine data-driven stadium model programs/pitch with the `sceneConfiguration.character` definition (`character.human.base`) and a `cinematicCharacterWalk` block; `MyApp::activeSceneHasHumanCharacter()` configures/updates `humanCharacterController_` and uploads its dynamic SDF bodies whenever the active scene document carries `character`, so the full multilayer-anatomy human renders and animates inside the stadium raymarch scene. The human walks at 1.35 m/s from `(0, 0.1, 33)` on the pitch near the +Z tunnel side toward the west goal `(-52.5, 0.1, 0)` via 135 full-anatomy `Character.*` tracks generated by `HumanWalkAnimation::appendGaitTracks()` (86 gait bones, 24 muscle activations, soft-tissue/toe/arch/hand/breathing/heartbeat channels). The camera uses a 27-key time-aware Catmull-Rom position path and per-frame human/goal/stadium target keys: 0-1.25 s glides through the open +Z entrance tunnel; 1.4-4.2 s follows and orbits the walking human 75 degrees at 4.2-4.5 m radius; 4.2-6.05 s peels away and swoops to the west goal mouth; 6.05-8.0 s rises through the open central roof and flies out to `(114, 70, 82)` while looking at the stadium centre `(0, 4, 0)`. Linear FOV (55 -> 47 -> 58 deg) and subtle roll keys, spring daylight environment/simulation weather tracks, the default 480 px transparent WebM branding banner, 1280x720 H.264 MP4 `stadium_human_walk_8s_banner.mp4` and Custom quality with -1 overrides are authored; saves `assets/animations/stadium_human_walk_8s.vkanim` by default. `scripts/render_cinematics.sh stadium_human_walk` renders and exports it; see `docs/specs/stadium-human-walk.md` and `tests/stadium_human_walk_test.cpp` (91 checks).
- **`football-stadium`** (`SceneProgramScene` via `assets/scenes/football-stadium.vkscene` model references; no dedicated C++ loader) — fully data-driven procedural SDF/octree stadium: the document's `sceneConfiguration.models` references nine categorized `stadium/*.vkmodel` model programs (1520 m root cube `[-760,+760]^3`, 36 constants, per-model procedural materials, 8 composite brush graphs, 27 functions and compact steps) executed sequentially by `SceneProgramScene` with a shared root reset; `graphicsPolicy` disables droplets/wind debug/particles/generic vegetation/displacement/legacy tessellation while keeping Maximum shadows/reflections/refractions/GI/clouds/procedural shading. 105 x 68 m marked pitch, connected two-tier rounded bowl, 6,000 real SDF seats plus 6,000 impostor instances on the named id-25 `Seats` layer (positional index 3) sharing one baked 19,922,944-byte `LayerImpostorAtlas` at `impostorDistance = 15 m` (near hand-off), acrylic-plated cantilevered roof with panel-bump pattern/ribs/trusses/supports, main entrance plus two secondary interior tunnels with staircases, goals/nets, boards, scoreboards, complete carved public/VIP/BOH/ticket/cafeteria/facility programmes, three lifts, 52 wayfinding signs, continuous contour-rainbow seat shading, floodlights, 36 lights (4 directional/32 point) and a 640 m deterministic site plan with forest, 14 roads, empty 700+ bay parking, 5 pedestrian paths, 20 lighting zones and a trail, with no global/scene forest or music modulation. `VULKAN_ANIMATION_AUTOTEST=football_stadium` requests the registered `football-stadium` scene, waits for content/raymarch/procedural readiness, builds the single 16 s / 30 FPS / 480-frame **Spring Stadium Flyby** sequence (`camera.position`/`camera.target` Catmull-Rom, FOV, roll, look-at, spring daylight environment tracks ending at 16 s, 1920x1080 H.264 MP4, audio disabled, `Custom` quality with `-1` overrides) with the default transparent VP9-alpha WebM branding-banner overlay (authored sky/atmosphere/clouds remain). The camera enters the +Z main stadium entrance (x=0, y≈3.2) from z=112→85, glides through the tunnel (z 85→40 within the x±2.7, y 0.2..6.2 opening) into the bowl and settles at pitch centre (0, 2.2, 0) by 6.0 s; from 6.0–12.0 s it holds near-stationary while `camera.target` orbits a full 360° in nine Catmull-Rom keys every 45° (20 m radius, y=4.0, starting facing -Z into the field) at the stands/field; from 12.0–16.0 s it climbs and backs out through the open central roof (above the ~23.5 m roof once past z=43.5) to an aerial view at (0, 68, 122) while the target settles and holds on the stadium centre (0, 2, 0). It copies the document recipe/config/materials/environment/dependency/dynamic-layer data into `sceneRecipe` (and sets the deterministic simulation weather block to the same Spring/Partly Cloudy/Afternoon/precipitation-free selection so weather tracks cannot re-enable spring residual snow after the recipe reset), sets `scene.path` to `assets/scenes/football-stadium.vkscene` with matching `sceneConfiguration.sourceScene` metadata, saves `assets/animations/football_stadium_spring_flyby.vkanim` by default (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides the project directory), renders `football_stadium_spring_flyby_banner.mp4` under `VULKAN_ANIMATION_OUTPUT` (default `output/animations`) and exits cleanly. `VULKAN_ANIMATION_WIDTH/HEIGHT/PREVIEW_FRAME` override resolution/frame for previews. The offline render settings helper disables the interactive wind-ray-march debug isosurface while preserving the caller's Maximum gates.

`VULKAN_ANIMATION_AUTOTEST=football_stadium_night` builds the second 16 s / 30 FPS / 480-frame **Night Stadium Flyby** (`football_stadium_night_flyby.vkanim`, `football_stadium_night_flyby_banner.mp4`, with the default branding banner overlay): moonlit sky establishing shot with visible Moon, approach through the open main-entrance portal and carved entrance corridor into the bowl, orbit of the under-roof lamps/seats/pitch, and exit back through the main door. The recipe uses Clear/Night environment tracks, hidden moon-orbit drift fixed above the stadium, roof/corridor lamp fixtures in the `.vkscene` and Catmull-Rom position/target plus FOV/roll camera tracks. `VULKAN_ANIMATION_WIDTH/HEIGHT/PREVIEW_FRAME` apply. `docs/specs/scene-document.md` describes the extended roof (acrylic plates over concrete rings/ribs/beams/columns), under-roof lamps, focused directional pitch lights, aisle stairs, open doors and corridor. The roof material/support structure and updated bridge/night light rig are authored entirely in the document.
- **`procedural-biome-text`** (`SceneDocumentScene` + `ProceduralBiomeTextLayout.hpp`, `assets/scenes/procedural-biome-text.vkscene`) — multi-glyph `text::TextObject`/`TextDistanceFunction` word "procedural" (Rajdhani SemiBold, 42 x 9.5 x 2 m, bounds x ±21, y 1.4..10.9, z ±1) stamped with the reserved Lab brush over a stone plinth and four natural rock outcrops (simple brush indices 74/47/48/74: non-displacing natural rocks, so legacy tessellation height displacement cannot bulge or clip them; the legacy shader displacement path is also gated by `ubo.displacementEnabled`, and `SphereDistanceFunction::getSphere` uses the max semi-axis so anisotropic rock ellipsoids keep their tips). `ProceduralBiomeTextRuntime` (`src/app/controllers/ProceduralBiomeTextRuntime.hpp/.cpp`) configures a dedicated 8-entry natural Lab composition (Sand_007 desert, Grass_001 grassland, Forest_Floor_004 forest, Mud_001 wetland, Rock_Moss_001 mossy highlands, Canyon_Rock_001 canyon, Rough_rock_001 alpine, Snow_001 snow tundra) with rotated Object mapping scaled to the word (`objectScale = wordWidth/256`, `objectRotationDeg = (16, -12, 0)`, `mappingScale = 0.14` with the scene's real-world `1.0` painter scale, `noiseScale = 0.0012`), deep saturated per-biome palettes with trimmed graph `MaterialTint`/`EdgeWear` strengths, per-entry `scale = 0.30` (≈0.256 material q units/metre), `domainWarp = 0.05`, tight band softness (`0.02`), shading-only zero SDF relief and flow-time packing (`flowTimeSeconds = t * 6`; the octree shade body adds a screen-space normal bump derived from the live graph height field). The small rotation tilt makes the flat letter front face sample a diagonal slice through the 3D graph volume instead of one iso-surface. Over the 4 s shot `apply()` animates overlapping normalized `[start,end]` biome bands left-to-right across the word, per-biome intensity/amount and `flowTimeSeconds` (packed to shader `biome.z` and applied by `procLabFlowOffset()` to detail/distribution coordinates while band X anchors remain fixed). `VULKAN_ANIMATION_AUTOTEST=procedural_biomes` builds the matching camera orbit/push-in + FOV/roll tracks plus a partly-cloudy afternoon environment (sun azimuth/elevation, sky warmth plus explicit horizon/zenith colors, three-tier drifting cloud coverage, cloud time scale and wind speed), saves `assets/animations/procedural_biomes.vkanim` (referencing `assets/scenes/procedural-biome-text.vkscene`) with the default branding banner overlay and renders `procedural_biomes_banner.mp4` in the active (Maximum) quality (shading variant, waiting for the async procedural shading pipeline before the offline render starts). `VULKAN_ANIMATION_PREVIEW_FRAME=<n>` renders only frame `n` as a PNG sequence frame (with optional `VULKAN_ANIMATION_PREVIEW_DEBUG=<debug id>`) for quick diagnosis of the cinematic modes (brick, biome, main, matrix, wall destruction, stadium). The animation property `environment.clouds.densityScale` (0.1..4) drives `CloudSettings::densityScale`, and `settings.vegetation` toggles `Sdf`/`None` (current value is true unless `None`). `AnimationStudioController::applyValues()` applies time-of-day/season/weather-preset changes through the smooth `WeatherSystem` transition clock without `applyImmediately()`; explicit environment tracks pin the fields a shot wants deterministic. `scripts/render_cinematics.sh` (no arguments) renders the four final 1280x720 Maximum 4 s / 30 FPS / 120-frame banner MP4s (`brick_text_v051_banner.mp4`, `procedural_biomes_banner.mp4`, `matrix_sphere_banner.mp4`, `main_grass_forest_4s_banner.mp4`) for `brick_text`, `procedural_biomes`, `matrix_sphere` and `main` (or selected target names), validates the streams/logs, keeps the `.vkanim` projects in `assets/animations/` (`brick_text_v051.vkanim` active; legacy `brick_text_v050.vkanim` preserved) and exports the new MP4s to `output/animations/` without overwriting existing clean MP4s; the Main target logs under `logs/main-grass-forest/render/` and extracts frames 0/30/60/90/119 under `logs/main-grass-forest/frames/`.
- **`matrix-sphere`** (`SceneDocumentScene` + `MatrixSphereRenderer`, `assets/scenes/matrix-sphere.vkscene`) — isolated-night pure analytic SDF sphere `d(p) = ||p - c|| - R`, translucent dark-green emissive shell (sphere transparency/emission/colour/rim/internal illumination/camera controls), one scene-local green point light, deterministic 3D world-vertical glyph rain (`rainDepthDistribution`, `rainDensity`, `rainStreamCount` 360, `rainCharsPerStream` 26, speed/variation/stream length/change interval/glyph size/brightness/trail/seed) expanded on the GPU from a 64-byte logical stream SSBO via a shared 90-glyph 8×8 bitmap table (Katakana/Latin/digits/math/code), alpha-tested cube-face glyph shadow map (`glyphShadowsEnabled`, intensity/softness/bias/resolution/opacity/distance/receiver strength/on-shell/between-symbols) and sphere-only source mask feeding the dedicated lens flare (`lensFlareEnabled` ... `lensFlareOcclusionStrength`) added inside `PostProcessRenderer`. `MatrixSphereRuntime` keeps the CPU stream table/revision; `AnimationSequence::matrixSphere` serializes only logical parameters/seeds and `matrixSphere.*` registry tracks override them. `VULKAN_ANIMATION_AUTOTEST=matrix_sphere` (alias `matrix-sphere`) builds a 4.0 s / 30 FPS / 120-frame / 1280×720 project named **Matrix Digital Rain Sphere** with the default transparent WebM branding-banner `overlayLayers`, audio disabled, Catmull-Rom orbit/push-in camera + FOV/roll tracks and constant tracks for every Matrix control; saves `assets/animations/matrix_sphere.vkanim` (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides) and renders `matrix_sphere_banner.mp4` through the existing offline capture/encoder in Maximum quality. All effects use absolute animation time/camera and deterministic direct seek; `VULKAN_ANIMATION_PREVIEW_FRAME=<n>` works for inspection, with validation toggles `VULKAN_MATRIX_DISABLE_SHADOWS`, `VULKAN_MATRIX_DISABLE_FLARE`, `VULKAN_MATRIX_DISABLE_GLYPHS`. `scripts/render_cinematics.sh matrix_sphere` is independently invocable, writes logs under `logs/matrix-sphere/render/`, saves inspection frames 0/30/60/90/119 under `logs/matrix-sphere/frames/` and exports both `output/animations/matrix_sphere_banner.mp4` and `output/animations/matrix_sphere.vkanim`.
- **`brush-showcase`** (`SceneDocumentScene` + `BrushShowcaseProject`, `assets/scenes/brush-showcase.vkscene`) — narrated 7-section brush/material cinematic: 18 authored SDF objects (valley floor, cliffs, ridge, terraces, shelves, outcrops, boulders), painterScale 0.1 (10 m cycle), dry surface water (`surfaceWater.enabled=false`), disabled weather-profile driver and warm afternoon environment with explicit reveal tracks. The animation project is built from the measured anatomical narration manifest (`assets/animations/brush_showcase/voice/`, 7 builtin `BuiltinFormantSpeechProvider` segments, 15.604083 s total), scheduled with 1.8 s lead-in, 0.55 s gaps and 2.6 s tail to 700 frames / 23.3333 s at 30 FPS. Its command log has 7 brushes and 23 real `ApplyBrush` snapshots covering ADD/REMOVE/PAINT, ridged-noise weathering/detail, sand/moss/stone painting and a recursive composite torus+pillars-minus-box arch; 19 `brush.preview.*` tracks synchronize the real SDF preview, 16 timed text overlays replace the branding banner (title + two caption lines per section), 7 audio and 7 speech clips carry the generated WAVs/full timing, and the external `assets/animations/brush_showcase.srt` contains the complete spoken narration. Default render settings are 1920x1080 H.264/AAC with `streamingEncode=true`, `crf 18`, Custom quality and all overrides `-1` (preserves Maximum). `VULKAN_ANIMATION_AUTOTEST=brush_showcase|brush-showcase|brush_showcase_cinematic|brush-showcase-cinematic` renders `output/animations/brush_showcase.mp4`; `scripts/render_brush_showcase.sh` and `scripts/validate_brush_showcase.py` reproduce and validate it. See `docs/specs/brush-showcase.md` and `docs/brush_showcase_animation.tex`.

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

Every completed MP4 encode also writes a JSON sidecar next to the video
(`<video basename>.json`, e.g. `football_stadium_spring_flyby.json`) with:
format/version, project/sequence/scene identity, video path/codec/resolution/
frame rate/quality; `render` timings (`renderSeconds`, `encodeSeconds`,
`totalSeconds`, `frameCount`, `encodedFrames`, `meanFrameTimeMs`,
`renderFps`); `memory` (`processMemoryBytes`/`processMemoryMiB` from
`/proc/self/statm`, GPU heap `gpuMemoryUsageBytes`/`gpuMemoryBudgetBytes` from
`VK_EXT_memory_budget`, and octree/impostor/foliage totals); and `octree` with
`totalNodes`, `totalMemoryBytes` and a per-layer `layers` array (`id`, `name`,
`renderer`, `enabled`, `hasOctree`, `nodes`, `memoryBytes`,
`impostorInstances`/`impostorMemoryBytes`, `foliageTransforms`/`foliageCards`/
`foliageMemoryBytes`). Statistics are collected by `SceneStatistics::collect`
from the active scene's layers at encode completion. The sidecar is ignored by
the encoder's manifest/frame accounting.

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
image, video and text layers composited by `OverlayCompositor` over the final
exported frames (PNG/EXR/MP4, including preview-frame stills) with per-layer
opacity at the frame's timeline time. Coordinates use bottom-left output pixels
(`x` from left, `y` bottom edge, `width`/`height` in pixels; image/video `0`
keeps intrinsic aspect). Image layers reference `imagePath`; video layers carry
`videoPath`, `videoLoop` and `videoStartSeconds` and are decoded sequentially
through `OverlayVideoDecoder` on the optional FFmpeg dependency (`HAVE_FFMPEG`);
text layers carry `text`,
`fontPath`, `fontSize`, `lineHeight`, `color` and optional `shadow`. Every
layer optionally carries a sequence-local visibility window: `startTimeSeconds`
(default 0), `endTimeSeconds` (default -1 = until sequence end), `fadeInSeconds`
and `fadeOutSeconds` (default 0). `OverlayCompositor` skips layers outside
their window and multiplies opacity by linear fade ramps inside it; layers
without authored timing remain visible for the whole sequence. Every
layer carries `blendMode` (`MaterialBlendMode` serialized as lowercase JSON
keys: `normal`, `darken`, `multiply`, `color-burn`, `linear-burn`,
`darker-color`, `lighten`, `screen`, `color-dodge`, `lighter-color`,
`overlay`, `difference`, `exclusion`, `subtract`, `divide`, `hue`,
`saturation`, `color`, `luminosity`; default `normal`). `brandingDefaults()`
selects `screen` for the banner, and legacy `branding-banner` video layers
missing `blendMode` migrate to `screen` on load (other layers default to
`normal`). `OverlayCompositor` applies all 19 Photoshop/W3C blend modes
matching `shaders/includes/BlendModes.glsl`; `normal` keeps plain source-over.
Image and video layers optionally enable a dominant-channel chroma key (`chromaKey`,
`chromaKeyColor` default green `[0,1,0]`, `chromaKeySimilarity` default `0.60`,
`chromaKeySmoothness` default `0.20`) that converts key-coloured pixels to
alpha, un-premultiplies partially keyed edge pixels and suppresses key-colour
spill, so green-screen assets disappear in final exports. New sequences and
older documents without the field get `OverlayLayer::brandingDefaults()`: one
enabled looping `branding-banner` video layer at `(0,0)` with `width=0`,
`height=480` (proportional width 853.333 px from the clip's 1280x720 aspect),
`assets/branding/developed-by-banner.webm`, transparent VP9 alpha, `chromaKey=false` and `blendMode=screen` (the green chroma fields/ramps remain initialized as optional manual keying defaults); exact legacy default green-keyed MP4 layers migrate to the WebM with `chromaKey=false`, and missing `blendMode` on `branding-banner` layers migrates to `screen`, on load. An explicit empty `overlayLayers` array stays empty. The Brush Showcase project deliberately clears the branding layer and authors 16 timed title/caption text layers instead (see `docs/specs/brush-showcase.md`). Layers remain editable per sequence in the Animation Studio **2D Overlays (Image / Video / Text)** section (including a Blend Mode combo for Image/Video/Text layers); the field is validated and included in the deterministic JSON/content hash.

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

## Matrix Digital Rain Sphere cinematic

`AnimationSequence::matrixSphere` is a serializable `MatrixSphereSettings`
block (`matrixSphere` JSON key) with the logical sphere/rain/glyph-shadow/
lens-flare/camera controls. `MatrixSphereRuntime` keeps the deterministic CPU
stream table (rebuilt only on content-hash change); the GPU renderer expands
every glyph billboard from that stream SSBO and absolute time, renders the
pure analytic SDF shell and posts the sphere-sourced lens flare through
`PostProcessRenderer`. The `Matrix Sphere` Animation Property Registry
category exposes `matrixSphere.*` tracks (including all exact `glyphShadow*`
and `lensFlare*` parameter names); tracks merge over the sequence block via
`AnimationStudioController::syncMatrixSphereRuntime`.

`VULKAN_ANIMATION_AUTOTEST=matrix_sphere` (alias `matrix-sphere`) requests
`assets/scenes/matrix-sphere.vkscene`, builds the 4.0 s / 30 FPS / 120-frame /
1280×720 project **Matrix Digital Rain Sphere** (default transparent WebM
branding-banner `overlayLayers`, audio disabled, subtle Catmull-Rom orbit/push-in
camera tracks, constant property tracks for every Matrix control), saves
`assets/animations/matrix_sphere.vkanim` (`VULKAN_ANIMATION_PROJECT_OUTPUT`
overrides), renders through the existing offline capture/encoder path in
Maximum quality and exits. All effects are
evaluated from absolute animation time and camera state: direct seek equals
sequential playback, with no wall-clock or accumulated-state dependence.
`scripts/render_cinematics.sh matrix_sphere` writes the final MP4/project
copies under `output/animations/` and inspection frames under
`logs/matrix-sphere/frames/`.

## Tests

`scripts/test_animation_studio.sh` runs:

- `animation_clock_test`, `animation_project_test` (326 checks, including
  transparent WebM branding-banner overlay defaults, legacy default MP4
  auto-migration, optional chroma-key validation/round-trip/hash, canonical
  `.vkscene` scene-reference/sourceScene sync and `assets/animations` project
  paths), `animation_offline_test` (173 checks: manifest v2 identity/
  checksums, missing/corrupt/truncated frame recovery, temp-manifest recovery,
  mismatch explanation, MP4-only re-encode classification, stale-temp cleanup
  and restart discard) and `animation_overlay_test` (51 checks with FFmpeg, 35
  without: transparent VP9-alpha WebM animated video banner decoded via
  `libvpx-vp9`, optional chroma-key removal/spill suppression for green-screen
  layers, 4 s loop wrap, logo/text compositing, opacity blending and layer
  ordering);
- `animation_command_test` (367 checks): command serialization/validation/
  registry/migration, log ordering/dependencies, runtime lifecycle/once-only/
  seek/undo/redo/failure/recording/bridge idempotency/seeds, complete brush
  snapshots and replay, track extrapolation/constraints, simulation
  determinism, project v2/v1 migration/assets/portable export/unknown fields/
  unsupported versions/commands/no-octree inspection, repeated CPU acceptance
  sampling, CommandManager bridge;
- `animation_weather_test` (15 checks): `WeatherSystem` fixed-step transition
  determinism, slicing independence and seeded simulation channels;
- with `--gpu` in Maximum graphics mode: PNG/EXR/MP4/crossfade/motion/resume
  tests plus ESC cancellation, new-process restart resume, missing/corrupted
  frame recovery, identity mismatch + confirmed fresh restart, interrupted MP4
  encode + MP4-only re-encode, batch interruption/resume skipping completed
  sequences, deterministic temporal/particle/crossfade resume comparisons, a
  default-Main assertion that smoke/bullet/droplets stay off, the `sequences`
  acceptance mode creating Bullet Animation + Particle Physics preset sequences
  and batch-rendering distinct local-timeline MP4s, and the `vkanim` acceptance
  mode loading a `.vkanim` recipe/command project into a clean process,
  rebuilding, rendering a 3-frame H.264 MP4 twice and comparing decoded frames
  within tolerance, with logs/captures under `logs/animation-studio/`.

## Earth body reference (`earthBody`)

Optional top-level block written only when `EarthBodyReference::enabled` is
true: `version` (1), `enabled`, `body` (`"earth"`), `persistentBodyId`
(`"earth"`), `radiusMeters` (6,371,000), terrain seed/relief scales,
global/regional/local/maximum LOD cell sizes and region radii,
`requireCameraVicinityRefinement`, `baseOrientation` (`[w,x,y,z]`),
`rotationAngleRad`, `rotationRateRadPerSec`, `destinationCoordinate` and
`startCoordinate` (geodetic lat/lon/elevation/planetRadius). TASK 04 adds an
optional `atmosphere` sub-object written only when non-default:
`density`, `visibilityKm`, `cloudCoverageScale`,
`cloudAltitudeOffsetMeters`, `cloudDensityScale`, `weatherState` (0..7 Earth
weather state coordinate). Default documents without it remain byte-compatible
and old documents without it load unchanged. Generated octree nodes, SDF
corners, global map pixels, chunk payloads, residency records, GPU buffers and
generated cloud volumes/caches/atmosphere LUTs are never serialized; `readJson`
rejects such geometry/volume/cache keys (`cloudVolume`, `cloudCache`,
`atmosphereCache`, `atmosphereLut`, `cloudBuffer`, ...).
`EarthBodyReference::orientationAtTime` / `bodyStateAtTime` evaluate the
rotation state deterministically, and direct seek equals sequential playback
for the shared `AnimationSequence::planetaryTrajectory`. Earth atmosphere,
cloud and camera-altitude animation properties (`earth.*`) are ordinary
keyframed tracks; evaluating the same timestamp yields the same
`EarthAtmosphereOverrides`/`EarthAtmosphereFrame` state and direct frame
seeking equals sequential playback.
