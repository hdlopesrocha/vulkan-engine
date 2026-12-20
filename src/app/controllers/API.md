# `src/app/controllers/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `AgentContext.hpp` | `Brush3dManager`, `BrushEntry`, `Camera`, `MaterialMixLibrary`, `SceneRenderer`, `SceneServer`, `Settings`, `World`, `AgentRenderRequest`, `AgentRenderResult`, `TestShape`, `AgentContext` |
| `AgentController.hpp` | `SceneServer`, `AgentRenderRequest`, `AgentRenderResult`, `AgentController`, `AgentResult`, `AgentTask`, `AgentBrushTask` |
| `AgentJsonHelpers.hpp` | `BrushEntry`, `Layer`, `SceneRenderer` |
| `AnimationEngineSnapshot.hpp` | `AnimationEngineSnapshot` (`capture(MyApp&)`, `restore(MyApp&)`, `valid()`; includes SDF smoke/bullet effect config) |
| `AnimationAppSceneHost.hpp` | `AnimationAppSceneHost` (`AnimationSceneHost` adapter over `MyApp`; stable-id brush records, live environment/camera/render/simulation application, logical hash/sidecar) |
| `AnimationStudioController.hpp` | `AnimationStudioController` (project/clock/registry, command runtime + scene host, deterministic rebuild/seek/undo/redo/validate/portable export, preview/offline render state machine, per-sequence MP4 export/batch and Bullet/Particle effect presets; see `src/app/API.md`) |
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

### SDF wall destruction integration

`AnimationStudioController::addWallDestructionSequence(std::string* error)` creates a 4 s sequence with enabled `SdfWallDestructionSettings` and camera push-in tracks. `prepareOutputFrame()`, `applySequenceShot()`, `applyInteractiveState()` and `applyActiveSequenceAtTime()` call `syncWallDestructionRuntime(sequenceIndex, localTime, values)` after applying tracks; it merges `destruction.*` track values over the sequence settings and calls `MyApp::syncWallDestruction(settings, localTime)` (fixed 120 Hz steps, checkpoint seek; timeline temporal sub-samples never advance physics). `MyApp::update()` publishes the dynamic SDF snapshot via `OctreeRaymarchRenderer::uploadDynamicSdf()`. `VULKAN_ANIMATION_AUTOTEST=wall_destruction` requests the dedicated `wall-destruction` scene, saves the per-sequence `.vkanim`, renders 120 frames at 30 FPS in Maximum quality and writes `brick_wall_destruction.mp4` under `VULKAN_ANIMATION_OUTPUT` (default `output/animations`).
