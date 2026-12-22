# `src/app/controllers/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `AgentContext.hpp` | `Brush3dManager`, `BrushEntry`, `Camera`, `MaterialMixLibrary`, `SceneRenderer`, `SceneServer`, `Settings`, `World`, `AgentRenderRequest`, `AgentRenderResult`, `TestShape`, `AgentContext` (includes `surfaceEffectStoreDocument` callback used by `scene.save` to embed the V8 surface-effect store and `AnimationEditorApi* animationEditor` bridge pointer) |
| `AgentController.hpp` | `SceneServer`, `AgentRenderRequest`, `AgentRenderResult`, `AgentController`, `AgentResult`, `AgentTask`, `AgentBrushTask` |
| `AgentJsonHelpers.hpp` | `BrushEntry`, `Layer`, `SceneRenderer` |
| `AnimationEngineSnapshot.hpp` | `AnimationEngineSnapshot` (`capture(MyApp&)`, `restore(MyApp&)`, `valid()`; includes SDF smoke/bullet effect config) |
| `AnimationAppSceneHost.hpp` | `AnimationAppSceneHost` (`AnimationSceneHost` adapter over `MyApp`; stable-id brush records, live environment/camera/render/simulation application, logical hash/sidecar) |
| `AnimationStudioController.hpp` | `AnimationStudioController` (project/clock/registry, command runtime + scene host, deterministic rebuild/seek/undo/redo/validate/portable export, preview/offline render state machine, per-sequence MP4 export/batch and Bullet/Particle effect presets; see `src/app/API.md`) |
| `HumanCharacterStudioController.hpp` | `HumanCharacterStudioController` (`configure(document)`, `clear()`, `configured()`, `configuredDocument()`, `character()`, `geometryLibrary()`, `definition()`, `bodies()`, `diagnostics()`, `applyAnimationValues(values)`, `update(sceneTimeSeconds)`, `setRegionVisible(region,visible)`, `isRegionVisible(region)`, `currentPropertyValue(id,out)`, `jawOpen()`, `leftEyeBlink()`, `rightEyeBlink()`, `breathing()`) |
| `BrickTextRuntime.hpp` | `BrickTextRuntime` (configurable "v0.5.0" brick-cell layout; `configure`, `update(time)`, `bodies()`, `planes()`, `brickCount()`, `mortarCount()`, `visibleBricks()`, `visibleMortar()`, `finishTime()`, `error()`; emits up to 140 `DynamicSdfBodyGpu` records) |
| `ProceduralBiomeTextRuntime.hpp` | `ProceduralBiomeTextRuntime` (`biomeBaseMaterials()`, `biomeName(index)`, `initialize(state)`, `apply(time,state)`, `bandAt(index,time)` → `Band{start,end,intensity,amount}`, 8 natural biomes) |
| `BenchCameraController.hpp` | `Camera`, `BenchCameraController`, `Path` |
| `BlenderExportController.hpp` | `LocalScene`, `BlenderExportController` |
| `BrushHistoryEvent.hpp` | `BrushHistoryEvent` |
| `BrushMaterialSync.hpp` | `MaterialManager`, `SceneRenderer`, `VulkanApp`, `BrushMaterialSync` |
| `BrushPreviewController.hpp` | `Brush3dManager`, `SceneRenderer`, `VulkanApp`, `BrushPreviewController` |
| `BrushSdfFactory.hpp` | Free functions/constants in header |
| `BrushUndoHistory.hpp` | `Octree`, `BrushUndoHistory` |
| `CommandLine.hpp` | `CommandLineOptions` |
| `DropletController.hpp` | `DropletRenderer`, `ParticlePhysicsSim`, `Settings`, `VulkanApp`, `World`, `DropletController` (`dispatch(..., simulate=true)`, `resetForDeterministicRender`, `advanceOfflineSimulation`, `spawnCenter()`) |
| `FoliageLayerRange.hpp` | `FoliageLayerRange` |
| `GpuProfiler.hpp` | `VulkanApp`, `GpuProfiler`, `Times` (split `octreeSolidShade` / `octreeWaterShade` from slots 4/5 and 6/7; slots 14/15 remain retired) |
| `LayerBrushHistory.hpp` | `LayerBrushHistory` |
| `PendingRaymarchSamples.hpp` | `PendingRaymarchSamples` |
| `ProceduralTextureLabGpu.hpp` | `VulkanApp`, `ProceduralTextureLabGpu` |
| `RaymarchBuildResult.hpp` | `RaymarchBuildResult` |
| `RaymarchSamplesResult.hpp` | `RaymarchSamplesResult` |
| `SceneMaterialOverrides.hpp` | `VulkanApp`, `MaterialManager`, `SceneMaterialOverrides` |
| `SingleInstanceLock.hpp` | `SingleInstanceLock` |
| `VegetationSampler.hpp` | `MaterialVegetationContext`, `VegetationBucketData`, `VegetationBucket` |

### Scene save integration

`scene.save` calls `ctx_.surfaceEffectStoreDocument()` before `LocalScene::save()` so the serialized V8 `.scene` bundle includes the current `SurfaceEffectStore` JSON; if the requested path ends in `.vkscene` it instead saves the active tab's `SceneDocument` recipe (`docs/specs/scene-document.md`). `scene.load` accepts a `.vkscene` document or a legacy `.scene` bundle (restored through the scene bundle handoff).

### SDF wall destruction integration

`AnimationStudioController::addWallDestructionSequence(std::string* error)` creates a 4 s sequence with enabled `SdfWallDestructionSettings` and camera push-in tracks. `prepareOutputFrame()`, `applySequenceShot()`, `applyInteractiveState()` and `applyActiveSequenceAtTime()` call `syncWallDestructionRuntime(sequenceIndex, localTime, values)` after applying tracks; it merges `destruction.*` track values over the sequence settings and calls `MyApp::syncWallDestruction(settings, localTime)` (fixed 120 Hz steps, checkpoint seek; timeline temporal sub-samples never advance physics). `MyApp::update()` publishes the dynamic SDF snapshot via `OctreeRaymarchRenderer::uploadDynamicSdf()`. `MyApp::publishAnimationEditorRenderStatus()` maps `AnimationStudioController::diagnostics()` into `AnimationEditorRenderStatus` and calls `AnimationEditorApi::updateRenderStatus()` from `update()` and `renderOfflineFrame()`; cancel requests are consumed in `renderOfflineFrame()` and forwarded to `cancelRender()`. `VULKAN_ANIMATION_AUTOTEST=wall_destruction` requests the dedicated `wall-destruction` scene, saves the per-sequence `.vkanim` to `assets/animations/brick_wall_destruction.vkanim` by default (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides the directory; `scene.path` = `assets/scenes/wall-destruction.vkscene`), renders 120 frames at 30 FPS in Maximum quality and writes `brick_wall_destruction.mp4` under `VULKAN_ANIMATION_OUTPUT` (default `output/animations`). `AnimationStudioController::loadProject()` canonicalizes `.vkscene` scene references and syncs `sceneConfiguration.sourceScene`; `resolvedProjectScenePath(error)` resolves the referenced `assets/scenes/*.vkscene` and `requestProjectSceneLoad(error)` forwards it to `SceneManager::requestLoadFile` when the active scene differs.

### Cinematic scene runtime integration

`MyApp::syncCinematicSceneRuntime(float sceneTimeSeconds)` runs once per frame before the Lab table upload and dynamic-SDF upload using the deterministic scene clock (`deterministicSceneTime_` during offline render, `mainTime + deltaTime` interactively):

- **`brick-text-cinematic`** — configures `BrickTextRuntime` at `(0, 6.1, 0)` with 1.62 x 1.34 m cells, 0.95 m bricks and 0.58 m mortar, calls `update(sceneTimeSeconds)` and hands `bodies()` to `OctreeRaymarchRenderer::setDynamicSdfBodiesOverride()` (the dynamic brick/mortar records take precedence over the wall simulation while this scene is active). Bladed-grass `billboardScale` is saved and set to 0.9 m for the diorama, restoring the saved value when leaving the cinematic scenes.
- **`procedural-biome-text`** — lazily initializes the dedicated `biomeTextLabState_` through `ProceduralBiomeTextRuntime::initialize()`, applies the animated 8-biome composition/flow at `sceneTimeSeconds`, uploads it through `ProceduralTextureLabGpu::uploadIfChanged()` (the separate state keeps the user's Lab document untouched), and keeps `setActiveLabComposition` active for the live procedural shading path with zero SDF relief (`maxReliefMeters = 0`; the octree shade path perturbs normals from the graph height field). The state uses rotated Object mapping (`objectScale = wordWidth/256`, `objectRotationDeg = kLabObjectRotationDeg (16,-12,0)`, `mappingScale = 14`, `entry.scale = 0.30`, `noiseScale = 0.0012`) so the flat letter face samples a rich tilted slice of each 3D catalogue graph. Grass billboard scale is saved/set to 0.7 m for this scene.

`VULKAN_ANIMATION_AUTOTEST=brick_text` builds a 30 FPS / 4 s Maximum-quality project (120 frames): Catmull-Rom elevated glide camera, weather-preset cycle (Partly Cloudy → Overcast → Rain → Storm → Partly Cloudy), animated sun azimuth/elevation, wind, water wave amplitude, three cloud-tier coverage tracks plus cloud time-scale/exposure, saves `assets/animations/brick_text_v050.vkanim` (referencing `assets/scenes/brick-text-cinematic.vkscene`) and renders `brick_text_v050.mp4`. `VULKAN_ANIMATION_AUTOTEST=procedural_biomes` builds the matching 4 s hero shot (Catmull-Rom orbit/push camera and FOV/roll tracks), saves `assets/animations/procedural_biomes.vkanim` (referencing `assets/scenes/procedural-biome-text.vkscene`) and renders `procedural_biomes.mp4`. Saved projects default to `assets/animations/` (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides); rendered video and manifests default to `VULKAN_ANIMATION_OUTPUT` = `output/animations`. `VULKAN_ANIMATION_PREVIEW_FRAME=<n>` is a diagnostic override for these two modes that renders only frame `n` as a PNG sequence frame for fast visual checks.

`BrickTextRuntime`: `struct Config { text, origin, cellWidth, cellHeight, joint, brickDepth, mortarDepth, brickFrontOffset, mortarBackOffset, brickBevel, mortarBevel, startTime, rowInterval, mortarDuration, mortarSweep, brickStartOffset, brickStagger, brickDuration, brickDropHeight }`; default `"v0.5.0"` layout yields 70 cells (140 final bodies, under the 512-body dynamic SDF cap), `finishTime()` ≈ 2.83 s, and `update(t)` emits only started mortar/brick records (mortar rises/sweeps per row before bricks drop and settle left-to-right, bottom-to-top). `ProceduralBiomeTextRuntime`: `Band bandAt(uint32_t index, float timeSeconds) const` returns the animated normalized `[start,end]` region, intensity and amount; `apply()` clamps the state to 8 active entries, sets `flowTimeSeconds = t * kLabFlowTimeScale (6)`, keeps the authored natural palettes and shading-only zero relief and touches the upload revision; `initialize()` sets `entry.scale = kLabEntryScale (0.30)`, rotated Object mapping (`objectRotationDeg = (16,-12,0)`, `objectScale = wordWidth/256`, `mappingScale = 14`, `noiseScale = 0.0012`, `domainWarp = 0.05`, softness `0.02`), trims `MaterialTint`/`RealismEdgeWear` node strengths, and keeps the styled graph MaterialTint accent slot in sync with each biome palette. Bands drift smoothly (amplitudes 0.015/0.004) around their 8 centres with half-width ≈0.070 ±0.004 while keeping full word coverage; centres 0.125 apart now show distinct biomes with organic edge transitions.

### Football stadium host and offline notes

- `AnimationStudioController::applyRenderSettingsOverrides()` disables `Settings::windRaymarchEnabled` for every offline render; cloud raymarch/light steps follow explicit RenderSettings overrides or the selected quality preset, otherwise scene-authored cloud budgets remain active. Generic program `graphicsPolicy` (`droplets`, `windParticles`, `windRaymarch`, `vegetation`, `grassMode`, `displacement`, `tessellation`) and `VULKAN_TESSELLATION=0|1` are applied by `MyApp` after the headless preset, with explicit env gates winning; `MyApp::prepareLoadOptions()` warms program `proceduralMaterialBases()` and `SceneProgramScene` honors `VULKAN_SCENE_LOADED_MATERIALS`.
- Autotest/cinematic modes (`brick_text`, `procedural_biomes`, `wall_destruction`, `football_stadium`) save their `.vkanim` projects under `assets/animations/` by default (`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides) with `scene.path`/`sceneConfiguration.sourceScene` referencing `assets/scenes/<scene>.vkscene`; MP4s/manifests stay under `VULKAN_ANIMATION_OUTPUT` (`output/animations`). The Football Stadium flyby clears its sequence `overlayLayers` for a clean branding-free export (authored sky/atmosphere/clouds remain).
- `AnimationAppSceneHost::hostReset()` applies the recipe weather selection first, then explicit `initialEnvironment` blocks (`sky`, `atmosphere`, `clouds` including coverage/altitudes/`raymarchSteps`/`lightSteps`, `wind`, `water`, `sun`, `moon`, `snow`, `fog` and lights), and resolves numeric string layer ids while adding named dynamic layers idempotently. This keeps the saved `football_stadium_spring_flyby.vkanim` recipe self-contained and reproducible in a clean process.
- `OfflineFrameCapture::pollCompleted()` calls `vmaInvalidateAllocation()` on the staging allocation before CPU readback.

## Matrix Digital Rain Sphere runtime

### `MatrixSphereRuntime` (`MatrixSphereRuntime.hpp`)

- `bool configure(const SceneDocument* document)` — reads `sceneConfiguration.matrixSphere` (or defaults), clamps, generates deterministic streams and logs the configuration.
- `void clearConfiguration()`
- `void applySettings(const MatrixSphereSettings& settings, double timeSeconds)` — clamps and updates time; reconfigures streams only when the logical content hash changes.
- `void update(double timeSeconds)`
- `const MatrixSphereSettings& settings() const`, `const MatrixSphereRain& rain() const`, `double timeSeconds() const`, `bool configured() const`, `const SceneDocument* configuredDocument() const`

`AnimationStudioController::syncMatrixSphereRuntime(sequenceIndex, localTimeSeconds, values)` merges `matrixSphere.*` track values over `AnimationSequence::matrixSphere` and calls `MyApp::syncMatrixSphereRuntime(settings, localTime)`; `VULKAN_ANIMATION_AUTOTEST=matrix_sphere` builds the 4 s / 30 FPS / 1280×720 project with full editable property tracks, saves `matrix_sphere.vkanim` and drives the existing offline renderer.
