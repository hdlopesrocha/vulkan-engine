#pragma once

// Standard library includes first
#include <iostream>
#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"
#include <memory>
#include <optional>
#include <vector>
#include <algorithm>
#include <chrono>
#include <string>
#include <stdexcept>
#include <mutex>
#include <cmath>
#include <thread>
#include <filesystem>
#include <cstring>
#include <cstdlib>
#include <atomic>
#include <array>
#include <condition_variable>
#include <deque>
#include <future>
#include <unordered_set>
#include <shared_mutex>
#include <sstream>
#include <cstdint>
#include <cctype>
#include <cstdio>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vulkan/vulkan.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_vulkan.h>

#include "src/render/gpu/ubo/UniformObject.hpp"
#include "src/render/gpu/ubo/SkyUniform.hpp"
#include "src/world/weather/MoonRuntime.hpp"
#include "src/world/weather/MoonPreset.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/includes/debug/DebugMode.hpp"
#include "src/render/gpu/streaming/PublishTarget.hpp"
#include "src/render/scene/SceneRenderer.hpp"
#include "src/render/passes/brush/BrushSdfRenderer.hpp"
#include "src/render/passes/debug/DebugCubeRenderer.hpp"
#include "src/render/passes/debug/DebugSDFRenderer.hpp"
#include "src/render/passes/indirect/IndirectRenderer.hpp"
#include "src/render/passes/post/PostProcessRenderer.hpp"
#include "src/render/passes/post/PostProcessSurfaceResources.hpp"
#include "src/render/passes/volumetric/VolumetricSunlightRenderer.hpp"
#include "src/render/passes/sdf/SdfRenderer.hpp"
#include "src/render/passes/sky/SkyRenderer.hpp"
#include "src/render/passes/solid/SolidRenderer.hpp"
#include "src/render/passes/tree/TreeImpostorRenderer.hpp"
#include "src/render/passes/video/VideoRenderer.hpp"
#include "src/render/passes/water/WaterRenderer.hpp"
#include "src/render/passes/wind/WindRenderer.hpp"
#include "src/render/passes/wind/WindRaymarchRenderer.hpp"
#include "src/core/math/Math.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/render/scene/SceneDescriptorLayout.hpp"
#include "src/render/scene/SceneQueues.hpp"
#include "src/render/scene/RendererUtils.hpp"
#include "src/world/scenes/LocalScene.hpp"
#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/world/vegetation/GrassPlacement.hpp"
#include "src/geometry/octree/terrain/LandBrush.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/geometry/physics/SdfWallDestructionSimulation.hpp"
#include "src/geometry/physics/SdfMasonryWallSimulation.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/geometry/brushes/brush/SvgBrush.hpp"
#include "src/geometry/sdf/primitives/SvgPolygonDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SvgShape.hpp"
#include "src/world/scenes/export/BlenderExport.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/geometry/materials/SurfaceEffectStore.hpp"
#include "src/geometry/materials/SurfaceEffectPreset.hpp"
#include "src/geometry/materials/SurfaceEffectLabSetup.hpp"
#include "src/world/scenes/SceneMaterialGroups.hpp"
#include "src/world/scenes/SceneVegetationRules.hpp"
#include "src/core/math/NoiseFieldCpu.hpp"
#include "src/geometry/materials/MaterialMixEvaluator.hpp"
#include "src/geometry/brushes/brush/TextureMixerBrush.hpp"
#include "src/world/vegetation/MaterialVegetationContext.hpp"
#include "src/world/vegetation/VegetationDistribution.hpp"
#include "src/render/gpu/resources/MaterialMixManager.hpp"
#include "src/world/trees/LayerFoliage.hpp"
#include "src/world/scenes/RemoteScene.hpp"
#include "src/ui/widgets/SettingsWidget.hpp"
#include "src/ui/widgets/SdfCompressionWidget.hpp"
#include "src/ui/widgets/OpenWorldTerrainWidget.hpp"
#include "src/render/passes/wildlife/WildlifeRenderer.hpp"
#include "src/render/passes/insects/InsectRenderer.hpp"
#include "src/world/insects/InsectRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/worldgen/WorldGenerationCache.hpp"
#include "src/ui/widgets/HumanCharacterStudioWidget.hpp"
#include "src/ui/widgets/ClothesLabWidget.hpp"
#include "src/ui/widgets/VehicleLabWidget.hpp"
#include "src/app/controllers/VehicleLabController.hpp"
#include "src/world/vehicles/VehicleAdaptiveDetail.hpp"
#include "src/world/vehicles/VehicleStampCache.hpp"
#include "src/ui/widgets/ArchitectureLabWidget.hpp"
#include "src/ui/widgets/ReligiousLabWidget.hpp"
#include "src/ui/widgets/GardenLabWidget.hpp"
#include "src/ui/widgets/AgricultureLabWidget.hpp"
#include "src/app/controllers/CivilizationLabController.hpp"
#include "src/app/controllers/MiniaudioSpeechAudioBackend.hpp"
#include "src/app/controllers/MiniaudioMicrophoneCapture.hpp"
#include "src/render/mapping/SurfaceMappingManager.hpp"
#include "src/world/weather/AuroraType.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/SkySettings.hpp"
#include "src/world/climate/ClimateRenderSettings.hpp"
#include "src/world/weather/AtmosphereFogMap.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include "src/world/weather/document/WeatherDocumentLibrary.hpp"
#include "src/ui/widgets/weather/WeatherWidget.hpp"
#include "src/ui/widgets/weather/VolumetricLightingWidget.hpp"
#include "src/ui/widgets/PhysicsWidget.hpp"
#include "src/ui/widgets/GraphicsQualityWidget.hpp"
#include "src/ui/widgets/RenderTargetsWidget.hpp"
#include "src/ui/widgets/ImpostorWidget.hpp"
#include "src/ui/widgets/FoliageWidget.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeLightEmitter.hpp"
#include "src/world/trees/foliage/FoliageSystem.hpp"
#include "src/render/passes/foliage/FoliageRenderer.hpp"
#include "src/render/passes/vegetation/ImpostorService.hpp"
#include "src/render/gpu/resources/procedural/ProceduralMaterialGenerator.hpp"
#include "src/geometry/procedural/StadiumMaterialProfiles.hpp"
#include "src/world/scenes/StadiumWeatherControls.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/ui/widgets/textures/TextureViewerWidget.hpp"
#include "src/render/passes/video/VideoTextureService.hpp"
#include "src/ui/widgets/VideoTextureWidget.hpp"
#include "src/ui/widgets/ProceduralMaterialsWidget.hpp"
#include "src/ui/widgets/ProceduralTextureLabWidget.hpp"
#include "src/ui/widgets/CameraWidget.hpp"
#include "src/ui/widgets/AnimationStudioWidget.hpp"
#include "src/ui/input/ControllerManager.hpp"
#include "src/ui/widgets/ControllerParametersWidget.hpp"
#include "src/ui/widgets/GamepadWidget.hpp"
#include "src/ui/widgets/VulkanResourcesManagerWidget.hpp"
#include "src/ui/widgets/QueueTimelineWidget.hpp"
#include "src/ui/widgets/RaymarchWidget.hpp"
#include "src/ui/widgets/TextWidget.hpp"
#include "src/ui/widgets/GrassWidget.hpp"
#include "src/ui/widgets/StatsOverlayData.hpp"
#include "src/ui/widgets/ProfilingWidget.hpp"
#include "src/ui/widgets/StatsWidget.hpp"
#include "src/ui/widgets/TestSceneWidget.hpp"
#include "src/ui/widgets/TreeWidget.hpp"
#include "src/world/trees/TreeShapeCatalog.hpp"
#include "src/geometry/sdf/types/SdfScene.hpp"
#include "src/ui/widgets/OctreeExplorerWidget.hpp"
#include "src/ui/widgets/Brush3dWidget.hpp"
#include "src/ui/widgets/CompositeBrushWidget.hpp"
#include "src/ui/widgets/mixer/MixerWidget.hpp"
#include "src/ui/widgets/LayersWidget.hpp"
#include "src/ui/widgets/MusicWidget.hpp"
#include "src/ui/widgets/components/FilePicker.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/PaintSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/SweepSignedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/InterpolatedDistanceFunction.hpp"
#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"
#include "src/geometry/sdf/composition/CompositeBrushSdf.hpp"
#include "src/app/controllers/AgentController.hpp"
#include "src/app/controllers/BenchCameraController.hpp"
#include "src/app/controllers/BrushMaterialSync.hpp"
#include "src/app/controllers/BrushPreviewController.hpp"
#include "src/app/controllers/BrushSdfFactory.hpp"
#include "src/app/controllers/BrushUndoHistory.hpp"
#include "src/app/controllers/RendererChunkQuiescenceGate.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyCoordinator.hpp"
#include "src/app/controllers/SceneMaterialOverrides.hpp"
#include "src/app/controllers/AnimationStudioController.hpp"
#include "src/app/controllers/BrickTextRuntime.hpp"
#include "src/app/controllers/MatrixSphereRuntime.hpp"
#include "src/render/passes/matrix/MatrixSphereRenderer.hpp"
#include "src/render/passes/earth/EarthGlobeRenderer.hpp"
#include "src/world/planetary/EarthAtmosphereFrame.hpp"
#include "src/world/planetary/EarthAtmosphereOverrides.hpp"
#include "src/world/planetary/EarthWeatherState.hpp"
#include "src/world/scenes/components/EarthGlobalScene.hpp"
#include "src/app/controllers/HumanCharacterStudioController.hpp"
#include "src/app/controllers/ClothesLabController.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/world/characters/HumanAnatomyValidationProject.hpp"
#include "src/world/characters/HumanEnvironmentInteractionValidationProject.hpp"
#include "src/world/characters/HumanLocomotionValidationProject.hpp"
#include "src/world/characters/HumanSocialInteractionValidationProject.hpp"
#include "src/world/characters/HumanVoiceSpeechValidationProject.hpp"
#include "src/app/controllers/ProceduralBiomeTextRuntime.hpp"
#include "src/app/controllers/WildlifeBaselineRuntime.hpp"
#include "src/app/controllers/SdfVegetationSceneBuilder.hpp"
#include "src/app/controllers/VegetationSampler.hpp"
#include "src/app/controllers/CommandLine.hpp"
#include "src/app/controllers/BlenderExportController.hpp"
#include "src/app/controllers/DropletController.hpp"
#include "src/app/controllers/SurfaceWaterController.hpp"
#include "src/app/controllers/GpuProfiler.hpp"
#include "src/app/controllers/ProceduralTextureLabGpu.hpp"
#include "src/geometry/procedural/lab/ProceduralTextureLabState.hpp"
#include "src/geometry/procedural/lab/LabCompositionMath.hpp"
#include "src/geometry/procedural/lab/LabPreset.hpp"
#include "src/core/theme/ImGuiTheme.hpp"
#include "src/app/controllers/SingleInstanceLock.hpp"
#include "src/render/scene/SceneDebugOverlayController.hpp"
#include "src/world/scenes/LoadContext.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/MusicAudioFrame.hpp"
#include "src/world/scenes/SceneHost.hpp"
#include "src/app/scenes/SceneManager.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/app/scenes/SceneTypeRegistry.hpp"
#include "src/world/scenes/SceneWindowLayout.hpp"
#include "src/app/scenes/SceneMaterialController.hpp"
#include "src/world/scenes/GlobalTrees.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/world/scenes/PlantCache.hpp"
#include "src/world/plants/PlantFamily.hpp"
#include "src/render/passes/sceneview/SceneViewRenderer.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/geometry/octree/UniqueChangeCollector.hpp"
#include "src/geometry/octree/OctreeFile.hpp"
#include "src/core/types/BootStage.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/core/types/WaterSettings.hpp"
#include "src/core/types/BrushMap.hpp"
#include "src/app/commands/GraphicsSettingsCommand.hpp"
#include "src/core/math/WindFieldCpu.hpp"
#include "src/core/math/FbmParams.hpp"
#include "src/ui/widgets/WidgetManager.hpp"
#include "src/ui/widgets/RadialMenu.hpp"
#include "src/core/math/Camera.hpp"
#include "src/world/lighting/DirectionalLight.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/render/gpu/ubo/LightingUpload.hpp"
#include "src/core/events/EventManager.hpp"
#include "src/ui/input/KeyboardPublisher.hpp"
#include "src/ui/input/GamepadPublisher.hpp"
#include "src/ui/input/NunchukPublisher.hpp"
#include "src/ui/input/MousePublisher.hpp"
#include "src/core/events/CameraMovedEvent.hpp"
#include "src/core/events/CloseWindowEvent.hpp"
#include "src/core/events/ToggleFullscreenEvent.hpp"
#include "src/core/events/ApplyBrushToSceneEvent.hpp"
#include "src/events/animation/AnimationCommandSubmittedEvent.hpp"
#include "src/core/animation/AnimationJson.hpp"
#include "src/ui/input/SetBrushTextureEvent.hpp"
#include "src/ui/input/SetBrushControlEvent.hpp"
#include "src/ui/input/SetBrushPaintModeEvent.hpp"
#include "src/ui/input/SetBrushDragModeEvent.hpp"
#include "src/ui/input/SetBrushHSVEvent.hpp"
#include "src/ui/input/SetBrushSdfTypeEvent.hpp"
#include "src/core/events/SetLightEvent.hpp"
#include "src/ui/input/SetPageEvent.hpp"
#include "src/core/events/SetGraphicsQualityEvent.hpp"
#include "src/core/commands/CommandManager.hpp"
#include "src/app/commands/CommandRouter.hpp"
#include "src/events/app/UiThemeChangedEvent.hpp"
#include "src/events/brush/SelectBrushEvent.hpp"
#include "src/events/brush/UndoBrushEvent.hpp"
#include "src/events/camera/CameraMotionChangedEvent.hpp"
#include "src/events/camera/CameraOrbitEvent.hpp"
#include "src/events/camera/CameraPoseChangedEvent.hpp"
#include "src/events/camera/CameraZoomEvent.hpp"
#include "src/events/camera/LabCameraResetEvent.hpp"
#include "src/commands/camera/ResetLabCameraCommand.hpp"
#include "src/events/export/BlenderExportCancelRequestedEvent.hpp"
#include "src/events/export/BlenderExportRequestedEvent.hpp"
#include "src/events/lab/LabEntryAddedEvent.hpp"
#include "src/events/lab/LabEntryRemovedEvent.hpp"
#include "src/events/lab/LabEntrySelectedEvent.hpp"
#include "src/events/lab/LabPreviewModeChangedEvent.hpp"
#include "src/events/render/AmbientOcclusionChangedEvent.hpp"
#include "src/events/render/CloudsChangedEvent.hpp"
#include "src/events/render/DebugModeChangedEvent.hpp"
#include "src/events/render/DiffuseGIChangedEvent.hpp"
#include "src/events/render/DisplacementChangedEvent.hpp"
#include "src/events/render/DropletsChangedEvent.hpp"
#include "src/events/render/GrassModeChangedEvent.hpp"
#include "src/events/render/NormalMappingChangedEvent.hpp"
#include "src/events/render/RayMarchingChangedEvent.hpp"
#include "src/events/render/ReflectionsChangedEvent.hpp"
#include "src/events/render/RefractionsChangedEvent.hpp"
#include "src/events/render/RoughnessChangedEvent.hpp"
#include "src/events/render/SettingsResetEvent.hpp"
#include "src/events/render/ShadowsChangedEvent.hpp"
#include "src/events/render/TessellationChangedEvent.hpp"
#include "src/events/render/TextureArraySizeChangedEvent.hpp"
#include "src/events/render/VegetationRenderScaleChangedEvent.hpp"
#include "src/events/render/WindParticlesChangedEvent.hpp"
#include "src/events/render/WindRaymarchChangedEvent.hpp"
#include "src/events/scene/ActiveTestTextConfigChangedEvent.hpp"
#include "src/events/scene/ActiveTreeParamsChangedEvent.hpp"
#include "src/events/scene/CloseSceneTabEvent.hpp"
#include "src/events/scene/GenerateSceneEvent.hpp"
#include "src/events/scene/LoadSceneFileEvent.hpp"
#include "src/events/scene/OpenSceneTabEvent.hpp"
#include "src/events/scene/RequestTestShapeEvent.hpp"
#include "src/events/scene/ResetActiveCameraEvent.hpp"
#include "src/events/scene/SelectTestShapeEvent.hpp"
#include "src/events/scene/SwitchSceneTabEvent.hpp"
#include "src/events/scene/TestMaterialBrushesChangedEvent.hpp"
#include "src/events/world/LayerAddedEvent.hpp"
#include "src/events/world/LayerRemovedEvent.hpp"
#include "src/events/world/LayerRenamedEvent.hpp"
#include "src/events/world/LayerRendererChangedEvent.hpp"
#include "src/events/world/LayerRepopulationRequestedEvent.hpp"
#include "src/events/world/LayerSelectedEvent.hpp"
#include "src/events/world/LayerVisibilityChangedEvent.hpp"
#include "src/events/world/SeasonChangedEvent.hpp"
#include "src/events/world/TimeOfDayChangedEvent.hpp"
#include "src/events/world/WeatherEnabledChangedEvent.hpp"
#include "src/events/world/WeatherPresetChangedEvent.hpp"
#include "src/commands/app/CloseWindowCommand.hpp"
#include "src/commands/app/SetUiThemeCommand.hpp"
#include "src/commands/app/ToggleFullscreenCommand.hpp"
#include "src/commands/brush/ApplyBrushCommand.hpp"
#include "src/commands/brush/SelectBrushCommand.hpp"
#include "src/commands/brush/SetBrushControlModeCommand.hpp"
#include "src/commands/brush/SetBrushDragModeCommand.hpp"
#include "src/commands/brush/SetBrushHSVCommand.hpp"
#include "src/commands/brush/SetBrushPaintModeCommand.hpp"
#include "src/commands/brush/SetBrushSdfTypeCommand.hpp"
#include "src/commands/brush/SetBrushTextureCommand.hpp"
#include "src/commands/brush/SetPageCommand.hpp"
#include "src/commands/brush/UndoBrushCommand.hpp"
#include "src/commands/camera/OrbitCameraCommand.hpp"
#include "src/commands/camera/RotateCameraCommand.hpp"
#include "src/commands/camera/SetCameraMotionCommand.hpp"
#include "src/commands/camera/SetCameraPoseCommand.hpp"
#include "src/commands/camera/TranslateCameraCommand.hpp"
#include "src/commands/camera/ZoomCameraCommand.hpp"
#include "src/commands/export/CancelBlenderExportCommand.hpp"
#include "src/commands/export/StartBlenderExportCommand.hpp"
#include "src/commands/lab/AddLabEntryCommand.hpp"
#include "src/commands/lab/RemoveLabEntryCommand.hpp"
#include "src/commands/lab/SelectLabEntryCommand.hpp"
#include "src/commands/lab/SetLabPreviewModeCommand.hpp"
#include "src/commands/render/ApplyGraphicsQualityCommand.hpp"
#include "src/commands/render/ResetSettingsCommand.hpp"
#include "src/commands/render/SetAmbientOcclusionCommand.hpp"
#include "src/commands/render/SetCloudsCommand.hpp"
#include "src/commands/render/SetDebugModeCommand.hpp"
#include "src/commands/render/SetDiffuseGICommand.hpp"
#include "src/commands/render/SetDisplacementCommand.hpp"
#include "src/commands/render/SetDropletsCommand.hpp"
#include "src/commands/render/SetGrassModeCommand.hpp"
#include "src/commands/render/SetNormalMappingCommand.hpp"
#include "src/commands/render/SetRayMarchingCommand.hpp"
#include "src/commands/render/SetReflectionsCommand.hpp"
#include "src/commands/render/SetRefractionsCommand.hpp"
#include "src/commands/render/SetRoughnessCommand.hpp"
#include "src/commands/render/SetShadowsCommand.hpp"
#include "src/commands/render/SetTessellationCommand.hpp"
#include "src/commands/render/SetTextureArraySizeCommand.hpp"
#include "src/commands/render/SetVegetationRenderScaleCommand.hpp"
#include "src/commands/render/SetWindParticlesCommand.hpp"
#include "src/commands/render/SetWindRaymarchCommand.hpp"
#include "src/commands/scene/CloseSceneTabCommand.hpp"
#include "src/commands/scene/GenerateSceneCommand.hpp"
#include "src/commands/scene/LoadSceneFileCommand.hpp"
#include "src/commands/scene/OpenSceneTabCommand.hpp"
#include "src/commands/scene/RequestTestShapeCommand.hpp"
#include "src/commands/scene/ResetActiveCameraCommand.hpp"
#include "src/commands/scene/SelectTestShapeCommand.hpp"
#include "src/commands/scene/SetActiveTestTextConfigCommand.hpp"
#include "src/commands/scene/SetActiveTreeParamsCommand.hpp"
#include "src/commands/scene/SetTestMaterialBrushesCommand.hpp"
#include "src/commands/scene/SwitchSceneTabCommand.hpp"
#include "src/commands/world/AddLayerCommand.hpp"
#include "src/commands/world/RemoveLayerCommand.hpp"
#include "src/commands/world/RenameLayerCommand.hpp"
#include "src/commands/world/RepopulateLayerCommand.hpp"
#include "src/commands/world/SelectLayerCommand.hpp"
#include "src/commands/world/SetLayerRendererCommand.hpp"
#include "src/commands/world/SetLayerVisibilityCommand.hpp"
#include "src/commands/world/SetLightAngleCommand.hpp"
#include "src/commands/world/SetSeasonCommand.hpp"
#include "src/commands/world/SetTimeOfDayCommand.hpp"
#include "src/commands/world/SetWeatherEnabledCommand.hpp"
#include "src/commands/world/SetWeatherPresetCommand.hpp"
#include "src/ui/widgets/RadialMenuHandler.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"
#include "src/render/gpu/resources/MaterialManager.hpp"
#include "src/render/scene/world/World.hpp"
#include "src/render/scene/DescriptorWriter.hpp"
#include "src/render/passes/octree/OctreeTopologyCompute.hpp"
#include "src/render/passes/wind/ParticlePhysicsSim.hpp"
#include "src/server/AnimationEditorApi.hpp"
#include "src/server/SceneServer.hpp"
#include "src/server/AgentApi.hpp"
#include "src/render/passes/water/DropletRenderer.hpp"
#include "src/geometry/octree/topology/OctreeTopologyTypes.hpp"
#include "src/geometry/octree/ThreadPool.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/app/controllers/FoliageLayerRange.hpp"
#include "src/app/controllers/PendingRaymarchSamples.hpp"
#include "src/app/controllers/RaymarchBuildResult.hpp"
#include "src/app/controllers/RaymarchSamplesResult.hpp"
#include "src/world/scenes/LandmarkLayer.hpp"
#include "src/render/passes/sceneview/SceneViewState.hpp"

// Helpers used by inline members below; definitions live in src/app/MyApp.cpp.
void playSetupAlert(const char* name);
double percentile(std::vector<double> values, double p);

class SceneDocument;

class WildlifeGroundProvider;
class HeightFunction;

class MyApp : public VulkanApp, public IEventHandler, public scene::SceneHost {
public:
    // ── S1 staged bring-up ────────────────────────────────────────────────
    // setupStep() advances exactly one entry per frame. Long steps start
    // asynchronous work (texture decode/upload, the four renderer groups) and
    // return; the matching Poll step is retried until the futures are ready.
    BootStage bootStage = BootStage::Env;
    bool setupDiag_ = false;
    std::chrono::steady_clock::time_point setupDiagLast_{};
    std::chrono::steady_clock::time_point bootStart_{};
    // Async texture load started by setupTexturesBegin(). The future returns
    // the number of loaded layers; it is polled, never waited on, by the boot
    // loop so the window keeps presenting frames while 5*N maps decode/upload.
    std::future<size_t> textureLoadFuture_;
    std::vector<TextureTriple> textureTriplesForLoad_;
    uint32_t textureLayerCount_ = 0;
    // Set by abortSetup() so a Quit during the texture stage stops starting new
    // decode batches/uploads; the worker returns the layers completed so far.
    std::atomic<bool> textureLoadCancel_{false};

    // ── Scene documents/content build ────────────────────────────────────
    // SceneManager owns the tabs, their worlds/cameras and the background
    // content thread. The app keeps only the GPU-side streaming counters and
    // mirrors the active tab into `world`/`camera` for the existing render
    // path.
    std::atomic<bool> contentStreaming_{false};
    std::atomic<bool> sceneDispatchRunning_{false};
    std::atomic<uint32_t> contentChunksExpected_{0};
    Settings settings;
    // Complete active `.vksettings` document loaded at boot (directories,
    // defaults, graphics mode and every Settings field).
    SettingsDocument activeSettingsDocument_;
    // Last grass mode applied to the renderers; the mode selector only
    // pushes on change so the Grass/Impostors widget toggles are not
    // overridden every frame.
    Settings::GrassMode appliedGrassMode = Settings::GrassMode::None;
    SceneRenderer * sceneRenderer = nullptr;
    // Octree SDF raymarch table (the ONLY terrain geometry path). Rebuilt on
    // a debounce when the layered scene changes and uploaded into the current
    // frame slot on revision change.
    OctreeRaymarchTable raymarchTable_;
    // Worker-side ping-pong table. The render thread never touches this while
    // a build future is in flight; the completed build is swapped into
    // raymarchTable_ at the frame boundary, so the old table's capacity is
    // reused by the next build.
    OctreeRaymarchTable raymarchBuildTable_;
    uint64_t raymarchTableVersion_ = 0;
    // Live compressed SDF GPU table: packed from the active scene's validated
    // compressed layer documents + current raymarch root order, uploaded into
    // OctreeRaymarchRenderer set 2 binding 2. The original node table remains
    // the acceleration/material/fallback source.
    std::vector<uint32_t> compressedGpuWords_;
    uint64_t compressedGpuTableVersion_ = 0;
    uint64_t compressedPackedKey_ = 0;
    bool compressedPacked_ = false;
    bool sdfCompressionEnvApplied_ = false;

    // One immutable bucket payload. Kept behind a shared_ptr so the published
    // set can be captured by a worker and merged without copying the 400k
    // sample vectors; a merge only copies the bucket records (shared_ptr).
    using VegetationBucketData = app::VegetationBucketData;
    using VegetationBucket = app::VegetationBucket;
    using RaymarchBuildResult = app::RaymarchBuildResult;
    using RaymarchSamplesResult = app::RaymarchSamplesResult;
    using PendingRaymarchSamples = app::PendingRaymarchSamples;
    std::future<RaymarchBuildResult> raymarchBuildFuture_;
    // Stage 2: grass sampling runs after the table revision is already
    // published/uploaded, so the terrain does not wait ~2 s for 404k samples.
    // At most one sampling job runs; a newer table replaces the pending job.
    std::future<RaymarchSamplesResult> raymarchSamplesFuture_;
    std::unique_ptr<PendingRaymarchSamples> raymarchPendingSamples_;
    uint64_t raymarchBuildGeneration_ = 0;
    uint64_t raymarchBuildContentEpoch_ = 0;
    const Scene* raymarchBuildScene_ = nullptr;
    // Phase 5 production gate provider and host coordination state.
    std::unique_ptr<app::RendererChunkQuiescenceGate> chunkResidencyGate_;
    std::unique_ptr<ProgressiveResidencyCoordinator>
        progressiveResidencyCoordinator_;
    std::uint64_t progressiveResidencyBindingSerial_ = 0u;
    bool progressiveGpuLastValid_ = false;
    bool progressiveGpuTestBootstrapped_ = false;
    ProgressiveVersion progressiveGpuLastVersion_{};
    ProgressiveSourceIdentity progressiveGpuLastSource_{};
    struct ProgressiveGpuTestStep {
        std::int32_t layerId = -1;
        std::vector<std::uint8_t> path;
        std::uint64_t treeGeneration = 0u;
    };
    struct ProgressiveGpuTestStageLog {
        std::size_t count = 0u;
        std::string name;
    };
    ProgressiveRepresentationController progressiveGpuTestController_;
    std::vector<ProgressiveGpuTestStep> progressiveGpuTestSteps_;
    std::vector<ProgressiveGpuTestStageLog> progressiveGpuTestStages_;
    ProgressiveSourceIdentity progressiveGpuTestSource_{};
    std::size_t progressiveGpuTestNextStep_ = 0u;
    std::size_t progressiveGpuTestPublishedStep_ = 0u;
    std::size_t progressiveGpuTestTargetStep_ = 0u;
    std::string progressiveGpuTestTargetName_;
    bool progressiveGpuTestDriverReady_ = false;
    bool progressiveGpuTestInvalidated_ = false;
    // Task G production GPU benchmark gate: after the requested progressive
    // stage is published (or immediately in full-table mode), skip warmup
    // frames so every slot has rebounded, then accumulate production
    // GpuProfiler timestamps for exactly the requested steady-state window.
    std::size_t progressiveGpuTestPublishChunk_ = 0u;
    std::size_t progressiveGpuTestInvalidateCycles_ = 0u;
    std::size_t progressiveGpuTestInvalidationsDone_ = 0u;
    bool progressiveGpuBenchRequested_ = false;
    bool taskHFrameTrace_ = false;
    uint64_t progressiveGpuBenchTargetFrames_ = 0u;
    uint64_t progressiveGpuBenchWarmupFrames_ = 8u;
    uint64_t progressiveGpuBenchWarmupSeen_ = 0u;
    uint64_t progressiveGpuBenchFramesSeen_ = 0u;
    bool progressiveGpuBenchStageReady_ = false;
    bool progressiveGpuBenchCompleted_ = false;
    double progressiveGpuBenchSumGpu_ = 0.0;
    double progressiveGpuBenchSumTraversal_ = 0.0;
    double progressiveGpuBenchSumSolidShade_ = 0.0;
    double progressiveGpuBenchSumWaterShade_ = 0.0;
    double progressiveGpuBenchSumPost_ = 0.0;
    double progressiveGpuBenchSumSky_ = 0.0;
    double progressiveGpuBenchSumSolid_ = 0.0;
    double progressiveGpuBenchSumWater_ = 0.0;
    double progressiveGpuBenchSumCpuUpdate_ = 0.0;
    double progressiveGpuBenchSumCpuRecord_ = 0.0;
    std::vector<double> progressiveGpuBenchGpuSamples_;
    std::vector<double> progressiveGpuBenchTraversalSamples_;
    std::vector<double> progressiveGpuBenchSolidShadeSamples_;
    std::vector<double> progressiveGpuBenchWaterShadeSamples_;
    LocalScene* coordinatedResidencyScene_ = nullptr;
    ChunkResidencyManager* coordinatedResidencyManager_ = nullptr;
    std::atomic<std::uint32_t> layerDispatchInFlight_{0};
    std::atomic<bool> residencyInvalidationPending_{false};
    std::mutex residencyInvalidationMutex_;
    struct PendingChunkInvalidation {
        ChunkKey key;
        glm::vec3 cubeMin{0.0f};
        float cubeLength = 0.0f;
        bool hasBounds = false;
        bool clearCollector = true;
    };
    std::vector<PendingChunkInvalidation> residencyPendingInvalidations_;
    bool residencyGateBindingLogged_ = false;
    // Explicit opt-in runtime validation probe (VULKAN_RESIDENCY_TEST).
    bool runtimeResidencyProbeEnabled_ = false;
    int runtimeResidencyPhase_ = 0;
    int runtimeResidencyCycles_ = 0;
    std::uint64_t runtimeResidencyRequestId_ = 0;
    std::uint64_t runtimeResidencyTableVersion_ = 0;
    std::vector<ChunkKey> runtimeResidencyKeys_;
    std::string runtimeResidencyDir_;
    std::future<void> runtimeResidencyCaptureFuture_;
    bool runtimeResidencyCaptureOk_ = false;
    void pumpChunkResidencyRuntimeValidation();
    bool startRuntimeResidencyCapture(const std::string& name);
    // Immutable published sample set: the worker captures this snapshot and
    // returns a merged set; publish only swaps the shared_ptr.
    std::shared_ptr<const std::vector<VegetationBucket>> raymarchSamples_;
    bool raymarchSamplesPublished_ = false;
    size_t raymarchSampleTotal_ = 0;
    size_t raymarchGrassPatches_ = 0;
    size_t raymarchSampledPatches_ = 0;
    // SDF-repetition vegetation scene cache: grass patches from the raymarch
    // samples and leaf clusters from the tree/foliage layers + authored
    // canopies are rebuilt only when their inputs change, then merged into
    // SdfRenderer::setVegetationScene().
    sdf_gpu::SdfScene sdfGrassScene_;
    sdf_gpu::SdfScene sdfLeafScene_;
    sdf_gpu::SdfScene sdfPitchScene_;
    uint64_t sdfGrassSceneSig_ = 0;
    uint64_t sdfLeafSceneSig_ = 0;
    uint64_t sdfPitchSceneSig_ = 0;
    uint64_t sdfVegSettingsSig_ = 0;
    bool sdfGrassSceneBuilt_ = false;
    bool sdfLeafSceneBuilt_ = false;
    bool sdfPitchSceneBuilt_ = false;
    bool sdfVegSceneUploaded_ = false;
    bool sdfLeavesActive_ = false;
    float sdfVegLastBuildMs_ = 0.0f;
    size_t sdfVegLastInstances_ = 0;
    // Dirty layer/AABB recorded at the paint funnel and consumed by the next
    // table build. Multiple layers (or a whole-layer edit such as undo/live
    // terrain expansion) coalesce into an invalid/wholeLayer region.
    RaymarchDirtyRegion raymarchDirtyRegion_;
    // True when the next build must walk every layer (initial build, scene
    // load, layer-list change, or two layers edited before one revision).
    bool raymarchFullRebuild_ = true;
    // Accumulated cloud wind displacement (world metres): integrated on the
    // host from the shared wind field's ambient fBm velocity so the cloud
    // pattern travels with the wind (SkyUniform::cloudWindDrift).
    glm::vec2 cloudWindDrift_{0.0f};
    // Accumulated ground-dust wind displacement (world metres) from the same
    // shared wind field, scaled by DustSettings::windResponse and uploaded as
    // SkyUniform::dustWind.xy.
    glm::vec2 dustWindDrift_{0.0f};
    uint64_t raymarchLayerSignature_ = 0;
    bool raymarchSignaturePrimed_ = false;
    bool raymarchDirty_ = false;
    float raymarchDirtyTime_ = 0.0f;
    // First-build grace: when the app-global forest is still generating or
    // waiting for its main-thread publish, a table built now would be
    // terrain-only and immediately rebuilt when the trees attach. Wait up to
    // 3 s for the publish so the first full revision is the only one.
    float raymarchFirstBuildWait_ = 0.0f;
    // Per-layer real/impostor hand-off state (myApp::updateTreeRealLayer).
    // Keyed by Layer::Id; only layers carrying a baked impostor have an entry.
    std::unordered_map<Layer::Id, bool> impostorRealVisible_;
    uint64_t foliageAssetSignature_ = 0;
    bool foliageSettingsDirty_ = true;
    using FoliageLayerRange = app::FoliageLayerRange;
    // Per-layer card ranges in the flat FoliageRenderer instance buffer, in
    // scene layer order. The forest is appended last, so a hidden tail can be
    // removed with one visible-instance count.
    std::vector<FoliageLayerRange> foliageLayerRanges_;
    // Scene render queues are owned by the generic VulkanApp framework via its
    // SceneQueues member (forward-declared, created and configured below in
    // setup()). MyApp no longer duplicates them; the getXxxQueue() forwarders on
    // VulkanApp delegate to SceneQueues, keeping this class free of scene-staging
    // boilerplate.
    World * world = nullptr;
    // Remote scene (rendering the chunk-streaming server). Set at startup:
    // MyApp tries the WebSocket first and falls back to the local octrees
    // when it is unreachable. Owned here; World::activeScene() decides which
    // scene the renderer consumes.
    std::unique_ptr<RemoteScene> remoteScene;
    bool useRemote = false;
    // "host:port" of the chunk server. Overridable via --remote=HOST:PORT,
    // env VULKAN_REMOTE=HOST:PORT; --local (or VULKAN_REMOTE=off) skips the
    // connection attempt entirely.
    std::string remoteEndpoint = "127.0.0.1:8080";
    bool remoteDisabled = false;
    std::shared_ptr<Brush3dWidget> brush3dWidget;
    std::shared_ptr<CompositeBrushWidget> compositeBrushWidget;
    std::shared_ptr<MixerWidget> mixerWidget;
    // Shared brush entries edited by Brush3dWidget (owned by MyApp)
    Brush3dManager brushManager;
    app::BrushMaterialSync brushMaterialSync_;
    app::BrushPreviewController brushPreview_;
    // Cached sweep start position so applyBrushToScene uses the same pair as the preview
    glm::vec3 cachedSweepStart = glm::vec3(0.0f);
    // Same, for the interpolation target's independent sweep trail.
    glm::vec3 cachedTargetSweepStart_ = glm::vec3(0.0f);
    // Compiled recursive composition, cached by the CPU model's revision.
    // Rebuilt and re-uploaded only when the authoritative composition changes.

    // ── Brush undo history (per layer) ─────────────────────────────────────
    // The layer's octree is a pure result of its base scene plus the brushes
    // applied to it. We keep one compressed snapshot of that base (taken
    // before the first brush on the layer) and the ordered brush events. Undo
    // restores the base and replays the remaining events, so overlapping
    // add/remove/paint strokes are reproduced exactly instead of trying to
    // invert a non-invertible SDF edit.
    app::BrushUndoHistory brushUndo_;
    bool undoReplaying = false;
    bool undoKeyWasDown = false;
    // Timestamp slots (12 intervals x 2). Owner CB in brackets; each CB
    // resets only its own slots so cross-queue reset/write races stay
    // impossible:
    //   0/1 .. 4/5 spare (legacy shadow/cull/brush; written by no pass)
    //   6/7 depth prepass [solid]   8/9 sky [solid]   10/11 solid draw [solid]
    //   12/13 vegetation [veg]      14/15 water [water]
    //   16/17 postprocess [main]    18/19 imgui [main]
    //   20/21 RT dispatch [water]   22/23 SDF engine [sdf]
    app::GpuProfiler profiler_;
    bool profilingEnabled = true;
    // SDF march counters (opt-in, set=1 binding 10): fragment atomics gated by
    // SdfRenderer::setProfileCounters; read back with a 3-frame slot latency.
    bool sdfProfilingEnabled_ = false;
#ifdef DEBUG
    uint32_t vramWatchdogCounter_ = 0;
#endif
    UniformObject uboStatic = {};
    // H8 (perf report 22): equirect sky cache. The offscreen sky is
    // view-independent (SkyRendererEquirect.frag reads only SkyUniform + light
    // direction/elevation), so it is re-rendered only when those inputs
    // change; otherwise the previous frame's image stays valid and the task
    // submits nothing, advancing tlSky with a host signal instead. Force the
    // first N frames (the offscreen target is empty until then) and any
    // swapchain-resize recreation.
    static constexpr uint32_t SKY_CACHE_WARMUP = 3; // frames in flight
    // The signature covers every SkySettings / CloudSettings input the
    // equirect probe reads (incl. night colours, the star photo, the moon,
    // the aurora block and the sun colour/intensity) plus the quantised cloud
    // clock. 128 floats with the unused tail zeroed.
    static constexpr size_t SKY_SIG_SIZE = 192;
    uint32_t skyRenderRuns = 0;          // frames actually rendered so far
    // Consecutive frames still to render after a signature change: the
    // equirect probe is a ring of SKY_FRAMES targets, so every slot must be
    // refreshed before the cache is considered current again.
    uint32_t skySigWarmupLeft = 0;
    float skySig[SKY_SIG_SIZE] = {};     // last rendered input signature (sky + clouds + quantized time)
    bool skySigValid = false;            // skySig holds a rendered frame's values
    // Steady-state elision counters for the bbox/SDF async passes. Their
    // offscreen targets are recreated on resize, so the warmup counts must
    // restart whenever the swapchain/render extent changes; otherwise an
    // elided pass leaves freshly allocated targets undefined while the
    // composite still samples them.
    uint32_t bboxWarmupRuns_ = 0;
    bool bboxPrevEnabled_ = false;
    uint32_t sdfWarmupRuns_ = 0;
    bool sdfPrevIdle_ = false;
    // Guards skySig/skySigValid/skyRenderRuns: the render task commits them
    // from a worker thread after its command buffer begins (see below).
    std::mutex skySigMutex;
    std::shared_ptr<SettingsWidget> settingsWidget;
    std::shared_ptr<SdfCompressionWidget> sdfCompressionWidget;
    std::shared_ptr<HumanCharacterStudioWidget> humanCharacterStudioWidget;
    std::shared_ptr<ClothesLabWidget> clothesLabWidget;
    std::shared_ptr<VehicleLabWidget> vehicleLabWidget;
    std::shared_ptr<ArchitectureLabWidget> architectureLabWidget;
    std::shared_ptr<ReligiousLabWidget> religiousLabWidget;
    std::shared_ptr<GardenLabWidget> gardenLabWidget;
    std::shared_ptr<AgricultureLabWidget> agricultureLabWidget;
    std::unique_ptr<MiniaudioSpeechAudioBackend> speechAudioBackend_;
    std::unique_ptr<MiniaudioMicrophoneCapture> speechMicrophoneCapture_;
    std::unique_ptr<SurfaceMappingManager> surfaceMappingManager_;
    std::shared_ptr<WeatherWidget> weatherWidget;
    std::shared_ptr<VolumetricLightingWidget> volumetricLightingWidget;
    std::shared_ptr<GraphicsQualityWidget> graphicsQualityWidget;
    std::shared_ptr<RenderTargetsWidget> renderTargetsWidget;
    std::shared_ptr<ImpostorService> impostorService;
    std::shared_ptr<ImpostorWidget> impostorWidget;
    std::shared_ptr<FoliageWidget> foliageWidget;
    std::shared_ptr<TextureViewerWidget> textureViewer;
    std::shared_ptr<ProceduralMaterialsWidget> proceduralMaterialsWidget;
    std::shared_ptr<ProceduralTextureLabWidget> proceduralTextureLabWidget;
    std::shared_ptr<CameraWidget> cameraWidget;
    ControllerManager controllerManager;
    std::shared_ptr<ControllerParametersWidget> controllerParametersWidget;
    std::shared_ptr<GamepadWidget> gamepadWidget;
    std::shared_ptr<VulkanResourcesManagerWidget> vulkanResourcesManagerWidget;
    std::shared_ptr<QueueTimelineWidget> queueTimelineWidget;
    // Generic SDF volumes UI (SDF fire is always on; anchors stream in
    // from lava chunks, so no CPU scene mirror lives here). The ray
    // marching widget covers the generic traversal plus the fire and
    // smoke shapes, which are just SDF primitives inside the renderer.
    std::shared_ptr<RaymarchWidget> raymarchWidget;
    std::shared_ptr<TextWidget> textWidget;
    std::shared_ptr<GrassWidget> grassWidget;
    std::shared_ptr<TestSceneWidget> testSceneWidget;
    // Generated-tree editor: live space-colonization parameters, applied as an
    // in-place TestScene rebuild with the camera kept where the user put it.
    std::shared_ptr<TreeWidget> treeWidget;
    // Open World-only terrain selector/parameters; availability is derived
    // from the active scene type every frame.
    std::shared_ptr<OpenWorldTerrainWidget> openWorldTerrainWidget;
    WildlifeRenderer wildlifeRenderer_;
    std::shared_ptr<const WildlifeGroundProvider> wildlifeGroundProvider_;
    std::shared_ptr<const HeightFunction> wildlifeGroundSurface_;
    // Diagnostic-only isolated-capture runtime for the
    // `wildlife-anatomy-baseline` scene (unmodified WildlifeRenderer path).
    WildlifeBaselineRuntime wildlifeBaselineRuntime_;
    std::vector<DynamicSdfBodyGpu> wildlifeRenderBodies_;
    std::shared_ptr<const WildlifeRenderSnapshot> wildlifeRuntimeSnapshot_;
    std::uint64_t wildlifeSnapshotRevision_ = 0u;
    const scene::SceneTab* wildlifeRuntimeTab_ = nullptr;
    float wildlifeStepAccumulator_ = 0.0f;
    InsectRenderer insectRenderer_;
    std::vector<DynamicSdfBodyGpu> insectRenderBodies_;
    std::shared_ptr<const InsectRenderSnapshot> insectRuntimeSnapshot_;
    std::uint64_t insectSnapshotRevision_ = 0u;
    const scene::SceneTab* insectRuntimeTab_ = nullptr;
    float insectStepAccumulator_ = 0.0f;
    std::vector<DynamicSdfBodyGpu> combinedAnimalRenderBodies_;
    // App-wide Task 27 CPU/GPU memory budget controller. Owned for the app
    // lifetime and shared with Vulkan resource accounting, every scene octree,
    // chunk residency and the geological timeline.
    MemoryBudgetController memoryBudgetController_;
    std::shared_ptr<WorldGenerationCache> worldGenerationCache_ =
        std::make_shared<WorldGenerationCache>();
    const scene::SceneTab* lastOpenWorldWidgetTab_ = nullptr;
    StatsOverlayData statsData_;
    std::shared_ptr<ProfilingWidget> profilingWidget;
    std::shared_ptr<StatsWidget> statsWidget;
    std::shared_ptr<MusicWidget> mp3Widget;
    std::shared_ptr<OctreeExplorerWidget> octreeExplorerWidget;
    std::shared_ptr<class LayersWidget> layersWidget;
    std::shared_ptr<RadialMenu> radialMenu;
    std::unique_ptr<RadialMenuHandler> radialMenuHandler;
    WidgetManager widgetManager;
    std::unique_ptr<AnimationStudioController> animationStudio_;
    std::shared_ptr<AnimationStudioWidget> animationStudioWidget_;
    // Headless deterministic Animation Studio autotest (VULKAN_ANIMATION_AUTOTEST).
    bool animationAutoTestParsed_ = false;
    bool animationAutoTestEnabled_ = false;
    bool animationAutoTestStarted_ = false;
    bool animationAutoTestPendingStart_ = false;
    bool animationAutoTestCancelDone_ = false;
    bool animationAutoTestEncodeCancelDone_ = false;
    bool animationAutoTestWallSceneRequested_ = false;
    bool animationAutoTestSimulateEsc_ = false;
    int animationAutoTestReadyFrames_ = 0;
    int animationAutoTestCancelAfter_ = -1;
    int animationAutoTestCancelSequence_ = -1;
    int animationAutoTestEncodeCancelAfter_ = -1;
    FilePicker scenePicker_{"Scene File Picker", settingsDocumentKindExtension(SettingsDocumentKind::Scene)};
    FilePicker blenderPicker_{"Blender Export Picker", ".blend"};
    char blenderExportBuf_[512] = "octree.blend";
    // Snapshot shown by the result modal (the controller clears its pending
    // status once transferred).
    blender_export::Stats blenderExportStatsCopy_;
    // Background Blender export (src/core/io/BlenderExport). The worker walks the
    // octree under shared locks; brush edits (unique lock) wait for it.
    app::BlenderExportController blenderExport_;
    uint32_t loadedTextureLayers = 0;
    // The startup texture triple list, retained so a resolution-tier change
    // can re-upload the same content (perf report 23 C1).
    std::vector<SceneTextureTriple> textureTriples_;

    // Global texture arrays and material manager (moved from SceneRenderer)
    TextureArrayManager textureArrayManager = TextureArrayManager();
    MaterialManager materialManager = MaterialManager();
    // Hierarchical material groups + two-level mixers. Built from the scene
    // material table, uploaded once through MaterialMixManager; changing a
    // mixer edits the tiny GPU tables and never rebuilds octree geometry.
    MaterialMixLibrary materialMixLibrary;
    MaterialMixManager materialMixManager;
    // GPU procedural texture generator for every source material. Procedural
    // textures are selected by the brushIndex MSB and cached in the legacy
    // mixer layers plus a small appended reserve (BrushMap offset range).
    std::unique_ptr<ProceduralMaterialGenerator> proceduralMaterials_;
    // Procedural Texture Lab document + compact GPU composition table
    // (set 0 binding 46) and scene-activation bookkeeping.
    ProceduralTextureLabState labState_;
    // Dedicated Lab composition and deterministic runtimes for the cinematic
    // scenes; kept separate from labState_ so the Procedural Texture Lab
    // document is never mutated by a cinematic playback.
    ProceduralTextureLabState biomeTextLabState_;
    ProceduralBiomeTextRuntime biomeTextRuntime_;
    BrickTextRuntime brickTextRuntime_;
    MatrixSphereRuntime matrixSphereRuntime_;
    HumanCharacterStudioController humanCharacterController_;
    ClothesLabController clothesLabController_;
    const SceneDocument* clothesLabConfiguredDocument_ = nullptr;
    bool clothesLabCameraInitialized_ = false;
    uint32_t clothesLabAppliedCameraSerial_ = 0u;
    float clothesLabLastSceneTime_ = 0.0f;
    bool clothesLabHasSceneTime_ = false;
    bool clothesLabStatsLogged_ = false;
    VehicleLabController vehicleLabController_;
    CivilizationLabController civilizationLabController_;
    const SceneDocument* civilizationLabConfiguredDocument_ = nullptr;
    const SceneDocument* civilizationLabShownDocument_ = nullptr;
    bool civilizationLabAutotestApplied_ = false;
    bool civilizationLabAutoViewApplied_ = false;
    bool vehicleLabAutoShown_ = false;
    bool vehicleLabScenarioApplied_ = false;
    const SceneDocument* vehicleLabStampedDocument_ = nullptr;
    const SceneDocument* vehicleLabConfiguredDocument_ = nullptr;
    uint64_t vehicleLabStampedRevision_ = 0;
    bool vehicleLabResetLayers_ = false;
    VehicleStampCache vehicleLabStampCache_;
    VehicleAdaptiveDetail vehicleLabAdaptiveDetail_;
    uint64_t vehicleLabStampedGeometryHash_ = 0;
    uint64_t vehicleLabStampedMaterialHash_ = 0;
    bool vehicleLabStampValid_ = false;
    float vehicleLabStampedAdaptive_ = -1.0f;
    bool humanCharacterStudioAutoShown_ = false;
    // Validation-scene pose/mode/camera selection state (document defaults,
    // VULKAN_HUMAN_ANATOMY_VIEW/POSE/MODE and widget camera changes).
    std::string humanCharacterAppliedPoseKey_;
    bool humanCharacterInteractionEnvApplied_ = false;
    std::string humanCharacterAppliedBiomechKey_;
    std::string humanCharacterAppliedModeKey_;
    std::string humanCharacterAppliedViewKey_;
    std::string humanCharacterAppliedSkinEnvKey_;
    std::string humanCharacterAppliedIndividualKey_;
    int humanCharacterAppliedCameraIndex_ = -1;
    bool humanCharacterCameraInitialized_ = false;
    bool humanCharacterDefaultViewCameraApplied_ = false;
    // Optional batched validation sweep mode (VULKAN_HUMAN_ANATOMY_SWEEP=1):
    // one offline project renders all parameter/mode/pose/validation sweeps
    // while applying each frame's profile edits through the normal commit path.
    CharacterAnatomyProfile humanCharacterSweepBaseProfile_;
    bool humanCharacterSweepBaseValid_ = false;
    int humanCharacterAppliedSweepFrame_ = -1;
    bool humanCharacterAppliedHairSweepFrame_ = false;
    void setAnatomyKeyDirOverride(bool enabled,
                                  const glm::vec3& dir = glm::vec3(0.0f));
    bool anatomyKeyDirOverrideActive_ = false;
    glm::vec3 anatomyKeyDirOverride_{0.0f};
    glm::vec3 anatomyKeyDirBaseline_{0.0f};
    bool anatomyKeyDirBaselineValid_ = false;
    bool brickTextRuntimeConfigured_ = false;
    bool biomeTextLabStateReady_ = false;
    bool biomeTextLabLogged_ = false;
    bool cinematicGrassScaleSaved_ = false;
    float cinematicSavedBillboardScale_ = 10.0f;
    std::unique_ptr<app::ProceduralTextureLabGpu> labGpu_;
    // SVSO cache invalidation: a monotonic 64-bit material revision bumped
    // whenever the packed procedural profile table or the lab composition
    // table/transform changes (never a node table version substitute).
    uint64_t virtualLastParamsRevision_ = ~0ull;
    uint64_t virtualLastLabRevision_ = ~0ull;
    uint64_t virtualMaterialRevision_ = 0;
    bool labSceneActive_ = false;
    bool labSavedSettingsValid_ = false;
    int labSavedDebugMode_ = 0;
    int labSavedRaycastPixelSize_ = 4;
    bool labSavedDisplacement_ = false;
    bool labSavedClouds_ = false;
    bool labSavedDroplets_ = false;
    bool labSavedWind_ = false;
    bool labSavedWindRaymarch_ = false;
    bool labSavedVegetation_ = false;
    Settings::GrassMode labSavedGrassMode_ = Settings::GrassMode::Sdf;
    SdfVegetationSettings labSavedSdfVegetation_{};
    bool labSavedWeatherEnabled_ = true;
    // Complete live sky/cloud/atmosphere/water/wind look captured on lab
    // activation and restored on deactivation so leaving the lab never leaks
    // its neutral studio sky into the surrounding scene.
    SceneEnvironment labSavedEnvironment_{};
    bool labRebuildPending_ = false;
    bool labLiveEditDone_ = false;
    int labPreviewSweepIndex_ = 0;
    uint64_t labStudioHash_ = 0;
    float labLastUploadMs_ = 0.0f;
    float labLastPackMs_ = 0.0f;
    // CPU twin of the mixing tables for vegetation distribution and tests.
    // The noise field is generated from the same seed/settings as the GPU
    // array, so placement masks agree with the rendered surface.
    NoiseFieldCpu vegetationNoise_;
    std::unique_ptr<MaterialMixEvaluator> vegetationMixEvaluator_;
    VegetationDistribution vegetationDistribution_;
    std::unique_ptr<MaterialVegetationContext> vegetationContext_;

    // Texture editing / UI helpers
    // Video textures: every loaded clip owns a slot of the dedicated video
    // texture array; materials of kind Video reference that slot through
    // textureIndex and are rendered by the video layer. Decoding is
    // asynchronous (one worker per clip) and the render loop never waits.
    std::shared_ptr<VideoTextureService> videoTextureService;
    std::shared_ptr<VideoTextureWidget> videoTextureWidget;
    // First dedicated Normal-blended video-array material, used by the three
    // VideoSphere and three VideoCube test shapes (one per clip slot).
    int videoTestMaterialIndex = -1;
    // Dedicated Screen-blended material for the VideoCube test shape, appended
    // after the pattern block so the sphere materials keep the low indices.
    int videoCubeMaterialIndex = -1;
    int sdfGivenMaterialIndex = -1;    // material used by the catalogue's SdfGiven cube
    // S3: one topology service per scene layer. Each lane owns its input
    // buffers, descriptor set and submission slot; getGlobal() binds each
    // layer worker to one lane, removing the old process-wide mutex convoy.
    std::vector<std::shared_ptr<OctreeTopologyCompute>> octreeTopologyLanes;
    // ── Water droplets: GPU particle simulation + SDF ray-marched rendering ─
    // The simulation owns device-local state buffers and collides against the
    // cropped octree SDF table (same node layout as the topology pass), so the
    // physics never needs a triangle mesh and never depends on the render mode.
    std::shared_ptr<class PhysicsWidget> physicsWidget;
    app::DropletController droplets_;
    app::SurfaceWaterController surfaceWater_;
    float dropletForcedDt = 0.0f; // VULKAN_DROPLET_DT override (0 = frame dt)
    // Serves THIS application's live scene (Settings::serveScene): the bundled
    // web viewer and --remote engine clients get the chunk ladder plus every
    // live octree edit, same protocol as bin/server.
    std::unique_ptr<SceneServer> sceneServer;

    // Agent command queues and JSON dispatch (src/app/AgentController): transport
    // threads park work there; update/updateBoot and postSubmit pump it.
    std::unique_ptr<app::AgentController> agent_;
    // Animation Graph Editor transport bridge. Wraps the existing project
    // model/validation and AnimationStudioController offline renderer.
    std::unique_ptr<AnimationEditorApi> animationEditor_;
    std::vector<MaterialProperties> materials;
    // Per-material ordered SurfaceEffectStacks (persisted versioned JSON and
    // uploaded to the screenshot-safe GPU sidecar binding 47/48).
    SurfaceEffectStore surfaceEffectStore;
    StadiumWeatherControls stadiumWeatherControls_{};
    const SceneDocument* stadiumWeatherDocument_ = nullptr;
    // First of the fourteen secondary-SDF pattern materials
    // (materialCount - 14). MusicScene reconfigures this range; other loads
    // restore the defaults.
    size_t patternMaterialBase_ = 0;
    // Shared 50/50 Grass/Sand explicit mixer brush used by the Test scene.
    int grassSandMixerBrush_ = -1;
    // First brush index reserved for shared explicit-weight Texture Mixers.
    uint32_t firstTextureMixerBrush_ = 0;
    std::unique_ptr<scene::SceneMaterialController> sceneMaterials_;
    // Per-brush image source table (src/core/types/ImageType.hpp): brush i -> source
    // (base image / TextureMixer / video). Edited by the Brush widget's mapper.
    BrushMap brushMap;
    // Application-owned per-layer water parameters (initialized in setup)
    std::vector<WaterSettings> waterParams;
    float mainTime = 0.0f;
    // Last frame delta, forwarded to postSubmit for the per-frame brush rebuild
    float lastFrameDelta = 0.0f;
    // Optional headless moving-sun validation (VULKAN_SUN_DRIFT=deg/s): rotates
    // the primary directional light around its base pose over wall/frame time.
    bool sunDriftActive_ = false;
    bool sunDriftCaptured_ = false;
    float sunDriftRate_ = 0.0f;
    float sunDriftClock_ = 0.0f;
    float sunDriftBaseAzimuth_ = 0.0f;
    float sunDriftBaseElevation_ = 0.0f;
    // Animation Studio deterministic mode: scene time comes from AnimationClock
    // instead of wall-clock accumulation; brush phase and camera FOV follow the
    // evaluated animation state.
    bool deterministicAnimationActive_ = false;
    bool animationOfflineRenderActive_ = false;
    float animationFovOverride_ = -1.0f;
    float deterministicSceneTime_ = 0.0f;
    float deterministicFrameDelta_ = 1.0f / 30.0f;
    // SDF brick-wall destruction simulation (reusable SDF rigid-body world).
    // The active AnimationSequence owns the serialized settings; the
    // controller synchronizes this instance to the exact local sequence time
    // (fixed 120 Hz steps, checkpoint seek) and update() publishes its dynamic
    // SDF snapshot to the raymarch renderer.
    SdfWallDestructionSimulation wallDestructionSimulation_;
    SdfWallDestructionSettings wallDestructionActiveSettings_{};
    bool wallDestructionRenderActive_ = false;
    SdfMasonryWallSimulation realBrickSimulation_;
    SdfMasonryWallDestructionSettings realBrickActiveSettings_{};
    bool realBrickSimulationActive_ = false;
    bool surfaceEffectsLabConfigured_ = false;
    // Headless validation hook for the procedural material live-update path
    // (VULKAN_PROCEDURAL_TEST_EDIT=color|composition|all_disabled|slot).
    bool proceduralLiveTestDone_ = false;
    bool proceduralStatsLogged_ = false;
    // When user clicks "Apply Brush" from ImGui we defer the octree edit until
    // after the current frame is submitted to avoid waiting on fences while
    // the frame is being recorded (causes deadlock). Set by UI, consumed in
    // `postSubmit()`. (The preview itself streams per frame — no rebuild flag.)
    bool brushApplyToScenePending = false;
    bool remoteLoadPending = false;

    // ── Scene documents ──────────────────────────────────────────────────
    // The registry describes every procedural scene type (factory + camera +
    // presentation flags). SceneManager owns the dynamic tabs and the content
    // loader; MyApp implements scene::SceneHost for the GPU/renderer side.
    scene::SceneTypeRegistry sceneTypes_ = scene::SceneTypeRegistry::builtins();
    // Shared baked tree models (TreeHandler + impostor atlas) reused by the
    // Main, Lisbon and Madeira forests. Declared before globalTrees_ so the
    // cache outlives the layers that reference it.
    std::shared_ptr<sceneforest::BiomeTreeCache> biomeTreeCache_;
    uint64_t treeMaterialGeneration_ = 0;
    bool treeMaterialActivationFailureLogged_ = false;
    bool treeMaterialActivationFailed_ = false;
    bool proceduralTextureRecreationFailed_ = false;
    // Shared baked desert plant models (four Fibonacci-patterned families x
    // two generations), reused by every Desert scene load.
    std::shared_ptr<PlantCache> plantCache_;
    // App-global tree layers: generated once during setup, then adopted by
    // every LocalScene. Declared before sceneManager_ so the tabs release their
    // shared references before the layer octrees/pools are destroyed.
    std::unique_ptr<GlobalTrees> globalTrees_;
    bool globalTreesPublishPending_ = true;
    bool globalTreesRefreshPending_ = false;
    std::unique_ptr<scene::SceneManager> sceneManager_;
    scene::SceneDebugOverlayController debugOverlay_;
    size_t uiActiveTab_ = 0;
    // ── Multi-scene window workspace ─────────────────────────────────────
    // The tab bar is the scene switcher; open panes are the tiled scene
    // windows. Each pane owns an independent SceneViewRenderer (its own table,
    // per-view UBO and offscreen targets), so every visible window marches its
    // own scene in the same frame.
    scene::SceneWindowLayout sceneWindowLayout_;
    using SceneViewState = ::SceneViewState;
    std::vector<std::unique_ptr<SceneViewState>> sceneViewStates_;
    std::vector<std::pair<const scene::SceneTab*, scene::SceneWindowLayout::Rect>>
        sceneWindowLeaves_;
    std::vector<scene::SceneWindowLayout::SplitHandle> sceneWindowHandles_;
    std::vector<SceneViewRenderer*> frameSceneViews_;
    // Active procedural shader-variant request shared with pane renderers
    // (recomputed each preRenderPass from the active table/material state).
    bool proceduralShaderTrace_ = false;
    bool proceduralShaderShade_ = false;
    // One immutable view of the active raymarch revision shared by every pane.
    // The main table stays a value; this handle is created once per revision
    // when panes exist, instead of deep-copying the table per pane.
    std::shared_ptr<const OctreeRaymarchTable> raymarchTableView_;
    float sceneWorkspaceTop_ = 0.0f;
    uint64_t sceneViewTableVersion_ = 0;
    uint32_t sceneViewTextureVersion_ = 0;
    uint64_t sceneViewSurfaceEffectGeneration_ = 0;
    // True while the mouse hovers a scene pane's image area (set during UI
    // build, consumed by the next frame's mouse-input gate). Lets camera look
    // work over the pane window without stealing mouse input from real widgets.
    bool scenePaneCameraHover_ = false;
    // Headless tab-switch validation (VULKAN_TAB_TEST): create a second tab
    // after the first scene is ready, load it, switch back and close it.
    int tabTestPhase_ = -1;
    // UI preference for the next generated Test tab. The active tab's own
    // shape is the source of truth once it exists.
    TestShape selectedTestShape_ = TestShape::Cube;
    // UI snapshot for the next test scene load; the active tab keeps its own
    // copy so tabs remember their tree.
    tree::TreeParameters treeParams_;
    // UI snapshot for TestShape::Text; the active tab keeps its own copy.
    TestTextConfig testTextConfig_;
    // Per-role Test-scene material picks (loaded or MSB-procedural brush).
    std::array<int, 2> testMaterialBrushes_{
        kNoTestMaterialOverride, kNoTestMaterialOverride};

    // Camera and input
    Camera camera = Camera(glm::vec3(-512.0f, 2048.0f, 0.0f), Math::eulerToQuat(-90.0f, 0.0f, 0.0f));
    // Phase 0 deterministic benchmark path (VULKAN_CAMERA_PATH): the pose is
    // derived from the start pose and a frame counter, so two runs with the
    // same frame count see exactly the same cameras regardless of input/fps.
    app::BenchCameraController benchCamera_;
    // Optional headless A/B capture: close after N ready frames so the exit
    // screenshot is taken at the same post-load frame in each run.
    uint64_t benchReadyFrames_ = 0;
    uint64_t benchExitAfterFrames_ = 0;
    // VULKAN_BENCH_REPORT=1 steady-state accumulation (see the
    // Profiling/Stats widgets block): means are printed once at shutdown
    // next to the exit camera.
    bool benchReport_ = std::getenv("VULKAN_BENCH_REPORT") != nullptr;
    uint64_t benchFrames_ = 0;
    double benchSumGpu_ = 0.0, benchSumPost_ = 0.0, benchSumSky_ = 0.0;
    double benchSumCpuUpdate_ = 0.0, benchSumCpuRecord_ = 0.0;
    // Per-pass attribution means (R7): same ready-frame window as gpu/post/sky.
    // cards/impostors are subsets of solidDraw; traversal is outside it.
    double benchSumCull_ = 0.0, benchSumBrush_ = 0.0, benchSumVideo_ = 0.0;
    double benchSumCards_ = 0.0, benchSumImpostors_ = 0.0;
    double benchSumTraversal_ = 0.0, benchSumSolid_ = 0.0, benchSumVeg_ = 0.0;
    // T6: cpu_record sub-timers (main-thread buckets inside cpu_record).
    // Attribution only: cull + ubo + desc + barrier do not cover the small
    // flag/setter gaps between the buckets, and never exceed cpu_record.
    double benchSumCpuRecordCull_ = 0.0, benchSumCpuRecordUbo_ = 0.0;
    double benchSumCpuRecordDesc_ = 0.0, benchSumCpuRecordBarrier_ = 0.0;
    double benchSumWaterGround_ = 0.0, benchSumWaterRain_ = 0.0;
    double benchSumWaterAccum_ = 0.0, benchSumWaterRedist_ = 0.0;
    // Split shading attribution (slots 4/5 solid, 6/7 water).
    double benchSumShadeSolid_ = 0.0, benchSumShadeWater_ = 0.0;
    // Opt-in Task M7 prototype summaries: per-ready-frame sample populations
    // for traversal/total/shading GPU intervals, printed only with
    // VULKAN_TILE_LOCAL_PRIMARY_BENCH=1 (production default unchanged).
    bool m7TileLocalBench_ =
        std::getenv("VULKAN_TILE_LOCAL_PRIMARY_BENCH") != nullptr;
    std::vector<double> m7TraversalSamples_, m7GpuSamples_,
        m7SolidShadeSamples_, m7WaterShadeSamples_;
    // T9: per-frame samples for median/p95 next to the means. Reserved once in
    // setupStep() so the record path never reallocates them; pushed in the
    // same block that adds the sums, so the sample count equals benchFrames_.
    std::vector<double> benchGpuSamples_, benchCpuUpdateSamples_,
        benchCpuRecordSamples_;
    // Ready-frame count of the last report sample (T9). The report window is
    // open only when the update-side counter advanced, so the raymarch-publish
    // frame (seen as ready here, never counted there) is skipped instead of
    // making every run report frames=N+1.
    uint64_t benchSampledReadyFrames_ = 0;
    // Reference-scene cloud overrides (headless). The cloud clock freeze makes
    // the field a pure function of the sampled time, so a sequence of runs is a
    // reproducible time series (used by the cloud-shadow consistency test).
    float cloudTimeFreeze_ = -1.0f; // < 0 = live clock
    // Explicit cloud drift (world metres) for the frozen-clock reference runs.
    // With the clock frozen the host integration would stay at 0, so the
    // pattern could not move; this lets a test step the pattern directly.
    bool cloudDriftOverride_ = false;
    glm::vec2 cloudDriftValue_{0.0f};
    // Headless window-workspace validation: open the active scene in a tiled
    // window once its content is ready.
    bool sceneWindowAutoOpen_ = false;
    bool sceneWindowAutoOpened_ = false;
    // Headless two-scene split-screen validation: build a second Test tab and
    // tile both scenes once their content is ready.
    int sceneWindowTestPhase_ = -1;
    int sceneWindowActionFrame_ = 0;
    std::string sceneWindowAction_;
    void applyBenchCameraPath();
    // The active scene's light collection (null before the first world exists).
    lighting::LightCollection* activeLightCollection();
    lighting::DirectionalLight* activeDirectionalLight();
    // Generated-tree emitter for a Test tab (disabled unless that tab's tree
    // has emitLight enabled). Feeds the lighting UBO point slot and post halo.
    TreeLightEmitter treeLightEmitterForTab(
        const scene::SceneTab& tab) const;
    TreeLightEmitter activeTreeLightEmitter() const;
    // Scene-owned weather: the active tab's WeatherSystem/document.
    SceneEnvironment& activeEnvironment();
    // Rebinds the weather system, Light widget and radial menu to the active
    // scene's lights/environment. Called on scene creation/switch/content load,
    // never per frame (a rebind cancels an in-flight weather transition).
    void bindSceneLighting();
    // Per-frame pointer refresh only (light create/delete); does not disturb
    // weather transitions.
    void refreshPrimaryLightBinding();
    // Live renderer/widget environment blocks <-> the scene document.
    void captureLiveEnvironment(SceneEnvironment& environment);
    void restoreLiveEnvironment(const SceneEnvironment& environment);
    weather::WeatherSystem::Targets makeWeatherTargets();
    void uploadWaterParams();
    bool hasEnvironmentEnvOverrides() const;
    void applyPersistentEnvOverrides();
    bool ensureWeatherLibrary();
    bool applyDocumentWeatherProfile(scene::SceneTab& tab, bool preserveLook = false);
    weather::WeatherSystem* activeWeather_ = nullptr;
    const void* lastClimateField_ = nullptr;
    const void* lastClimateTab_ = nullptr;
    bool climateWeatherOverridesApplied_ = false;
    ClimateRenderSettings climateRender_{};
    AtmosphereFogMap atmosphereFogMap_{};
    const void* lastAtmosphereFogField_ = nullptr;
    WeatherDocumentLibrary weatherDocumentLibrary_;
    bool weatherLibraryLoaded_ = false;
    // Per-frame derived lunar geometry/illusion/phase/Moonlight state.
    weather::MoonRuntime moonRuntime_{};
    // Deterministic Earth atmosphere/cloud Animation Lab / headless overrides.
    // Neutral defaults reproduce the live WeatherSystem-authored look.
    EarthAtmosphereOverrides earthAtmosphereOverrides_{};
    // Weather/season/time-of-day driver: each scene owns its own instance in
    // its SceneEnvironment; activeWeather_ points at the active scene's system.
    EventManager eventManager;
    CommandManager commandManager;
    CommandRouter commandRouter{&eventManager};
    // Loader-owned listener for the active procedural tab (Main's infinite
    // terrain). Subscribed only while that tab is active and its content is
    // ready; the loader itself is kept alive by SceneTab.
    IEventHandler* terrainEventHandler_ = nullptr;
    glm::vec3 lastPublishedCameraPosition_{0.0f};
    bool hasPublishedCameraPosition_ = false;
    KeyboardPublisher keyboardPublisher;
    GamepadPublisher gamepadPublisher;
    NunchukPublisher nunchukPublisher;
    MousePublisher mousePublisher;

    // One unified space-change handler per space: each owns both the
    // {onAdded, onDeleted} renderer lambdas and the dedup collector feeding
    // them (scene solid + scene liquid are the two "main" scene spaces).
    // Kept alive as members so the tessellation background thread can safely
    // dispatch them after setup() returns.
    std::thread sceneProcessThread; // tessellates chunks after octree is built

    // Dynamic per-scene-layer dispatch: index = Layer. collectors[i] is the
    // dedup stage for layer i; layerAdd/RemoveHandlers[i] are the renderer
    // lambdas built by build(). Rebuilt by ensureLayerHandlers() whenever the
    // active scene's layerCount changes (LayersWidget add/remove). Stored as
    // shared_ptr because UniqueChangeCollector's lambdas capture `this` and
    // the object must stay alive while worker threads dispatch it (add/remove
    // only ever appends/truncates the tail on the main thread).
    std::vector<std::shared_ptr<UniqueChangeCollector>> collectors;
    std::vector<Octree::OctreeNodeDataHandler> layerAddHandlers;
    std::vector<Octree::OctreeNodeDataHandler> layerRemoveHandlers;
    // Live layer ids the handlers were built for. Ids are stable and never
    // reused, so a remove+add with the same count must still rebuild.
    std::vector<Layer::Id> knownLayerIds_;
    mutable std::mutex layersSyncMutex_;
    ThreadPool asyncThreadPool{1}; // single worker for per-frame back-face pass

    ~MyApp() {
        unbindChunkResidency();
        // The table worker captures Scene&; it must finish before the scene is
        // destroyed. Cooperative cancel: the exporter checks this between
        // chunks/layers, so closing the app cannot hang on a full-scene export.
        waitForRaymarchBuild();
        blenderExport_.cancelAndJoin();
    }

    // Rebuild the five material arrays at a new resolution: device idle, drop
    // the old views/images, re-upload the triples, re-point the mixer and
    // refresh its generated layers (perf report 23 C1). Layer indices are
    // resolution-independent, so materials, mixer targets and pickers stay
    // valid; only the texel density changes.
    void recreateTextureArrays(uint32_t size);

    // Prime the ImGui descriptor cache for every map channel of one
    // texture-array layer so the texture viewer can display it immediately.
    void primeImTextureLayer(uint32_t layer) {
        for (int map = 0; map < 5; ++map)
            textureArrayManager.getImTexture(layer, map);
    }

    // S1: staged texture bring-up. Begin allocates the arrays and starts the
    // decode/upload worker; Poll is non-blocking; Finish does the main-thread
    // ImGui/material wiring that needs the loaded layer count.
    void setupTexturesBegin() {

        // Perf report 23 C1: size the material arrays from content, not a
        // magic 32. The startup path loads this many triples, configures this
        // many mixers, and keeps one editable/paint placeholder plus one
        // spare. The capacity is fixed at bring-up; triples that fail to load
        // only reduce usage below capacity (loadTriples skips them).
        constexpr uint32_t kMinLayers = 8;
        const uint32_t arraySize = static_cast<uint32_t>(std::clamp(settings.textureArraySize, 256, 4096));

        // Shared table (src/world/scenes/SceneMaterialTable): the same source of truth
        // the Blender exporter reads, so layer indices, texture files and
        // material parameters cannot drift between the renderer and exports.
        textureTriples_ = sceneTextureTriples();
        textureTriplesForLoad_.clear();
        textureTriplesForLoad_.reserve(textureTriples_.size());
        for (const SceneTextureTriple& t : textureTriples_) {
            textureTriplesForLoad_.push_back({t.albedo.c_str(), t.normal.c_str(), t.height.c_str(),
                                              t.rough.c_str(), t.ao.c_str()});
        }

        const uint32_t baseLayerCount =
            static_cast<uint32_t>(textureTriplesForLoad_.size()) + kSceneMixerCount + kScenePaintMargin;
        uint32_t layerCount = baseLayerCount + kProceduralExtraPoolLayers;
        layerCount = std::max(layerCount, kMinLayers);
        std::cout << "[MyApp::setupTextures] texture arrays: " << layerCount
                  << " layers at " << arraySize << "^2 ("
                  << textureTriplesForLoad_.size() << " triples + " << kSceneMixerCount
                  << " mixers + " << kScenePaintMargin << " paint margin + "
                  << kProceduralExtraPoolLayers << " procedural cache reserve)\n";
        textureArrayManager.allocate(layerCount, arraySize, arraySize, this);

        // S1: decode + upload on a worker. loadTriples() already parallelizes
        // the 5*N decodes and submits one batch; the boot loop polls the
        // future instead of blocking the main thread for the whole upload.
        loadedTextureLayers = 0;
        textureLoadCancel_.store(false, std::memory_order_relaxed);
        textureLoadFuture_ = std::async(std::launch::async, [this]() {
            return textureArrayManager.loadTriples(this, textureTriplesForLoad_,
                                                   &textureLoadCancel_);
        });
        // Surface Cartesian vertices are extracted only on the GPU (the
        // topology pass writes the packed pools). There is no CPU vertex
        // solver and no readback path to compare against any more.
        // S3: three independent topology lanes (opaque/water/video). Init is
        // cheap now that the pipeline cache is warm; each lane still owns all
        // its GPU state, so workers never share a mutex or descriptor set.
        constexpr uint32_t kTopologyLanes = 3;
        octreeTopologyLanes.clear();
        octreeTopologyLanes.reserve(kTopologyLanes);
        for (uint32_t lane = 0; lane < kTopologyLanes; ++lane) {
            auto service = std::make_shared<OctreeTopologyCompute>();
            service->init(this);
            octreeTopologyLanes.push_back(std::move(service));
        }
        // Record into member so UI can display counts
        textureLayerCount_ = layerCount;
    }

    bool setupTexturesPoll() {
        if (!textureLoadFuture_.valid()) return true;
        if (textureLoadFuture_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        try {
            loadedTextureLayers = textureLoadFuture_.get();
        } catch (const std::exception& e) {
            std::cerr << "[MyApp::setupTextures] asynchronous load failed: " << e.what() << "\n";
            loadedTextureLayers = 0;
        } catch (...) {
            std::cerr << "[MyApp::setupTextures] asynchronous load failed (unknown)\n";
            loadedTextureLayers = 0;
        }
        return true;
    }

    void setupTexturesFinish() {
        // Mixer slots stay allocated as MATERIAL slots; MaterialMixLibrary turns
        // each into a Terrain Group Mixer definition evaluated on the GPU. The
        // legacy baked-texture mixer editor has been removed.
        // layer indices: sources [0, sourceCount), mix-material slots
        // [sourceCount, sourceCount+kSceneMixerCount), then the paint margin.
        const uint32_t sourceCount = static_cast<uint32_t>(textureTriples_.size());
        const uint32_t firstMixerLayer = sourceCount;
        const uint32_t firstPaintLayer = sourceCount + kSceneMixerCount;
        for (uint32_t i = 0; i < sourceCount; ++i) {
            primeImTextureLayer(i);
        }

        // Editable placeholder: the first paint-margin layer after the source
        // triples and the mix-material slots (video clips live in their own
        // array and do not consume texture-array layers).
        uint32_t editableLayer = (firstPaintLayer < textureLayerCount_) ? firstPaintLayer : 0u;

        std::cerr << "[MaterialMix] hierarchical mixing: " << kSceneMixerCount
                  << " terrain-mix brush slots, no combined texture generation\n";
        // ── Video textures ──────────────────────────────────────────────────
        // Clips live in their own texture array (VideoTextureService) and are
        // loaded at runtime; materials of kind Video reference a slot through
        // textureIndex. MyApp loads the 3 base clips (assets/videos/base/) at setup,
        // the Videos widget can load more from assets/videos/extra/ up to capacity.
        if (std::getenv("VULKAN_NO_VIDEO") == nullptr) {
            videoTextureService = std::make_shared<VideoTextureService>();
            if (videoTextureService->initialize(this, &textureArrayManager)) {
                const std::vector<VideoTextureService::AvailableVideo> available =
                    VideoTextureService::listAvailableVideos();
                size_t loaded = 0;
                for (const auto& clip : available) {
                    if (clip.category != "base") continue;
                    if (videoTextureService->loadVideo(clip.path, clip.name) >= 0) ++loaded;
                    if (loaded >= 3) break;
                }
                if (videoTextureService->empty()) {
                    std::cerr << "[MyApp] no base video could be loaded (see [VideoTexture] log lines)\n";
                    videoTextureService->shutdown();
                    videoTextureService.reset();
                } else {
                    videoTextureWidget = std::make_shared<VideoTextureWidget>(videoTextureService);
                    // Shared material editor: define the selected material's
                    // parameters here, same as the Textures / Texture Mixer panels.
                    videoTextureWidget->setMaterials(&materials);
                    videoTextureWidget->setOnMaterialChanged([this](size_t idx) {
                        if (idx < materials.size()) materialManager.update(idx, materials[idx], this);
                    });
                    widgetManager.addWidget(videoTextureWidget);
                    std::cout << "[MyApp] video textures: " << videoTextureService->count()
                              << " base clip(s) loaded into " << videoTextureService->slotCapacity()
                              << " video slots" << std::endl;
                    if (std::getenv("VULKAN_VIDEO_BENCH") != nullptr) {
                        videoTextureService->runBenchmark(2, 8);
                    }
                }
            } else {
                videoTextureService.reset();
            }
        }

        // Prime the editable placeholder layer (+ its ImGui preview).
        textureArrayManager.setLayerInitialized(editableLayer, true);
        primeImTextureLayer(editableLayer);

        // Reserve material slots for Video-kind materials plus one extra demo
        // material: video materials sample the video array through textureIndex
        // instead of a material texture layer, so they need no layer in the five
        // material arrays. HeightmapIslandTerrain's cubes paint with these slots.
        const size_t kVideoMaterialCount = kSceneVideoMaterialCount;
        const size_t kExtraMaterialCount = kSceneExtraMaterialCount;
        // Fourteen dedicated secondary-SDF pattern materials (two scale
        // patterns, Perlin, Voronoi, five Platonic solids, the shared
        // sphere/cone/cylinder/stellated primitives and ridged noise) for the
        // catalogue/test scenes. They are real Texture materials whose
        // brush-map entry points them at a valid base layer.
        const size_t kPatternMaterialCount = secondary_sdf::kCount - 1;
        // Mix-material slots are real materials now (each resolves through the
        // brush map to a terrain-mix definition), so they stay in the range.
        const size_t mixMaterialCount = kSceneMixerCount;
        // Shared explicit-weight Texture Mixers are bound to a bounded range of
        // brush indices. Nodes still store one int; the mixer records are shared.
        const size_t kTextureMixerBrushCount = kSceneTextureMixerBrushCount;
        firstTextureMixerBrush_ = static_cast<uint32_t>(sourceCount + mixMaterialCount + 1 +
                                                       kExtraMaterialCount);
        size_t materialCount = static_cast<size_t>(sourceCount) + mixMaterialCount + 1 +
                               kExtraMaterialCount + kTextureMixerBrushCount +
                               kPatternMaterialCount;
        // Pattern slots follow the source/mix materials, the editable paint
        // layer, the app-only extra materials and the texture-mixer slots.
        patternMaterialBase_ = firstTextureMixerBrush_ + kTextureMixerBrushCount;
        // One extra material is appended after the pattern block for the
        // Screen-blended VideoCube demo. Appending keeps every existing
        // material/brush index stable, including the three Normal-blended
        // VideoSphere materials (+1..+3) and the exported scene table.
        const size_t videoCubeMaterial = materialCount;
        ++materialCount;
        // Reserve one valid fallback material slot for the Procedural Texture
        // Lab's reserved procedural brush base (253; 254/255 are Normal/Land
        // brush sentinels). All existing material indices stay unchanged.
        const size_t labMaterialSlot = static_cast<size_t>(kLabBrushBase);
        if (materialCount <= labMaterialSlot) materialCount = labMaterialSlot + 1;
        // Dedicated Surface Effects Lab slots reuse existing texture layers
        // through the brush map and own independent SurfaceEffectStacks.
        if (materialCount > kSurfaceEffectLabMaterialBase)
            throw std::runtime_error("material table exceeded reserved Surface Effects Lab range");
        materialCount = static_cast<size_t>(kSurfaceEffectLabMaterialBase) +
                        static_cast<size_t>(kSurfaceEffectLabMaterialCount);
        // Append the reserved automotive studio/vehicle range (287..547)
        // after the Surface Effects Lab slots so Vehicle Lab nodes can store
        // compact studio/vehicle material indices (the table stays at 320 B
        // per entry; see MaterialManager::toGPU).
        materialCount = std::max(materialCount,
                                 static_cast<size_t>(kAutomotiveMaterialLimit));
        // Same per-layer overrides the Blender exporter publishes.
        materials = sceneMaterialProperties(materialCount, patternMaterialBase_);
        if (labMaterialSlot < materials.size()) {
            MaterialProperties& labMat = materials[labMaterialSlot];
            labMat.kind = MaterialKind::Texture;
            labMat.textureIndex = 7;
            labMat.blendMode = MaterialBlendMode::Normal;
            labMat.mappingMode = false;
            labMat.ambientFactor = 0.45f;
            labMat.specularStrength = 0.55f;
            labMat.shininess = 36.0f;
            labMat.roughnessFactor = 1.0f;
            labMat.aoFactor = 1.0f;
            labMat.useAO = true;
            labMat.reflectionStrength = 0.20f;
        }
        // Headless A/B for surface mapping: assign one algorithm to every
        // material so the dedicated mapping scene and benchmark can switch the
        // algorithm globally without editing the material table.
        if (const char* modeEnv =
                std::getenv("VULKAN_SURFACE_MAPPING_MODE")) {
            const SurfaceMappingMode mode =
                surfaceMappingModeFromName(modeEnv);
            for (MaterialProperties& m : materials)
                m.surfaceMappingMode = mode;
        }
        // Optional per-material headless override:
        // VULKAN_SURFACE_MAPPING_MATERIAL_MODE="<material>:<mode>[,<...>]"
        // where mode 0 = Triplanar, 1 = SDF, 2 = Spline.
        if (const char* spec =
                std::getenv("VULKAN_SURFACE_MAPPING_MATERIAL_MODE")) {
            const char* p = spec;
            while (*p) {
                char* end = nullptr;
                const long index = std::strtol(p, &end, 10);
                if (end == p || *end != ':') break;
                const long mode = std::strtol(end + 1, &end, 10);
                if (index >= 0 &&
                    static_cast<size_t>(index) < materials.size()) {
                    MaterialProperties& m =
                        materials[static_cast<size_t>(index)];
                    m.surfaceMappingMode =
                        surfaceMappingModeFromInt(static_cast<int>(mode));
                }
                p = end;
                if (*p == ',') ++p;
                else break;
            }
        }
        // Headless pattern A/B (used by the secondary-SDF validation scene):
        // override the two pattern materials' displacement/repeat/intensity
        // without touching the authored defaults.
        if (const char* env = std::getenv("VULKAN_PATTERN_SCALE")) {
            const float v = std::max(0.0f, static_cast<float>(std::atof(env)));
            for (MaterialProperties& m : materials)
                if (m.displacementPattern > 0) m.displacementPatternDisplacement = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_REPEAT")) {
            const float v = std::max(0.01f, static_cast<float>(std::atof(env)));
            for (MaterialProperties& m : materials)
                if (m.displacementPattern > 0) m.displacementPatternRepeat = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_INTENSITY")) {
            const float v = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
            for (MaterialProperties& m : materials)
                if (m.displacementPattern > 0) m.displacementSegmentIntensity = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_RADIUS")) {
            const float v = std::max(0.01f, static_cast<float>(std::atof(env)));
            for (MaterialProperties& m : materials)
                if (secondary_sdf::isPrimitive(m.displacementPattern))
                    m.displacementPatternRadius = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_HEIGHT")) {
            const float v = std::max(0.01f, static_cast<float>(std::atof(env)));
            for (MaterialProperties& m : materials)
                if (secondary_sdf::isPrimitive(m.displacementPattern))
                    m.displacementPatternHeight = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_TOP_RADIUS")) {
            const float v = std::max(0.0f, static_cast<float>(std::atof(env)));
            for (MaterialProperties& m : materials)
                if (secondary_sdf::isPrimitive(m.displacementPattern))
                    m.displacementPatternTopRadius = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_VARIATION")) {
            const float v = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
            for (MaterialProperties& m : materials)
                if (secondary_sdf::isPrimitive(m.displacementPattern))
                    m.displacementPatternVariation = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_AXIS")) {
            float x = 0.0f, y = 1.0f, z = 0.0f;
            if (std::sscanf(env, "%f,%f,%f", &x, &y, &z) == 3 &&
                (x * x + y * y + z * z) > 1.0e-8f) {
                for (MaterialProperties& m : materials) {
                    if (!secondary_sdf::isPrimitive(m.displacementPattern)) continue;
                    m.displacementPatternAxis = glm::normalize(glm::vec3(x, y, z));
                    m.displacementPatternAxisMode = 1;
                }
            }
        }

        for (size_t i = static_cast<size_t>(firstPaintLayer) + 1;
             i < static_cast<size_t>(firstPaintLayer) + 1 + kVideoMaterialCount; ++i) {
            MaterialProperties& m = materials[i];
            m.kind = MaterialKind::Video;
            m.textureIndex = static_cast<int>(i - (static_cast<size_t>(firstPaintLayer) + 1));
            // Normal blending keeps the reconstructed bump lighting readable on
            // the VideoSphere/VideoCube test shapes. One Albedo repeat spans the
            // 40 m sphere radius or cube half extent, so the visible texture and
            // the bump field share the same world-space scale.
            m.blendMode = MaterialBlendMode::Normal;
            m.videoBump.spatialScale = 40.0f;
        }
        videoTestMaterialIndex = videoTextureService
            ? static_cast<int>(firstPaintLayer) + 1 : -1;
        // Dedicated Screen-blended demo cube material. It shares video slot 0
        // with VideoSphere1 but has its own material record, so changing the
        // cube's blend mode no longer washes out the sphere.
        videoCubeMaterialIndex = videoTextureService
            ? static_cast<int>(videoCubeMaterial) : -1;
        if (videoCubeMaterialIndex >= 0) {
            MaterialProperties& videoMat =
                materials[static_cast<size_t>(videoCubeMaterialIndex)];
            videoMat.kind = MaterialKind::Video;
            videoMat.textureIndex = 0;
            videoMat.mappingOrigin = glm::vec4(0.0f, 512.0f, 512.0f * 8.0f, 320.0f);
            videoMat.blendMode = MaterialBlendMode::Screen;
        }
        // Extra demo material: a Texture-kind material using Angular spherical
        // coordinates around the solid demo cube's bounding volume.
        {
            const size_t sdfIndex = static_cast<size_t>(firstPaintLayer) + 1 + kVideoMaterialCount;
            MaterialProperties& m = materials[sdfIndex];
            m.kind = MaterialKind::Texture;
            m.textureIndex = 6;  // existing decorative texture layer
            m.mappingOrigin = glm::vec4(0.0f, 512.0f, 512.0f * 9.0f, 320.0f);
            m.blendMode = MaterialBlendMode::Normal;
            sdfGivenMaterialIndex = static_cast<int>(sdfIndex);
        }

        // Headless blend-mode A/B: force the video cube material's blend mode
        // from the command line (VULKAN_VIDEO_BLEND=<index 0..18>). The normal
        // upload below picks it up with the rest of the materials.
        if (videoCubeMaterialIndex >= 0) {
            if (const char* blendEnv = std::getenv("VULKAN_VIDEO_BLEND")) {
                const int mode = std::atoi(blendEnv);
                if (mode >= 0 && mode <= static_cast<int>(MaterialBlendMode::Luminosity)) {
                    materials[static_cast<size_t>(videoCubeMaterialIndex)].blendMode =
                        static_cast<MaterialBlendMode>(mode);
                }
            }
        }

        // Headless true-displacement bring-up: VULKAN_DISPLACEMENT=1 applies
        // the new material path to every mapping-enabled material with one
        // amplitude/frequency/strength set. Used by the displacement test /
        // benchmark script; the interactive path edits the same fields in the
        // Textures widget.
        if (const char* env = std::getenv("VULKAN_DISPLACEMENT")) {
            if (env[0] != '0') {
                auto envFloat = [](const char* name, float fallback) {
                    if (const char* v = std::getenv(name)) return static_cast<float>(std::atof(v));
                    return fallback;
                };
                const float amp = envFloat("VULKAN_DISPLACEMENT_AMP", 4.0f);
                const float freq = envFloat("VULKAN_DISPLACEMENT_FREQ", 1.0f);
                const float strength = envFloat("VULKAN_DISPLACEMENT_STRENGTH", 1.0f);
                const float offset = envFloat("VULKAN_DISPLACEMENT_OFFSET", 0.0f);
                const float bounds = envFloat("VULKAN_DISPLACEMENT_BOUNDS", 0.0f);
                const char* texEnv = std::getenv("VULKAN_DISPLACEMENT_TEXTURE");
                const int dispTexture = texEnv ? std::atoi(texEnv) : -1;
                size_t applied = 0;
                for (MaterialProperties& m : materials) {
                    if (!m.mappingMode) continue;
                    m.displacementAmplitude = amp;
                    m.displacementFrequency = freq;
                    m.displacementOffset = offset;
                    m.displacementStrength = strength;
                    m.displacementBounds = bounds;
                    m.displacementTexture = dispTexture;
                    ++applied;
                }
                std::cout << "[MyApp] true displacement: " << applied
                          << " mapping materials, amp=" << amp
                          << " freq=" << freq << " strength=" << strength
                          << " offset=" << offset << " bounds=" << bounds
                          << " texture=" << dispTexture << std::endl;
            }
        }

        // Headless A/B switch for the secondary-SDF combination mode:
        // 0 = displace, 1 = union, 2 = intersection, 3 = subtraction.
        if (const char* opEnv = std::getenv("VULKAN_SECONDARY_SDF_OP")) {
            const int op = std::clamp(std::atoi(opEnv), 0, 3);
            size_t applied = 0;
            for (MaterialProperties& m : materials) {
                if (m.displacementPattern <= 0) continue;
                m.displacementPatternOperation =
                    static_cast<SecondarySdfOperation>(op);
                ++applied;
            }
            std::cout << "[MyApp] secondary SDF operation=" << op
                      << " applied to " << applied << " pattern materials"
                      << std::endl;
        }

        // Allocate GPU-side material storage via MaterialManager
        materialManager.allocate(materialCount, this);
        for (size_t i = 0; i < materialCount; ++i) materialManager.update(i, materials[i], this);
        // Surface-effect sidecar (set 0 bindings 47/48): fixed per-material
        // stack directory + flat layer pool. Persisted stacks load from
        // surface_effects.json when present; legacy runs resolve to empty.
        materialManager.allocateSurfaceEffects(materialCount, this);
        surfaceEffectStore.resize(materialCount);
        {
            std::error_code ec;
            if (std::filesystem::exists("surface_effects.json", ec)) {
                std::string loadError;
                if (surfaceEffectStore.loadFromFile("surface_effects.json",
                                                    materialCount, &loadError)) {
                    surfaceEffectStore.markChanged();
                    std::cout << "[SurfaceEffects] loaded surface_effects.json ("
                              << surfaceEffectStore.size() << " material stacks)\n";
                } else {
                    std::cerr << "[SurfaceEffects] surface_effects.json rejected: "
                              << loadError << " (using empty stacks)\n";
                    surfaceEffectStore.resize(materialCount);
                    surfaceEffectStore.markChanged();
                }
            }
            materialManager.syncSurfaceEffects(surfaceEffectStore, this);
        }
        sceneMaterials_ = std::make_unique<scene::SceneMaterialController>(
            materials, [this](size_t index, const MaterialProperties& material) {
                materialManager.update(index, material, this);
            });
        sceneMaterials_->setPatternBase(patternMaterialBase_);
        materialOverrides_ = std::make_unique<app::SceneMaterialOverrides>(
            materials, materialManager, this, patternMaterialBase_, sceneMaterials_.get());
        brushMaterialSync_.configure(sceneRenderer, materials, materialManager, this);

        // Per-brush image map. Default: brush i samples base image layer i. The
        // TextureMixer outputs and the video slots get their own entries so the
        // renderer (and the widgets) can tell the three sources apart. Sized
        // generously (brush indices may exceed the material count, e.g. via the
        // controller's material field) so the shader lookup can never run off
        // the end of the table.
        const size_t mixBrushCount = std::max<size_t>(materialCount, 64);
        const size_t brushMapCount = std::max<size_t>(
            mixBrushCount,
            kProceduralBrushMapOffset +
                StadiumMaterialProfiles::kMaterialSlotLimit);
        brushMap.resize(brushMapCount);
        for (size_t i = 0; i < brushMapCount; ++i) {
            if (i < mixBrushCount)
                brushMap[i] = BrushImage{ImageType::Image, static_cast<uint32_t>(i)};
            else if (i >= kProceduralBrushMapOffset &&
                     i < kProceduralBrushMapOffset +
                             StadiumMaterialProfiles::kMaterialSlotLimit) {
                const uint32_t base = static_cast<uint32_t>(
                    i - kProceduralBrushMapOffset);
                brushMap[i] = BrushImage{ImageType::Image,
                                         base < StadiumMaterialProfiles::kSourceCount
                                             ? base : 0u};
            } else
                brushMap[i] = BrushImage{ImageType::Image, 0u};
        }
        // Pattern materials use a valid rock layer for albedo/normal quality;
        // their displacement source is the secondary SDF, not that layer.
        for (size_t i = patternMaterialBase_; i < static_cast<size_t>(materialCount); ++i)
            brushMap[i] = BrushImage{ImageType::Image, 7u};
        // Texture-mixer brushes never sample their own slot: the mixer's
        // contributions select the real texture layers.
        for (uint32_t i = firstTextureMixerBrush_;
             i < firstTextureMixerBrush_ + 32u && i < mixBrushCount; ++i)
            brushMap[i] = BrushImage{ImageType::Image, 0u};
        // Mix-material brush entries resolve to a valid base layer for the
        // legacy brushLayer() fallback; the hierarchical path is selected by
        // the MaterialMixRef table (binding 17), not by the brush map type.
        materialMixLibrary = buildSceneMaterialMixLibrary(
            static_cast<uint32_t>(materialCount), firstMixerLayer, kSceneMixerCount);
        // The brush map is deliberately sized beyond the material count, so
        // the mix-reference table must cover every addressable brush too.
        materialMixLibrary.resizeBrushes(mixBrushCount);
        materialMixLibrary.setTextureMixerBrushRange(firstTextureMixerBrush_, 32u);
        // Canonical linear Grass/Sand mixer used by the Test scene and by the
        // new mixer UI. Materials 3 and 4 are Grass_001 and Sand_007.
        TextureMaterialMixer grassSand;
        grassSand.name = "Grass 50 / Sand 50";
        grassSand.addMaterial(3u, 0.5f);
        grassSand.addMaterial(8u, 0.5f);
        grassSand.normalize();
        const uint32_t grassSandMixerId = materialMixLibrary.addTextureMixer(std::move(grassSand));
        grassSandMixerBrush_ = materialMixLibrary.bindTextureMixer(grassSandMixerId);
        const std::vector<std::string> mixProblems =
            materialMixLibrary.validate(kSceneNoiseSliceCount);
        for (const std::string& problem : mixProblems)
            std::cerr << "[MaterialMix] validation: " << problem << std::endl;
        for (uint32_t k = 0; k < kSceneMixerCount; ++k) {
            const uint32_t brush = firstMixerLayer + k;
            const MaterialMixReference ref = materialMixLibrary.resolve(brush);
            brushMap[brush] = BrushImage{ImageType::Image, ref.primary};
        }
        // Headless A/B: VULKAN_MATERIAL_MIX=0 collapses both levels to the
        // assigned material (still a valid mix definition, one contribution),
        // so the cost of the hierarchy can be measured against the legacy path.
        if (const char* mixEnv = std::getenv("VULKAN_MATERIAL_MIX")) {
            if (mixEnv[0] == '0') {
                for (size_t i = 0; i < materialMixLibrary.groupCount(); ++i) {
                    MaterialGroup& g = materialMixLibrary.group(static_cast<uint32_t>(i));
                    g.variationInfluence = 0.0f;
                    g.mixer.blendIntensity = 0.0f;
                }
                for (size_t i = 0; i < materialMixLibrary.terrainMixerCount(); ++i) {
                    TerrainGroupMixer& m =
                        materialMixLibrary.terrainMixer(static_cast<uint32_t>(i));
                    m.mixer.blendIntensity = 0.0f;
                }
                materialMixLibrary.touch();
                std::cout << "[MaterialMix] A/B: hierarchy collapsed to assigned materials\n";
            }
        }
        materialMixManager.initialize(this, materialMixLibrary);

        // Material-driven vegetation: the CPU evaluator mirrors the shader
        // blend, and the rule table maps groups to vegetation src/core/types/densities.
        vegetationNoise_ = NoiseFieldCpu(NoiseFieldCpu::kDefaultResolution,
                                           NoiseFieldCpu::kDefaultSliceCount, 1u);
        vegetationMixEvaluator_ = std::make_unique<MaterialMixEvaluator>(
            materialMixLibrary, vegetationNoise_);
        std::vector<MaterialVegetationRules> vegetationRules =
            buildSceneVegetationRules(materialMixLibrary);
        // Headless forest-archetype selection (the same rules are editable at
        // runtime): VULKAN_FOREST_DENSITY=sparse|medium|dense|verydense.
        if (const char* forestEnv = std::getenv("VULKAN_FOREST_DENSITY")) {
            ForestConfiguration preset = mediumForestConfiguration();
            if (std::strcmp(forestEnv, "sparse") == 0)
                preset = sparseForestConfiguration();
            else if (std::strcmp(forestEnv, "dense") == 0)
                preset = denseForestConfiguration();
            else if (std::strcmp(forestEnv, "verydense") == 0)
                preset = veryDenseForestConfiguration();
            size_t applied = 0;
            for (MaterialVegetationRules& rules : vegetationRules) {
                if (rules.forest.species.empty()) continue;
                rules.forest = preset;
                ++applied;
            }
            std::cout << "[Vegetation] forest archetype '" << forestEnv
                      << "' applied to " << applied << " material groups\n";
        }
        vegetationDistribution_.setRules(std::move(vegetationRules));
        uint32_t forestSeed = 1337u;
        if (const char* seedEnv = std::getenv("VULKAN_FOREST_SEED"))
            forestSeed = static_cast<uint32_t>(std::strtoul(seedEnv, nullptr, 10));
        vegetationContext_ = std::make_unique<MaterialVegetationContext>(
            *vegetationMixEvaluator_, vegetationDistribution_, forestSeed);
        std::cout << "[Vegetation] material-driven rules: "
                  << vegetationDistribution_.rules().size() << " groups, "
                  << sceneForestConfigurations().size() << " forest archetypes\n";

        for (size_t k = 0; k < kVideoMaterialCount; ++k) {
            const size_t brush = static_cast<size_t>(firstPaintLayer) + 1 + k;
            brushMap[brush] = BrushImage{ImageType::Video, static_cast<uint32_t>(k)};
        }
        if (videoCubeMaterialIndex >= 0) {
            brushMap[static_cast<size_t>(videoCubeMaterialIndex)] =
                BrushImage{ImageType::Video, 0u};
        }
        if (sdfGivenMaterialIndex >= 0)
            brushMap[static_cast<size_t>(sdfGivenMaterialIndex)] = BrushImage{ImageType::Image, 6};
        materialManager.allocateBrushMap(brushMapCount, this);
        for (size_t i = 0; i < brushMapCount; ++i) materialManager.updateBrushMap(i, brushMap[i], this);
        // Configure the reserved Surface Effects Lab slots once at startup so
        // `.scene` bundle/.vkscene loads of a saved lab scene resolve the same source
        // texture layers without the lab loader running.
        configureSurfaceEffectsLabMaterials();

        // SceneRenderer::init() (called right after setupTextures) writes the
        // complete static/per-frame set-0 bindings with the now-allocated
        // materials and brush-map buffers, and registers the texture-allocation
        // listener for later array reallocations. Calling
        // updateTextureDescriptorSet() here would run before the texture arrays,
        // material handles and water buffers are wired, so it could only log
        // skipped bindings — and init would overwrite the set anyway.

        // Perf report 23 C1: committed vs. initialized texture memory. The
        // scene renderer logs it again after every scene load/generation.
        textureArrayManager.logMemoryUtilization("main");

        // GPU procedural texture generator: every source material has a
        // procedural profile selected by the brushIndex MSB. The cache reuses
        // the legacy mixer layers (GPU-evaluated by MaterialMixLibrary) plus a
        // small appended reserve, so no extra large texture allocation is made.
        std::vector<uint32_t> proceduralPoolLayers;
        proceduralPoolLayers.reserve(kSceneMixerCount + kProceduralExtraPoolLayers);
        for (uint32_t i = 0; i < kSceneMixerCount; ++i)
            proceduralPoolLayers.push_back(firstMixerLayer + i);
        const uint32_t extraPoolBase = firstPaintLayer + kScenePaintMargin;
        for (uint32_t i = 0; i < kProceduralExtraPoolLayers; ++i)
            proceduralPoolLayers.push_back(extraPoolBase + i);
        proceduralMaterials_ = std::make_unique<ProceduralMaterialGenerator>();
        if (!proceduralMaterials_->initialize(
                this, &textureArrayManager, &materialManager, &materialMixLibrary,
                &brushMap, sourceCount, proceduralPoolLayers)) {
            std::cerr << "[MyApp] procedural material generator failed to initialize\n";
        } else if (proceduralMaterials_->loadProfiles("procedural_materials.bin")) {
            std::cout << "[ProceduralMaterials] loaded persistent profiles "
                         "(procedural_materials.bin)" << std::endl;
            if (std::getenv("VULKAN_SDF_QUALITY") == nullptr)
                settings.proceduralSdf = proceduralMaterials_->quality();
        }
        if (proceduralMaterials_ && proceduralMaterials_->ready()) {
            if (biomeTreeCache_) {
                biomeTreeCache_->setMaterialActivationCallback(
                    [this](int rawBrush) {
                        if (proceduralMaterials_)
                            proceduralMaterials_->requestBrushActivation(rawBrush);
                    });
            }
            if (treeMaterialGeneration_ == 0) {
                ++treeMaterialGeneration_;
                proceduralMaterials_->beginActivationGeneration(
                    treeMaterialGeneration_);
            }
        }
    }

    // Compatibility entry point: run the whole staged bring-up synchronously.
    // VulkanApp::run() does not call this; it pumps setupStep() between frames.
    void setup() override {
        commandManager.subscribe(&commandRouter);
        while (!setupStep()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    // S1: one boot stage per call. Returning false means "poll me again next
    // frame" (the stage started async work and is waiting for it); true means
    // the whole setup is complete.
    bool setupStep() override {
        if (bootStage == BootStage::Env) {
            // Task 27: publish the app-wide memory budget controller to the
            // Vulkan resource tracker / GPU heap accounting before any scene
            // or caches are created.
            memoryBudgetController_.reconfigureFromEnvironment();
            setMemoryBudgetController(&memoryBudgetController_);
            // T9: the [Bench] summary keeps mean/median/p95 over the same
            // ready frames; reserve the percentile sample vectors once here so
            // the steady-state record path never grows them. Long headless
            // matrices fit comfortably in 4096 samples (one per ready frame).
            if (benchReport_ || m7TileLocalBench_) {
                constexpr size_t kBenchSampleReserve = 4096;
                benchGpuSamples_.reserve(kBenchSampleReserve);
                benchCpuUpdateSamples_.reserve(kBenchSampleReserve);
                benchCpuRecordSamples_.reserve(kBenchSampleReserve);
            }
            if (m7TileLocalBench_) {
                constexpr size_t kBenchSampleReserve = 4096;
                m7TraversalSamples_.reserve(kBenchSampleReserve);
                m7GpuSamples_.reserve(kBenchSampleReserve);
                m7SolidShadeSamples_.reserve(kBenchSampleReserve);
                m7WaterShadeSamples_.reserve(kBenchSampleReserve);
            }
            // VULKAN_SETUP_DIAG=1: wall time per stage. The first stamp is the
            // start of the boot, so the first line includes applySetupEnvOverrides.
            setupDiag_ = std::getenv("VULKAN_SETUP_DIAG") != nullptr;
            setupDiagLast_ = std::chrono::steady_clock::now();
            bootStart_ = setupDiagLast_;
            applySetupEnvOverrides();
            setupDiagStep("environment overrides");
            // ImGui is already initialised by VulkanApp; apply the project
            // default (futuristic) as early as possible so the boot panel uses
            // the same style as the full editor.
            ImGuiTheme::apply(settings.uiTheme);
            advanceBoot();
            return false;
        }

        switch (bootStage) {
        case BootStage::SceneInfrastructure:
            createSceneInfrastructure([this](const char* name) { setupDiagStep(name); });
            advanceBoot();
            break;

        case BootStage::WorldAndBrushes:
            createWorldAndBrushes();
            advanceBoot();
            break;

        case BootStage::VegetationRenderer:
            // Must run before setupVegetationTextures: the impostor service
            // shares the wind UBO + descriptor layout created here.
            if (sceneRenderer && sceneRenderer->vegetationRenderer)
                sceneRenderer->vegetationRenderer->init(this);
            setupDiagStep("vegetation renderer init");
            advanceBoot();
            break;

        case BootStage::VegetationTextures:
            setupVegetationTextures();
            setupDiagStep("vegetation textures");
            advanceBoot();
            break;

        case BootStage::TexturesBegin:
            setupTexturesBegin();
            setupDiagStep("texture decode/upload started");
            advanceBoot();
            break;

        case BootStage::TexturesPoll:
            if (!setupTexturesPoll()) return false; // keep presenting frames
            setupDiagStep("texture decode/upload (wall)");
            advanceBoot();
            break;

        case BootStage::TexturesFinish:
            setupTexturesFinish();
            playSetupAlert("setup-textures");
            setupDiagStep("textures + materials");
            advanceBoot();
            break;

        case BootStage::RenderersBegin:
            // Offscreen target scales must be known before the async groups
            // create those targets.
            if (sceneRenderer) {
                sceneRenderer->setVegetationRenderScale(settings.vegetationRenderScale);
                sceneRenderer->beginInit(this, &textureArrayManager);
            }
            setupDiagStep("renderer init groups started");
            advanceBoot();
            break;

        case BootStage::RenderersPoll:
            if (sceneRenderer && !sceneRenderer->pollInit()) return false;
            setupDiagStep("renderer init groups (wall)");
            advanceBoot();
            break;

        case BootStage::RenderersFinish:
            finishRendererInit();
            playSetupAlert("setup-renderers");
            setupDiagStep("renderer post-init (video bind, impostor rewire)");
            advanceBoot();
            break;

        case BootStage::TextureViewer:
            createTextureViewerPanel();
            setupDiagStep("texture viewer");
            advanceBoot();
            break;

        case BootStage::UiWidgets:
            createUiWidgets();
            setupDiagStep("UI widgets");
            advanceBoot();
            break;

        case BootStage::RegisterWidgets:
            registerUiWidgets();
            // All panels the app UI expects now exist; drawFrame() switches
            // from the minimal boot panel to renderImGui() while the last
            // (short) stages finish.
            uiReady = true;
            setupDiagStep("UI registration");
            advanceBoot();
            break;

        case BootStage::InputAndCamera:
            setupInputAndCamera();
            setupDiagStep("input + camera");
            advanceBoot();
            break;

        case BootStage::BrushAndLayerWidgets:
            createBrushAndLayerWidgets();
            setupDiagStep("brush + layer widgets");
            advanceBoot();
            break;

        case BootStage::ProfilingResources:
            createProfilingResources();
            setupDiagStep("profiling resources");
            advanceBoot();
            break;

        case BootStage::ScheduleLoad:
            scheduleInitialSceneLoad();
            playSetupAlert("setup-ready");
            setupDiagStep("schedule initial scene load");
            bootStage = BootStage::Done;
            return true;

        case BootStage::Done:
            return true;

        case BootStage::Env:
            break; // handled above
        }
        return false;
    }

    const char* setupStepName() const override {
        switch (bootStage) {
        case BootStage::Env:                 return "Applying environment overrides";
        case BootStage::SceneInfrastructure: return "Creating scene infrastructure";
        case BootStage::WorldAndBrushes:     return "Creating world and layer handlers";
        case BootStage::VegetationRenderer:  return "Initializing vegetation renderer";
        case BootStage::VegetationTextures:  return "Preparing vegetation textures";
        case BootStage::TexturesBegin:       return "Starting texture decode";
        case BootStage::TexturesPoll:        return "Decoding and uploading scene textures";
        case BootStage::TexturesFinish:      return "Finalizing textures and materials";
        case BootStage::RenderersBegin:      return "Starting renderer pipelines";
        case BootStage::RenderersPoll:       return "Creating renderer pipelines";
        case BootStage::RenderersFinish:     return "Finalizing renderers and pools";
        case BootStage::TextureViewer:       return "Creating texture viewer";
        case BootStage::UiWidgets:           return "Creating UI widgets";
        case BootStage::RegisterWidgets:     return "Registering UI widgets";
        case BootStage::InputAndCamera:      return "Setting up input and camera";
        case BootStage::BrushAndLayerWidgets:return "Creating brush and layer widgets";
        case BootStage::ProfilingResources:  return "Creating profiling resources";
        case BootStage::ScheduleLoad:        return "Scheduling scene content";
        case BootStage::Done:                return "Ready";
        }
        return "Starting up";
    }

    // Called from drawFrame() once per boot frame (events are polled by the
    // run() loop). Gives the user a way out even before input is initialized.
    void updateBoot(float /*deltaTime*/) override {
        // Agent commands are safe to answer while the app is still bringing
        // renderers up: state/camera/layer queries work, scene mutations are
        // rejected with a "not ready" response until setup completes.
        if (agent_) agent_->drainTasks();
        commandManager.processQueued();
        eventManager.processQueued();
        if (!getWindow()) return;
        if (glfwGetKey(getWindow(), GLFW_KEY_ESCAPE) == GLFW_PRESS)
            commandManager.queue(std::make_shared<CloseWindowCommand>());
    }

    // Minimal ImGui panel shown before the full UI exists.
    void renderBootUi() override {
        drawBootPanel(false);
    }

    // S1: if the window is closed (or a stage throws) while an async boot task
    // is in flight, join it before cleanup() destroys the resources it uses.
    void abortSetup() override {
        waitForRaymarchBuild();
        if (textureLoadFuture_.valid()) {
            textureLoadCancel_.store(true, std::memory_order_relaxed);
            try { (void)textureLoadFuture_.get(); } catch (const std::exception& e) {
                std::cerr << "[MyApp::abortSetup] texture load failed: " << e.what() << "\n";
            } catch (...) {
                std::cerr << "[MyApp::abortSetup] texture load failed (unknown)\n";
            }
        }
        if (sceneRenderer && sceneRenderer->initStarted()) {
            while (!sceneRenderer->pollInit())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            // Futures are ready, so no renderer worker is still using device
            // resources. A partially finished init is safe to tear down: every
            // created object was registered with the resource manager.
        }
    }

    // ── setup() sections ─────────────────────────────────────────────────────
    void advanceBoot() {
        bootStage = static_cast<BootStage>(static_cast<uint32_t>(bootStage) + 1u);
    }

    // Headless deterministic Earth atmosphere/cloud overrides
    // (VULKAN_EARTH_DENSITY, VULKAN_EARTH_VISIBILITY_KM,
    // VULKAN_EARTH_CLOUD_COVERAGE, VULKAN_EARTH_CLOUD_ALTITUDE,
    // VULKAN_EARTH_CLOUD_DENSITY, VULKAN_EARTH_WEATHER).
    void applyEarthAtmosphereEnvOverrides() {
        if (const char* env = std::getenv("VULKAN_EARTH_DENSITY"))
            earthAtmosphereOverrides_.atmosphereDensityScale = std::clamp(
                static_cast<float>(std::atof(env)), 0.0f, 4.0f);
        if (const char* env = std::getenv("VULKAN_EARTH_VISIBILITY_KM"))
            earthAtmosphereOverrides_.visibilityKm = std::clamp(
                static_cast<float>(std::atof(env)), 0.5f, 300.0f);
        if (const char* env = std::getenv("VULKAN_EARTH_CLOUD_COVERAGE"))
            earthAtmosphereOverrides_.cloudCoverageScale = std::clamp(
                static_cast<float>(std::atof(env)), 0.0f, 4.0f);
        if (const char* env = std::getenv("VULKAN_EARTH_CLOUD_ALTITUDE"))
            earthAtmosphereOverrides_.cloudAltitudeOffsetMeters = std::clamp(
                static_cast<float>(std::atof(env)), -2000.0f, 30000.0f);
        if (const char* env = std::getenv("VULKAN_EARTH_CLOUD_DENSITY"))
            earthAtmosphereOverrides_.cloudDensityScale = std::clamp(
                static_cast<float>(std::atof(env)), 0.0f, 4.0f);
        if (const char* env = std::getenv("VULKAN_EARTH_WEATHER")) {
            EarthWeatherState state;
            if (earthWeatherStateFromString(env, state)) {
                earthAtmosphereOverrides_.weatherState =
                    static_cast<float>(static_cast<int>(state));
            } else {
                earthAtmosphereOverrides_.weatherState = std::clamp(
                    static_cast<float>(std::atof(env)), 0.0f,
                    static_cast<float>(static_cast<int>(EarthWeatherState::Count) - 1));
            }
        }
        if (const char* env = std::getenv("VULKAN_EARTH_ATMOSPHERE")) {
            if (env[0] == '0')
                earthAtmosphereOverrides_.atmosphereDensityScale = 0.0f;
        }
    }

    // Headless overrides for the atmosphere block (tests / benchmarks).
    // Runs once, right after SceneRenderer creates its AtmosphereSettings, so
    // the authored defaults stay the single source of truth for interactive
    // use while scripts can drive a deterministic A/B.
    //   VULKAN_ATMOSPHERE=0|1          master gate
    //   VULKAN_ATMOSPHERE_RAYS=0|1     cloud-shadowed atmospheric rays
    //                                  (implied on by either atmosphere env
    //                                   override unless explicitly disabled)
    //   VULKAN_FOG_DENSITY=<1/m>       height-fog density at the reference alt
    //   VULKAN_FOG_DISTANCE=<1/m>      homogeneous distance-fog density
    //   VULKAN_FOG_ALTITUDE=<m>        reference altitude
    //   VULKAN_FOG_FALLOFF=<1/m>       height falloff (0 = homogeneous)
    //   VULKAN_FOG_COLOR=r,g,b         fog tint
    //   VULKAN_FOG_NOISE=<0..0.8>      procedural patchiness
    //   VULKAN_SCATTER=<scale>         Rayleigh/Mie multiplier
    //   VULKAN_SCATTER_STRENGTH=<0..1> sky <-> physical blend
    //   VULKAN_MIE_G=<-0.95..0.95>     Henyey-Greenstein anisotropy
    //   VULKAN_CLOUD_SOFTNESS=<m>      cloud penumbra width
    //   VULKAN_ATMOSPHERE_QUALITY=low|medium|high|ultra
    //   VULKAN_ATMOSPHERE_MODEL=physical|artistic
    //   VULKAN_ABSORPTION=<0..4>       ozone absorption multiplier
    //   VULKAN_MULTI_SCATTER=<0..2>    multiple-scattering approximation
    //   VULKAN_SKY_EXPOSURE=<x>        physical sky LUT exposure
    //   VULKAN_SUN_ATTENUATION=<0..1>  direct sun LUT extinction strength
    //   VULKAN_AMBIENT_SKY=<0..1>      ambient sky tint strength
    //   VULKAN_LOCAL_FOG_DENSITY=<1/m> terrain-aware/valley fog density
    //   VULKAN_LOCAL_FOG_HEIGHT=<m>    local fog scale height above terrain
    //   VULKAN_LOCAL_FOG_RANGE=<m>     local fog integration range
    void applyAtmosphereEnvOverrides() {
        if (!sceneRenderer) return;
        AtmosphereSettings& a = sceneRenderer->getAtmosphereSettings();
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE"))
            a.enabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_RAYS"))
            a.raysEnabled = env[0] != '0';
        else if (std::getenv("VULKAN_ATMOSPHERE") ||
                 std::getenv("VULKAN_ATMOSPHERE_QUALITY")) {
            // An explicit atmosphere A/B request expects the full reference
            // look; the Minimal preset's no-rays default does not override
            // headless scripts that opted into the atmosphere.
            a.raysEnabled = true;
        }
        if (const char* env = std::getenv("VULKAN_FOG_DENSITY"))
            a.density = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_FOG_DISTANCE"))
            a.distanceDensity = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_FOG_ALTITUDE"))
            a.referenceAltitude = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_FOG_FALLOFF"))
            a.heightFalloff = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_FOG_COLOR")) {
            float r = 0.0f, g = 0.0f, b = 0.0f;
            if (std::sscanf(env, "%f,%f,%f", &r, &g, &b) == 3) a.color = glm::vec3(r, g, b);
        }
        if (const char* env = std::getenv("VULKAN_FOG_NOISE"))
            a.noiseStrength = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 0.8f);
        if (const char* env = std::getenv("VULKAN_SCATTER"))
            a.scatteringScale = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_SCATTER_STRENGTH"))
            a.scatteringStrength = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
        if (const char* env = std::getenv("VULKAN_MIE_G"))
            a.mieAnisotropy = std::clamp(static_cast<float>(std::atof(env)), -0.95f, 0.95f);
        if (const char* env = std::getenv("VULKAN_CLOUD_SOFTNESS"))
            a.cloudShadowSoftness = std::max(0.0f, static_cast<float>(std::atof(env)));
        // Sky warmth (sunset/sunrise horizon tint). This is the SkySettings
        // knob the atmosphere's in-scatter inherits, so the reference sunrise
        // scene exercises the warm-horizon path with it.
        if (const char* env = std::getenv("VULKAN_SKY_WARMTH"))
            sceneRenderer->getSkySettings().warmth =
                std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_QUALITY")) {
            const std::string q(env);
            if (q == "low") a.quality = AtmosphereQuality::Low;
            else if (q == "high") a.quality = AtmosphereQuality::High;
            else if (q == "ultra") a.quality = AtmosphereQuality::Ultra;
            else a.quality = AtmosphereQuality::Medium;
        }
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_MODEL")) {
            const std::string m(env);
            a.model = (m == "artistic" || m == "gradient")
                ? AtmosphereModel::ArtisticGradient
                : AtmosphereModel::PhysicalScattering;
        }
        if (const char* env = std::getenv("VULKAN_ABSORPTION"))
            a.absorption = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_MULTI_SCATTER"))
            a.multiScattering = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_SKY_EXPOSURE"))
            a.skyExposure = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_SUN_ATTENUATION"))
            a.sunAttenuation = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
        if (const char* env = std::getenv("VULKAN_AMBIENT_SKY"))
            a.ambientSkyLight = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
        if (const char* env = std::getenv("VULKAN_LOCAL_FOG_DENSITY"))
            a.localFogDensity = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_LOCAL_FOG_HEIGHT"))
            a.localFogHeight = std::max(1.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_LOCAL_FOG_RANGE"))
            a.localFogRange = std::max(1.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_MODE")) {
            AtmosphereScaleMode scaleMode;
            if (atmosphereScaleModeFromString(env, scaleMode)) {
                a.scaleMode = scaleMode;
            } else {
                a.scaleMode = std::atoi(env) != 0 ? AtmosphereScaleMode::PlanetScale
                                                  : AtmosphereScaleMode::LocalWorld;
            }
        }
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_PLANET_RADIUS"))
            a.planetRadiusKm = std::clamp(static_cast<float>(std::atof(env)), 100.0f, 30000.0f);
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_THICKNESS"))
            a.atmosphereThicknessKm = std::clamp(static_cast<float>(std::atof(env)), 5.0f, 500.0f);
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_AEROSOL"))
            a.aerosolDensity = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 4.0f);
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_VISIBILITY"))
            a.visibilityKm = std::clamp(static_cast<float>(std::atof(env)), 1.0f, 200.0f);
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_CLOUD_ATTEN"))
            a.cloudAtmosphereAttenuation = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
        // Atmospheric SDF headless A/B (same live block the weather tab edits).
        AtmosphericSdfSettings& sdf = a.atmosphericSdf;
        if (const char* env = std::getenv("VULKAN_ATM_SDF"))
            sdf.enabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_ATM_SDF_SURFACE")) {
            const std::string mode(env);
            sdf.surfaceMode = (mode == "water")
                ? AtmosphericSdfSurfaceMode::Water
                : AtmosphericSdfSurfaceMode::Solid;
        }
        if (const char* env = std::getenv("VULKAN_ATM_SDF_BRUSH"))
            sdf.brushIndex = std::clamp(std::atoi(env), 0, 255);
        if (const char* env = std::getenv("VULKAN_ATM_SDF_POSITION"))
            sdf.positionMode = std::clamp(std::atoi(env), 0, 2);
        if (const char* env = std::getenv("VULKAN_ATM_SDF_FBM_FREQ"))
            sdf.fbmFrequency = std::clamp(static_cast<float>(std::atof(env)),
                                          0.01f, 8.0f);
        if (const char* env = std::getenv("VULKAN_ATM_SDF_FBM_OCTAVES"))
            sdf.fbmOctaves = std::clamp(std::atoi(env), 1, 8);
        if (const char* env = std::getenv("VULKAN_ATM_SDF_MASK")) {
            const std::string mode(env);
            if (mode == "ridged" || mode == "2")
                sdf.maskMode = AtmosphericSdfMaskMode::RidgedPerlin;
            else if (mode == "perlin" || mode == "1")
                sdf.maskMode = AtmosphericSdfMaskMode::Perlin;
            else if (mode == "disabled" || mode == "0")
                sdf.maskMode = AtmosphericSdfMaskMode::Disabled;
            else
                sdf.maskMode = static_cast<AtmosphericSdfMaskMode>(
                    std::clamp(std::atoi(env), 0, 2));
        }
        if (const char* env = std::getenv("VULKAN_ATM_SDF_MASK_FREQ"))
            sdf.maskFrequency = std::clamp(static_cast<float>(std::atof(env)),
                                           0.001f, 4.0f);
        if (const char* env = std::getenv("VULKAN_ATM_SDF_MASK_OCTAVES"))
            sdf.maskOctaves = std::clamp(std::atoi(env), 1, 8);
        if (const char* env = std::getenv("VULKAN_ATM_SDF_MASK_THRESHOLD"))
            sdf.maskThreshold = std::clamp(static_cast<float>(std::atof(env)),
                                           0.0f, 1.0f);
        if (const char* env = std::getenv("VULKAN_ATM_SDF_MASK_SCALE"))
            sdf.maskMinScale = std::clamp(static_cast<float>(std::atof(env)),
                                          0.05f, 1.0f);
        std::cout << "[MyApp] atmosphere: enabled=" << (a.enabled ? 1 : 0)
                  << " rays=" << (a.raysEnabled ? 1 : 0)
                  << " density=" << a.density
                  << " distance=" << a.distanceDensity
                  << " altitude=" << a.referenceAltitude
                  << " falloff=" << a.heightFalloff
                  << " scatter=" << a.scatteringScale
                  << " strength=" << a.scatteringStrength
                  << " model=" << (a.model == AtmosphereModel::PhysicalScattering ? "physical" : "artistic")
                  << " absorption=" << a.absorption
                  << " multiScatter=" << a.multiScattering
                  << " skyExposure=" << a.skyExposure
                  << " localFog=" << a.localFogDensity
                  << " quality=" << static_cast<int>(a.quality)
                  << " atmSdf=" << (sdf.enabled ? 1 : 0)
                  << " atmSdfSurface="
                  << (sdf.surfaceMode == AtmosphericSdfSurfaceMode::Water
                          ? "water" : "solid")
                  << " atmSdfBrush=" << sdf.brushIndex
                  << " atmSdfPosition=" << sdf.positionMode
                  << " atmSdfMask=" << static_cast<int>(sdf.maskMode)
                  << " atmSdfMaskThreshold=" << sdf.maskThreshold
                  << " atmSdfMaskScale=" << sdf.maskMinScale << std::endl;
    }

    // Headless overrides for volumetric sunlight (tests / benchmarks).
    // Mirrors the Volumetric Lighting panel: a named preset selects a complete
    // state, then individual knobs override fields for focused A/B runs.
    //   VULKAN_VOLUMETRIC=0|1                 master gate
    //   VULKAN_VOLUMETRIC_PRESET=<name|0..7>  preset name/index
    //   VULKAN_VOLUMETRIC_DEBUG=<name|0..6>   debug view selector
    //   VULKAN_VOLUMETRIC_{INTENSITY,SCATTERING,DISTANCE,DENSITY,RESOLUTION,
    //     SAMPLES,SUN_SCATTERING,SHADOW_DISTANCE,SHADOW_SOFTNESS,SHADOW_STEPS,
    //     SHADOW_CELL,SHAFT_INTENSITY,SHAFT_CONTRAST,SHAFT_ANISOTROPY,RAYLEIGH,
    //     MIE,MIE_G,FORWARD,BACKWARD,HOMOGENEOUS_FOG,SCALE_HEIGHT,
    //     REFERENCE_ALTITUDE,LOCAL_DENSITY,LOCAL_RANGE,CLOUD_STRENGTH,
    //     TEMPORAL_HISTORY,DEPTH_REJECTION} = numeric field overrides
    //   VULKAN_VOLUMETRIC_{CREPUSCULAR,SUN_SHADOWS,CLOUD_SHADOWS,TEMPORAL}
    //     = 0|1 toggles
    //   VULKAN_VOLUMETRIC_COLOR=r,g,b
    void applyVolumetricEnvOverrides() {
        VolumetricSunlightSettings& s = settings.volumetricSunlight;
        auto parsePreset = [](const char* text, VolumetricSunlightPreset& out) {
            if (!text || !*text) return false;
            std::string value(text);
            for (char& c : value) c = static_cast<char>(std::tolower(
                static_cast<unsigned char>(c)));
            for (int i = 0; i < kVolumetricSunlightPresetCount; ++i) {
                const auto preset = static_cast<VolumetricSunlightPreset>(i);
                if (value == volumetricSunlightPresetName(preset) ||
                    value == std::to_string(i)) {
                    out = preset;
                    return true;
                }
            }
            if (value == "subtle") out = VolumetricSunlightPreset::SubtleClearAtmosphere;
            else if (value == "bright") out = VolumetricSunlightPreset::BrightSunlight;
            else if (value == "forest") out = VolumetricSunlightPreset::ForestSunbeams;
            else if (value == "indoor") out = VolumetricSunlightPreset::IndoorWindowRays;
            else if (value == "mist" || value == "misty")
                out = VolumetricSunlightPreset::MistyMorning;
            else if (value == "dense") out = VolumetricSunlightPreset::DenseFog;
            else if (value == "cinematic")
                out = VolumetricSunlightPreset::CinematicGodRays;
            else if (value == "off") out = VolumetricSunlightPreset::Disabled;
            else return false;
            return true;
        };
        if (const char* env = std::getenv("VULKAN_VOLUMETRIC_PRESET")) {
            VolumetricSunlightPreset preset = VolumetricSunlightPreset::Disabled;
            if (parsePreset(env, preset))
                applyVolumetricSunlightPreset(s, preset);
            else
                std::cerr << "[MyApp] unknown VULKAN_VOLUMETRIC_PRESET='" << env
                          << "'" << std::endl;
        }
        if (const char* env = std::getenv("VULKAN_VOLUMETRIC")) {
            if (env[0] == '0') {
                s.enabled = false;
            } else {
                if (!s.enabled && std::getenv("VULKAN_VOLUMETRIC_PRESET") == nullptr) {
                    applyVolumetricSunlightPreset(
                        s, VolumetricSunlightPreset::SubtleClearAtmosphere);
                }
                s.enabled = true;
            }
        }
        if (const char* env = std::getenv("VULKAN_VOLUMETRIC_DEBUG")) {
            bool parsed = false;
            std::string value(env);
            for (char& c : value) c = static_cast<char>(std::tolower(
                static_cast<unsigned char>(c)));
            for (int i = 0; i < kVolumetricDebugViewCount; ++i) {
                const auto view = static_cast<VolumetricDebugView>(i);
                if (value == volumetricDebugViewName(view) ||
                    value == std::to_string(i)) {
                    s.debugView = view;
                    parsed = true;
                    break;
                }
            }
            if (!parsed && !value.empty()) {
                s.debugView = static_cast<VolumetricDebugView>(
                    std::clamp(std::atoi(env), 0, kVolumetricDebugViewCount - 1));
            }
        }
        auto envFloat = [](const char* name, float& out) {
            if (const char* v = std::getenv(name))
                out = static_cast<float>(std::atof(v));
        };
        auto envInt = [](const char* name, int& out) {
            if (const char* v = std::getenv(name)) out = std::atoi(v);
        };
        auto envBool = [](const char* name, bool& out) {
            if (const char* v = std::getenv(name)) out = v[0] != '0';
        };
        envFloat("VULKAN_VOLUMETRIC_INTENSITY", s.intensity);
        envFloat("VULKAN_VOLUMETRIC_SCATTERING", s.scattering);
        envFloat("VULKAN_VOLUMETRIC_DISTANCE", s.maxDistance);
        envFloat("VULKAN_VOLUMETRIC_DENSITY", s.density);
        envFloat("VULKAN_VOLUMETRIC_RESOLUTION", s.resolutionScale);
        envInt("VULKAN_VOLUMETRIC_SAMPLES", s.samples);
        envFloat("VULKAN_VOLUMETRIC_EARLY_OUT", s.earlyOutTransmittance);
        envFloat("VULKAN_VOLUMETRIC_SUN_SCATTERING", s.sunScattering);
        envBool("VULKAN_VOLUMETRIC_SUN_SHADOWS", s.sunShadows);
        envFloat("VULKAN_VOLUMETRIC_SHADOW_DISTANCE", s.shadowMaxDistance);
        envFloat("VULKAN_VOLUMETRIC_SHADOW_SOFTNESS", s.shadowSoftness);
        envInt("VULKAN_VOLUMETRIC_SHADOW_STEPS", s.shadowSteps);
        envFloat("VULKAN_VOLUMETRIC_SHADOW_CELL", s.shadowCellSize);
        envFloat("VULKAN_VOLUMETRIC_SHAFT_INTENSITY", s.shaftIntensity);
        envFloat("VULKAN_VOLUMETRIC_SHAFT_CONTRAST", s.shaftContrast);
        envFloat("VULKAN_VOLUMETRIC_SHAFT_ANISOTROPY", s.shaftAnisotropy);
        envFloat("VULKAN_VOLUMETRIC_RAYLEIGH", s.rayleigh);
        envFloat("VULKAN_VOLUMETRIC_MIE", s.mie);
        envFloat("VULKAN_VOLUMETRIC_MIE_G", s.mieAnisotropy);
        envFloat("VULKAN_VOLUMETRIC_FORWARD", s.forwardScattering);
        envFloat("VULKAN_VOLUMETRIC_BACKWARD", s.backwardScattering);
        if (const char* env = std::getenv("VULKAN_VOLUMETRIC_COLOR")) {
            float r = 1.0f, g = 1.0f, b = 1.0f;
            if (std::sscanf(env, "%f,%f,%f", &r, &g, &b) == 3)
                s.color = glm::vec3(r, g, b);
        }
        envFloat("VULKAN_VOLUMETRIC_HOMOGENEOUS_FOG", s.homogeneousFog);
        envFloat("VULKAN_VOLUMETRIC_SCALE_HEIGHT", s.scaleHeight);
        envFloat("VULKAN_VOLUMETRIC_REFERENCE_ALTITUDE", s.referenceAltitude);
        envFloat("VULKAN_VOLUMETRIC_LOCAL_DENSITY", s.localDensity);
        envFloat("VULKAN_VOLUMETRIC_LOCAL_RANGE", s.localRange);
        envBool("VULKAN_VOLUMETRIC_CREPUSCULAR", s.crepuscular);
        envBool("VULKAN_VOLUMETRIC_CLOUD_SHADOWS", s.cloudShadows);
        envFloat("VULKAN_VOLUMETRIC_CLOUD_STRENGTH", s.cloudShadowStrength);
        envBool("VULKAN_VOLUMETRIC_TEMPORAL", s.temporalEnabled);
        envFloat("VULKAN_VOLUMETRIC_TEMPORAL_HISTORY", s.temporalHistory);
        envFloat("VULKAN_VOLUMETRIC_DEPTH_REJECTION", s.depthRejection);
        sanitizeVolumetricSunlightSettings(s);
        std::cout << "[MyApp] volumetric sunlight: enabled=" << (s.enabled ? 1 : 0)
                  << " crepuscular=" << (s.crepuscular ? 1 : 0)
                  << " intensity=" << s.intensity
                  << " scattering=" << s.scattering
                  << " distance=" << s.maxDistance
                  << " density=" << s.density
                  << " resolution=" << s.resolutionScale
                  << " samples=" << s.samples
                  << " sunShadows=" << (s.sunShadows ? 1 : 0)
                  << " shaft=" << s.shaftIntensity << "/" << s.shaftContrast
                  << " debug=" << volumetricDebugViewName(s.debugView)
                  << std::endl;
    }

    // Headless boot preset selector: VULKAN_GRAPHICS_QUALITY=maximum|minimal.
    // Returns false when unset (the interactive default stays Minimal).
    static bool headlessGraphicsQuality(GraphicsQuality& quality) {
        const char* env = std::getenv("VULKAN_GRAPHICS_QUALITY");
        if (!env) return false;
        const std::string preset(env);
        quality = (preset == "maximum" || preset == "max" || preset == "1")
            ? GraphicsQuality::Maximum : GraphicsQuality::Minimal;
        return true;
    }

    // Graphics presets edit the global Settings gates through the command and
    // then the two renderer-owned masters that are deliberately not in
    // Settings: atmospheric rays (AtmosphereSettings) and wind
    // (VegetationRenderer's WindSettings). Both remain editable in their
    // weather widgets, so a checkbox can still override the active preset.
    void applyGraphicsPreset(GraphicsQuality quality) {
        applyGraphicsPreset(quality, true);
    }

    void applyGraphicsPreset(GraphicsQuality quality, bool applyProfileSettings) {
        if (applyProfileSettings) {
            GraphicsSettingsCommand command(quality);
            command.execute(settings);
            activeSettingsDocument_.settings = settings;
            activeSettingsDocument_.graphicsMode =
                quality == GraphicsQuality::Maximum ? "maximum" : "minimal";
        }
        // Headless gates win over the preset (applySetupEnvOverrides runs
        // before the boot preset; these must also override Maximum for
        // reproducible headless A/Bs).
        if (const char* env = std::getenv("VULKAN_TEXTURE_ARRAY_SIZE")) {
            settings.textureArraySize =
                std::clamp(std::atoi(env), 256, 4096);
        }
        if (std::getenv("VULKAN_NO_SHADOWS") != nullptr) settings.enableShadows = false;
        if (std::getenv("VULKAN_SHADOWS") != nullptr) settings.enableShadows = true;
        if (std::getenv("VULKAN_NO_REFLECTIONS") != nullptr) settings.enableReflections = false;
        if (const char* env = std::getenv("VULKAN_REFLECTIONS"))
            settings.enableReflections = env[0] != '0';
        if (std::getenv("VULKAN_NO_REFRACTIONS") != nullptr) settings.enableRefractions = false;
        if (const char* env = std::getenv("VULKAN_REFRACTIONS"))
            settings.enableRefractions = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_DIFFUSE_GI"))
            settings.diffuseGIEnabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_CLOUDS"))
            settings.cloudsEnabled = env[0] != '0';
        if (const char* em = std::getenv("VULKAN_GRASS_MODE"); em && *em) {
            std::string m(em);
            if (m == "sdf") settings.grassMode = Settings::GrassMode::Sdf;
            else if (m == "bladed") settings.grassMode = Settings::GrassMode::Bladed;
            else settings.grassMode = Settings::GrassMode::None;
        } else if (const char* env = std::getenv("VULKAN_GRASS")) {
            settings.grassMode = env[0] != '0'
                ? Settings::GrassMode::Bladed : Settings::GrassMode::None;
        }
        if (std::getenv("VULKAN_NO_VEG") != nullptr) {
            settings.grassMode = Settings::GrassMode::None;
            settings.vegetationEnabled = false;
            settings.sdfVegetation.enabled = false;
        }
        if (const char* env = std::getenv("VULKAN_DROPLETS")) {
            if (env[0] != '0') {
                settings.dropletsEnabled = true;
                settings.dropletStats = true;
            } else {
                settings.dropletsEnabled = false;
            }
        }
        if (std::getenv("VULKAN_NO_DROPLETS") != nullptr) settings.dropletsEnabled = false;
        if (const char* env = std::getenv("VULKAN_WIND_RAYMARCH"))
            settings.windRaymarchEnabled = env[0] != '0';
        // The scene-server lifecycle is process-level headless intent, like the
        // gates above: applying a Minimal/Maximum profile must not silently
        // clear --serve / VULKAN_SERVE (required for Maximum agent captures).
        if (const char* env = std::getenv("VULKAN_SERVE")) {
            if (env[0] != '0') settings.serveScene = true;
        }
        if (const char* env = std::getenv("VULKAN_SERVE_PORT")) {
            settings.serveScenePort =
                std::clamp(std::atoi(env), 1024, 65535);
        }
        // Displacement overrides win over the preset (Minimal is flat,
        // Maximum displaces). The focused pattern/blend test scenes author
        // displaced materials directly, so they opt in unless explicitly
        // disabled with VULKAN_DISPLACEMENT=0.
        if (const char* env = std::getenv("VULKAN_DISPLACEMENT")) {
            settings.displacementEnabled = env[0] != '0';
        } else if (std::getenv("VULKAN_PATTERN_TEST") != nullptr ||
                   std::getenv("VULKAN_BLEND_TEST") != nullptr) {
            settings.displacementEnabled = true;
        }
        if (const char* env = std::getenv("VULKAN_DEBUG_MODE"))
            settings.debugMode = static_cast<int>(debugModeFromInt(std::atoi(env)));
        if (const char* env = std::getenv("VULKAN_TESSELLATION")) {
            settings.tessellationEnabled = env[0] != '0';
        }
        // The dedicated SDF Materials test scene always exercises live 3D SDF
        // geometry unless displacement is explicitly disabled.
        if (std::getenv("VULKAN_SDF_MATERIALS_TEST") != nullptr ||
            std::getenv("VULKAN_SDF_MATERIAL_SCENE") != nullptr) {
            if (std::getenv("VULKAN_DISPLACEMENT") == nullptr)
                settings.displacementEnabled = true;
        }
        if (std::getenv("VULKAN_PROCEDURAL_TEXTURE_LAB") != nullptr ||
            std::getenv("VULKAN_LAB_SCENE") != nullptr) {
            if (std::getenv("VULKAN_DISPLACEMENT") == nullptr)
                settings.displacementEnabled = true;
        }
        // The realism scene's material heights are live-displaced only when
        // its optional procedural-material path is requested (its default
        // loaded-material scene stays on the fast flat pipelines).
        if (std::getenv("VULKAN_REALISM_TEST") != nullptr &&
            std::getenv("VULKAN_REALISM_PROCEDURAL") != nullptr &&
            std::getenv("VULKAN_DISPLACEMENT") == nullptr) {
            settings.displacementEnabled = true;
        }
        if (const char* env = std::getenv("VULKAN_DISPLACEMENT_AO"))
            settings.displacementAOEnabled = env[0] != '0';
        // Procedural SDF material quality preset override for headless tests
        // and the AMD Radeon 680M benchmark matrix:
        // VULKAN_SDF_QUALITY=performance|balanced|high|ultra.
        if (const char* env = std::getenv("VULKAN_SDF_QUALITY")) {
            const std::string q = env;
            ProceduralSdfQuality qualityPreset = ProceduralSdfQuality::Balanced;
            if (q == "performance" || q == "Performance")
                qualityPreset = ProceduralSdfQuality::Performance;
            else if (q == "high" || q == "High" || q == "high-quality")
                qualityPreset = ProceduralSdfQuality::HighQuality;
            else if (q == "ultra" || q == "Ultra" || q == "ultra-quality")
                qualityPreset = ProceduralSdfQuality::UltraQuality;
            settings.proceduralSdf = ProceduralSdfSettings::preset(qualityPreset);
        }
        if (!sceneRenderer) return;
        const bool maximum = quality == GraphicsQuality::Maximum;
        sceneRenderer->getAtmosphereSettings().raysEnabled = maximum;
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_RAYS"))
            sceneRenderer->getAtmosphereSettings().raysEnabled = env[0] != '0';
        if (sceneRenderer->vegetationRenderer) {
            sceneRenderer->vegetationRenderer->getWindSettings().enabled = maximum;
        }
    }

    // Headless cloud overrides for the reference scenes (docs/handbook/chapters/world/19-weather-sky-atmosphere-lighting.tex
    // §Reference scenes). Applied once, next to the atmosphere overrides.
    //   VULKAN_CLOUD_COVERAGE=<0..1>  sets all three tier coverages
    //   VULKAN_CLOUD_SHADOW=<0..1>    CloudSettings::shadowStrength
    //   VULKAN_CLOUD_TIME=<seconds>   freeze the shared environment clock
    //                                 (stationary clouds/water waves/dust and
    //                                 src/world/vegetation/foliage sway, no wind drift)
    void applyCloudEnvOverrides() {
        if (!sceneRenderer) return;
        CloudSettings& c = sceneRenderer->getCloudSettings();
        if (const char* env = std::getenv("VULKAN_CLOUD_COVERAGE")) {
            const float v = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
            c.lowCoverage = v;
            c.midCoverage = v * 0.80f;
            c.highCoverage = v * 0.70f;
        }
        if (const char* env = std::getenv("VULKAN_CLOUD_SHADOW"))
            c.shadowStrength = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
        if (const char* env = std::getenv("VULKAN_CLOUD_TIME"))
            cloudTimeFreeze_ = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_CLOUD_DRIFT")) {
            float dx = 0.0f, dz = 0.0f;
            if (std::sscanf(env, "%f,%f", &dx, &dz) == 2) {
                cloudDriftOverride_ = true;
                cloudDriftValue_ = glm::vec2(dx, dz);
            }
        }
        // Phase 1 morphology overrides: profiles by slug or numeric id.
        auto parseMorph = [](const char* env, CloudMorphologySettings& m) {
            CloudMorphologyProfile profile;
            if (cloudMorphologyProfileFromString(env, profile)) {
                m.profile = profile;
            }
        };
        if (const char* env = std::getenv("VULKAN_CLOUD_MORPHOLOGY")) {
            parseMorph(env, c.lowMorphology);
            parseMorph(env, c.midMorphology);
            parseMorph(env, c.highMorphology);
        }
        if (const char* env = std::getenv("VULKAN_CLOUD_MORPHOLOGY_LOW"))
            parseMorph(env, c.lowMorphology);
        if (const char* env = std::getenv("VULKAN_CLOUD_MORPHOLOGY_MID"))
            parseMorph(env, c.midMorphology);
        if (const char* env = std::getenv("VULKAN_CLOUD_MORPHOLOGY_HIGH"))
            parseMorph(env, c.highMorphology);
        auto morphValue = [&](const char* name, float& field, float lo,
                              float hi) {
            if (const char* env = std::getenv(name)) {
                field = std::clamp(static_cast<float>(std::atof(env)), lo, hi);
            }
        };
        morphValue("VULKAN_CLOUD_MORPH_SCALE", c.lowMorphology.formationScale,
                   0.35f, 2.0f);
        morphValue("VULKAN_CLOUD_MORPH_VERTICAL",
                   c.lowMorphology.verticalDevelopment, 0.0f, 1.5f);
        morphValue("VULKAN_CLOUD_MORPH_LOBE", c.lowMorphology.lobeScale,
                   0.4f, 1.8f);
        morphValue("VULKAN_CLOUD_MORPH_COMPLEXITY",
                   c.lowMorphology.structuralComplexity, 0.0f, 1.0f);
        morphValue("VULKAN_CLOUD_MORPH_ANVIL",
                   c.lowMorphology.anvilDevelopment, 0.0f, 1.0f);
        morphValue("VULKAN_CLOUD_MORPH_EROSION",
                   c.lowMorphology.edgeErosion, 0.0f, 1.0f);
        morphValue("VULKAN_CLOUD_MORPH_VARIATION",
                   c.lowMorphology.internalDensityVariation, 0.0f, 1.0f);
        c.lowMorphology.sanitize();
        c.midMorphology.sanitize();
        c.highMorphology.sanitize();
        morphValue("VULKAN_CLOUD_DIRECT_LIGHT", c.directLightIntensity, 0.0f, 3.0f);
        morphValue("VULKAN_CLOUD_MULTI_SCATTER", c.multipleScattering, 0.0f, 1.0f);
        morphValue("VULKAN_CLOUD_INTERNAL_ATTEN", c.internalLightAttenuation, 0.0f, 2.5f);
        morphValue("VULKAN_CLOUD_DENSITY_LIGHT", c.densityLightingResponse, 0.0f, 1.0f);
        morphValue("VULKAN_CLOUD_AMBIENT_SKY", c.ambientSkyContribution, 0.0f, 2.0f);
        morphValue("VULKAN_CLOUD_MOON_LIGHT", c.moonlightContribution, 0.0f, 2.0f);
        morphValue("VULKAN_CLOUD_LIGHTNING_LIGHT", c.lightningIllumination, 0.0f, 3.0f);
        morphValue("VULKAN_CLOUD_LOD_PIXELS", c.lodFeaturePixels, 0.25f, 12.0f);
        morphValue("VULKAN_CLOUD_LOD_WIDTH", c.lodTransitionWidth, 0.1f, 1.8f);
        morphValue("VULKAN_CLOUD_LOD_CLOSE", c.lodCloseDetail, 0.05f, 1.0f);
        morphValue("VULKAN_CLOUD_LOD_MEDIUM", c.lodMediumDetail, 0.05f, 1.0f);
        morphValue("VULKAN_CLOUD_LOD_DISTANT", c.lodDistantQuality, 0.0f, 1.0f);
        morphValue("VULKAN_CLOUD_SHADOW_DETAIL", c.shadowDetail, 0.0f, 1.0f);
        morphValue("VULKAN_CLOUD_SHADOW_DEPTH", c.cloudShadowOpticalDepth, 0.0f, 2.0f);
        morphValue("VULKAN_CLOUD_SHADOW_FLOOR", c.cloudShadowOverlapFloor, 0.0f, 0.5f);
        std::cout << "[MyApp] clouds: coverage=" << c.lowCoverage << "/"
                  << c.midCoverage << "/" << c.highCoverage
                  << " shadow=" << c.shadowStrength
                  << " freezeTime=" << cloudTimeFreeze_
                  << " driftOverride=" << (cloudDriftOverride_ ? 1 : 0)
                  << " drift=" << cloudDriftValue_.x << "," << cloudDriftValue_.y
                  << " lowMorph="
                  << cloudMorphologyProfileSlug(c.lowMorphology.profile)
                  << " scale=" << c.lowMorphology.formationScale
                  << " vertical=" << c.lowMorphology.verticalDevelopment
                  << " anvil=" << c.lowMorphology.anvilDevelopment
                  << std::endl;
    }

    // Headless sun override: VULKAN_SUN="azimuth,elevation[,intensity]" in
    // degrees, using the Light direction-space convention of the test scripts
    // (a sun ABOVE the horizon has a negative elevation). The optional third
    // value replaces the directional intensity; 0 disables the residual
    // time-of-day sun so Moonlight captures isolate the lunar source. Re-applied
    // after the weather system pushes its default look so an explicit env
    // request wins.
    void applySunEnvOverride() {
        if (const char* sun = std::getenv("VULKAN_SUN")) {
            float azi = 0.0f, elev = 0.0f, intensity = 0.0f;
            const int parsed = std::sscanf(sun, "%f,%f,%f", &azi, &elev, &intensity);
            if (parsed >= 2) {
                if (lighting::DirectionalLight* primary = activeDirectionalLight()) {
                    primary->setFromSpherical(azi, elev);
                    if (parsed >= 3)
                        primary->setIntensity(std::max(intensity, 0.0f));
                }
            }
        }
        if (const char* drift = std::getenv("VULKAN_SUN_DRIFT")) {
            sunDriftRate_ = static_cast<float>(std::atof(drift));
            sunDriftActive_ = std::fabs(sunDriftRate_) > 1.0e-6f;
            sunDriftCaptured_ = false;
            sunDriftClock_ = 0.0f;
        }
    }

    // Derive the per-frame lunar state once from the active scene's own
    // MoonSettings, live sun direction and AtmosphereSettings. Published to
    // SkyRenderer (SkyUniform) and reused for UniformObject::moonLight so
    // sky, reflections, lighting and shadows cannot disagree.
    void updateMoonRuntime() {
        if (!sceneRenderer) return;
        glm::vec3 sunDirTo(0.0f, -1.0f, 0.0f);
        if (lighting::DirectionalLight* sun = activeDirectionalLight()) {
            const glm::vec3 d = sun->getDirection();
            if (glm::dot(d, d) > 1.0e-12f) sunDirTo = -glm::normalize(d);
        }
        moonRuntime_ = weather::computeMoonRuntime(
            sceneRenderer->getSkySettings().moon, sunDirTo,
            sceneRenderer->getAtmosphereSettings());
        if (sceneRenderer->skyRenderer)
            sceneRenderer->skyRenderer->setMoonRuntime(moonRuntime_);
    }

    // Headless overrides for the celestial sphere + moon (night-sky captures).
    //   VULKAN_SKY_MAP=0|1              real all-sky photo on/off (fallback = procedural)
    //   VULKAN_SKY_MAP_INTENSITY=<x>    photo radiance multiplier
    //   VULKAN_SKY_MAP_TILT=<deg>       galactic-plane inclination
    //   VULKAN_SKY_MAP_YAW=<deg>        spin around the zenith
    //   VULKAN_MOON="azimuth,elevation" moon direction in degrees
    //   VULKAN_MOON_DIAMETER=<deg>      apparent diameter (0.52 = real mean)
    //   VULKAN_MOON_BRIGHTNESS=<x>      lit-surface multiplier
    //   VULKAN_MOON_EARTHSHINE=<x>      dark-side glow
    //   VULKAN_MOON_OFF=1               disable the moon
    void applySkyEnvOverrides() {
        if (!sceneRenderer) return;
        SkySettings& s = sceneRenderer->getSkySettings();
        if (const char* env = std::getenv("VULKAN_SKY_MAP"))
            s.stars.mapEnabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_SKY_MAP_INTENSITY"))
            s.stars.mapIntensity = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_SKY_MAP_TILT"))
            s.stars.mapTiltDeg = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_SKY_MAP_YAW"))
            s.stars.mapYawDeg = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_MOON")) {
            float az = s.moon.azimuthDeg, el = s.moon.elevationDeg;
            if (std::sscanf(env, "%f,%f", &az, &el) == 2) {
                s.moon.azimuthDeg = az;
                s.moon.elevationDeg = el;
            }
        }
        if (const char* env = std::getenv("VULKAN_MOON_DIAMETER")) {
            // Physical size override: distance = R_moon / sin(diameter/2).
            const float diameterDeg =
                std::max(0.02f, static_cast<float>(std::atof(env)));
            s.moon.distanceKm = kMoonRadiusKm /
                std::sin(glm::radians(diameterDeg) * 0.5f);
            s.moon.distanceVariationKm = 0.0f;
        }
        if (const char* env = std::getenv("VULKAN_MOON_DISTANCE"))
            s.moon.distanceKm = std::max(
                kMoonRadiusKm * 1.01f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_MOON_BRIGHTNESS"))
            s.moon.brightness = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_MOON_EARTHSHINE"))
            s.moon.earthshine = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_MOON_OFF"))
            if (env[0] != '0') s.moon.enabled = false;
        if (const char* env = std::getenv("VULKAN_MOON_PRESET")) {
            std::string v(env);
            for (char& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (v == "realistic") weather::applyMoonPreset(s.moon, weather::MoonPreset::Realistic);
            else if (v == "cinematic") weather::applyMoonPreset(s.moon, weather::MoonPreset::Cinematic);
            else if (v == "exaggerated") weather::applyMoonPreset(s.moon, weather::MoonPreset::Exaggerated);
        }
        if (const char* env = std::getenv("VULKAN_MOON_ILLUSION"))
            s.moon.illusionEnabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_MOON_ILLUSION_MAX"))
            s.moon.illusionMaxMagnification = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_MOON_ILLUSION_HORIZON"))
            s.moon.illusionHorizonInfluence = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_MOON_ILLUSION_CURVE"))
            s.moon.illusionCurve = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_MOON_REFRACTION"))
            s.moon.atmosphericRefraction = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_MOON_COMPRESSION"))
            s.moon.atmosphericCompression = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_MOON_HALO"))
            s.moon.haloEnabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_MOON_HALO_INTENSITY"))
            s.moon.haloIntensity = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_MOON_HALO_RADIUS"))
            s.moon.haloRadiusDeg = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_MOONLIGHT"))
            s.moon.moonlightEnabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_MOONLIGHT_INTENSITY"))
            s.moon.moonlightIntensity = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_MOONLIGHT_COLOR")) {
            float r = s.moon.moonlightColor.r, g = s.moon.moonlightColor.g,
                  b = s.moon.moonlightColor.b;
            if (std::sscanf(env, "%f,%f,%f", &r, &g, &b) == 3)
                s.moon.moonlightColor = glm::vec3(r, g, b);
        }
        if (const char* env = std::getenv("VULKAN_MOONLIGHT_PHASE"))
            s.moon.moonlightPhaseIntensity = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_MOONLIGHT_ATMO"))
            s.moon.moonlightAtmosphericAttenuation = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_MOONLIGHT_SHADOWS"))
            s.moon.moonlightShadows = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_MOONLIGHT_SHADOW_SOFTNESS"))
            s.moon.moonlightShadowSoftness = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_MOON_ORBIT_PHASE")) {
            s.moon.autoOrbit = false;
            s.moon.orbitPhaseDeg = static_cast<float>(std::atof(env));
        }
        s.moon = weather::sanitizeMoon(s.moon);
        std::cout << "[MyApp] sky: starMap=" << (s.stars.mapEnabled ? 1 : 0)
                  << " intensity=" << s.stars.mapIntensity
                  << " tilt=" << s.stars.mapTiltDeg
                  << " yaw=" << s.stars.mapYawDeg
                  << " moon=" << (s.moon.enabled ? 1 : 0)
                  << " az=" << s.moon.azimuthDeg
                  << " el=" << s.moon.elevationDeg
                  << " distanceKm=" << s.moon.distanceKm
                  << " brightness=" << s.moon.brightness
                  << std::endl;
    }

    void setupDiagStep(const char* name) {
        if (!setupDiag_) return;
        const auto now = std::chrono::steady_clock::now();
        std::cout << "[setup-diag] " << name << ": "
                  << std::chrono::duration<double, std::milli>(now - setupDiagLast_).count()
                  << " ms" << std::endl;
        setupDiagLast_ = now;
    }

    void drawBootPanel(bool compact) {
        const ImGuiIO& io = ImGui::GetIO();
        const double elapsed = bootStart_.time_since_epoch().count() != 0
            ? std::chrono::duration<double>(std::chrono::steady_clock::now() - bootStart_).count()
            : 0.0;
        const float progress = std::min(0.99f,
            static_cast<float>(static_cast<uint32_t>(bootStage)) /
            static_cast<float>(static_cast<uint32_t>(BootStage::Done)));

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse |
                                 ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoSavedSettings;
        if (compact) {
            ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 12.0f, io.DisplaySize.y - 12.0f),
                                    ImGuiCond_Always, ImVec2(1.0f, 1.0f));
            flags |= ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
            ImGui::SetNextWindowBgAlpha(0.75f);
            ImGui::Begin("##boot_compact", nullptr, flags);
            ImGui::Text("Starting up: %s", setupStepName());
            ImGui::ProgressBar(progress, ImVec2(220.0f, 0.0f));
        } else {
            ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                                    ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSize(ImVec2(560.0f, 0.0f), ImGuiCond_Always);
            ImGui::Begin("Starting up", nullptr, flags | ImGuiWindowFlags_AlwaysAutoResize);
            if (ImFont* heading = ImGuiTheme::headingFont()) {
                ImGui::PushFont(heading, heading->LegacySize);
                ImGui::TextUnformatted("Vulkan Engine");
                ImGui::PopFont();
            } else {
                ImGui::TextUnformatted("Vulkan Engine");
            }
            ImGui::Separator();
            ImGui::Text("Stage: %s", setupStepName());
            ImGui::ProgressBar(progress, ImVec2(-1.0f, 0.0f));
            ImGui::Text("Elapsed: %.1f s", elapsed);
            ImGui::Spacing();
            ImGui::TextDisabled("The world loads after the renderers are ready.");
            ImGui::Spacing();
            if (ImGui::Button("Quit")) commandManager.queue(std::make_shared<CloseWindowCommand>());
        }
        ImGui::End();
    }

    // S2: non-modal content progress. Drawn while the octree is built on
    // contentThread and while its chunks stream in. The camera and the rest of
    // the UI remain fully interactive.
    void drawContentPanel() {
        const ImGuiIO& io = ImGui::GetIO();
        const bool building = sceneContentLoading();
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                                 ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoFocusOnAppearing |
                                 ImGuiWindowFlags_NoNav |
                                 ImGuiWindowFlags_NoSavedSettings;
        ImGui::SetNextWindowBgAlpha(0.80f);
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 12.0f, io.DisplaySize.y - 12.0f),
                                ImGuiCond_Always, ImVec2(1.0f, 1.0f));
        ImGui::Begin("##content_progress", nullptr, flags);

        if (building) {
            const float elapsed = sceneManager_
                ? sceneManager_->contentElapsedSeconds() : 0.0f;
            const bool isFile = sceneManager_ && sceneManager_->contentIsFile();
            ImGui::TextUnformatted(isFile ? "Loading scene..." : "Building world...");
            if (isFile) {
                ImGui::TextDisabled("%.72s",
                                    sceneManager_->contentPath().c_str());
            }
            // Negative fraction: ImGui draws its indeterminate animation.
            ImGui::ProgressBar(-1.0f, ImVec2(260.0f, 0.0f));
            ImGui::Text("Elapsed: %.1f s", elapsed);
            ImGui::TextDisabled("Camera and UI stay interactive.");
        } else {
            const size_t published = sceneRenderer ? sceneRenderer->getStreamedMeshCount() : 0;
            const uint32_t expected = contentChunksExpected_.load(std::memory_order_relaxed);
            ImGui::Text("Streaming chunks: %zu", published);
            if (expected > 0) {
                const float fraction = std::min(1.0f,
                    static_cast<float>(published) / static_cast<float>(expected));
                ImGui::ProgressBar(fraction, ImVec2(260.0f, 0.0f));
                ImGui::TextDisabled("~%u chunk events queued", expected);
            } else {
                ImGui::ProgressBar(-1.0f, ImVec2(260.0f, 0.0f));
            }
        }
        ImGui::End();
    }

    void applySetupEnvOverrides() {
        // Load the complete active `.vksettings` document first (including
        // every runtime Settings field and the graphics mode); explicit
        // headless environment overrides below remain authoritative.
        {
            std::string settingsError;
            bool loadedFromFile = false;
            activeSettingsDocument_ =
                SettingsDocument::loadActive(&settingsError, &loadedFromFile);
            activeSettingsDocument_.applyTo(settings);
            std::cout << "[Settings] "
                      << (loadedFromFile
                              ? activeSettingsDocument_.sourcePath
                              : std::string("<built-in defaults>"))
                      << " graphicsMode=" << activeSettingsDocument_.graphicsMode
                      << " loaded" << std::endl;
            if (!settingsError.empty())
                std::cerr << "[Settings] load error: " << settingsError
                          << std::endl;
        }
        // Headless droplet bring-up (validation/diagnostics): VULKAN_DROPLETS=1
        // enables the simulation + rendering and the counter readback — the
        // same state the Droplets widget produces.
        if (const char* env = std::getenv("VULKAN_DROPLETS")) {
            if (env[0] != '0') {
                settings.dropletsEnabled = true;
                settings.dropletStats = true;
            } else {
                settings.dropletsEnabled = false;
            }
        }
        if (const char* env = std::getenv("VULKAN_DROPLET_COUNT")) {
            settings.dropletCount = std::max(1, std::min(std::atoi(env), 8192));
        }
        // Headless brush-preview bring-up (composite validation): add one
        // default brush entry so the preview overlay renders without UI input.
        // VULKAN_BRUSH_SCALE optionally overrides its uniform scale (a large
        // value spans the visible water surface for depth-order checks).
        if (std::getenv("VULKAN_BRUSH_PREVIEW") != nullptr) {
            brushManager.addEntry();
        }

        // VULKAN_WIND_RAYMARCH=1 enables the wind-velocity isosurface raymarch
        // (headless validation of WindRaymarchRenderer; the default stays off).
        if (const char* env = std::getenv("VULKAN_WIND_RAYMARCH"))
            settings.windRaymarchEnabled = env[0] != '0';

        // VULKAN_CLOUDS=1 starts with volumetric clouds on (headless validation
        // of the cloud raymarch and its wind drift; the default stays off).
        if (const char* env = std::getenv("VULKAN_CLOUDS"))
            settings.cloudsEnabled = env[0] != '0';

        // VULKAN_SERVE=1: start the scene server for this app's live scene
        // (same as the Settings widget toggle). VULKAN_SERVE_PORT overrides the
        // port (the Settings/default is 8090).
        if (const char* env = std::getenv("VULKAN_SERVE")) {
            if (env[0] != '0') settings.serveScene = true;
        }
        if (const char* env = std::getenv("VULKAN_SERVE_PORT")) {
            settings.serveScenePort = std::clamp(std::atoi(env), 1024, 65535);
        }

        // VULKAN_CAMERA="x,y,z,yaw,pitch,roll": override the start pose
        // (headless diagnostics, e.g. a top-down view that makes plane-shaped
        // mesh gaps visible). Angles in degrees, same convention as
        // Math::eulerToQuat.
        if (const char* cam = std::getenv("VULKAN_CAMERA")) {
            float x = 0.0f, y = 0.0f, z = 0.0f, yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
            if (std::sscanf(cam, "%f,%f,%f,%f,%f,%f", &x, &y, &z, &yaw, &pitch, &roll) == 6) {
                camera = Camera(glm::vec3(x, y, z), Math::eulerToQuat(yaw, pitch, roll));
            }
        }

        // VULKAN_SUN="azimuth,elevation": override the sun angle in degrees
        // (headless sunrise / sunset / night validation of the atmosphere).
        applySunEnvOverride();

        // Displacement test scene: a deterministic close view of the slab and
        // sphere unless the caller supplied VULKAN_CAMERA.
        const bool patternTest =
            std::getenv("VULKAN_PATTERN_TEST") != nullptr;
        const bool blendTest =
            std::getenv("VULKAN_BLEND_TEST") != nullptr;
        if (std::getenv("VULKAN_DISPLACEMENT_TEST") != nullptr ||
            std::getenv("VULKAN_VISIBILITY_TEST") != nullptr ||
            patternTest || blendTest) {
            // Clean deterministic capture: no particles/droplets/vegetation
            // layered over the displaced test geometry.
            settings.windParticlesEnabled = false;
            settings.dropletsEnabled = false;
            settings.vegetationEnabled = false;
            settings.grassMode = Settings::GrassMode::None;
            settings.sdfVegetation.enabled = false;
            settings.cloudsEnabled = false;
            // Camera pose comes from the selected loader in
            // builder camera pose application (VULKAN_CAMERA still overrides it).
        }
        // Clean TestScene capture: isolate the selected shape on the sky.
        if (std::getenv("VULKAN_TEST_SCENE_CLEAN") != nullptr) {
            settings.windParticlesEnabled = false;
            settings.dropletsEnabled = false;
            settings.vegetationEnabled = false;
            settings.grassMode = Settings::GrassMode::None;
            settings.sdfVegetation.enabled = false;
            settings.cloudsEnabled = false;
        }
        // Headless debug view: VULKAN_DEBUG_MODE=<DebugMode int>. Used by the
        // displacement test sweep for the original/displaced-normal views.
        if (const char* env = std::getenv("VULKAN_DEBUG_MODE"))
            settings.debugMode = static_cast<int>(debugModeFromInt(std::atoi(env)));
        // Headless A/B switches for layer isolation (diagnostics only):
        // solid layers are toggled through LayersWidget's Render gates, not a
        // global Settings kill switch.
        if (std::getenv("VULKAN_NO_VEG") != nullptr) {
            settings.grassMode = Settings::GrassMode::None;
            settings.sdfVegetation.enabled = false;
        }
        // Headless grass enable (the interactive default is the Settings
        // widget's choice; tests need an explicit switch). VULKAN_GRASS=1
        // keeps the legacy Bladed path; VULKAN_GRASS_MODE selects sdf/bladed/none.
        if (const char* em = std::getenv("VULKAN_GRASS_MODE"); em && *em) {
            std::string m(em);
            if (m == "sdf") settings.grassMode = Settings::GrassMode::Sdf;
            else if (m == "bladed") settings.grassMode = Settings::GrassMode::Bladed;
            else settings.grassMode = Settings::GrassMode::None;
        } else if (const char* env = std::getenv("VULKAN_GRASS")) {
            settings.grassMode = env[0] != '0'
                ? Settings::GrassMode::Bladed : Settings::GrassMode::None;
        }
        // Draw-only card gate: keeps the tree SDF/branch and impostor path
        // intact so an A/B can attribute the instanced leaf-card cost alone.
        if (std::getenv("VULKAN_NO_FOLIAGE") != nullptr) settings.foliage.enabled = false;
        if (std::getenv("VULKAN_NO_DROPLETS") != nullptr) settings.dropletsEnabled = false;
        if (std::getenv("VULKAN_NO_SHADOWS") != nullptr) settings.enableShadows = false;
        // Generic headless enable (the default Minimal preset starts with
        // shadows off); useful for src/world/lighting/shadow captures and the lighting
        // scene sweep. An explicit VULKAN_NO_SHADOWS still wins when it is the
        // only one set.
        if (std::getenv("VULKAN_SHADOWS") != nullptr) settings.enableShadows = true;
        if (std::getenv("VULKAN_NO_REFLECTIONS") != nullptr) settings.enableReflections = false;
        if (const char* env = std::getenv("VULKAN_REFLECTIONS"))
            settings.enableReflections = env[0] != '0';
        if (std::getenv("VULKAN_NO_REFRACTIONS") != nullptr) settings.enableRefractions = false;
        if (const char* env = std::getenv("VULKAN_REFRACTIONS"))
            settings.enableRefractions = env[0] != '0';
        // Headless tree-family gates (same toggles as the Settings widget).
        if (const char* env = std::getenv("VULKAN_CORK_TREES"))
            settings.corkTreesEnabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_EUCALYPTUS_TREES"))
            settings.eucalyptusTreesEnabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_PINE_TREES"))
            settings.pineTreesEnabled = env[0] != '0';
        if (std::getenv("VULKAN_NO_REFRACTIONS") != nullptr) settings.enableRefractions = false;
        // VULKAN_DIFFUSE_GI=0|1: headless A/B for the bounce-light march.
        if (const char* env = std::getenv("VULKAN_DIFFUSE_GI"))
            settings.diffuseGIEnabled = env[0] != '0';
        // True-displacement A/B switches for headless runs (also re-asserted
        // by applyGraphicsPreset so they win over the Minimal/Maximum preset).
        if (const char* env = std::getenv("VULKAN_DISPLACEMENT")) {
            if (env[0] == '0') settings.displacementEnabled = false;
            else settings.displacementEnabled = true;
        }
        // Re-assert the headless debug view after the preset profile reset
        // (applySetupEnvOverrides ran before applyGraphicsPreset).
        if (const char* env = std::getenv("VULKAN_DEBUG_MODE"))
            settings.debugMode = static_cast<int>(debugModeFromInt(std::atoi(env)));
        if (const char* env = std::getenv("VULKAN_DISPLACEMENT_AO"))
            settings.displacementAOEnabled = env[0] != '0';
        // Headless SDF-shadow controls (octree path). Softness 0 = hard.
        if (const char* env = std::getenv("VULKAN_SHADOW_SOFTNESS"))
            settings.shadowSoftness = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_SHADOW_MAX_DISTANCE"))
            settings.shadowMaxDistance = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_SHADOW_STEPS"))
            settings.shadowMaxSteps = std::clamp(std::atoi(env), 1, 256);
        // VULKAN_OCTREE_SCREEN_EPS=<px>: A/B capture of the
        // screen-space hit tolerance. 0 keeps the world-space epsilon.
        if (const char* env = std::getenv("VULKAN_OCTREE_SCREEN_EPS")) {
            settings.octreeRaymarchScreenEps =
                std::clamp(static_cast<float>(std::atof(env)), 0.0f, 8.0f);
        }
        // VULKAN_OCTREE_LOD_PIXELS=<px>: A/B the raymarch LOD cell target
        // (the Raymarch widget's "LOD cell" slider).
        if (const char* env = std::getenv("VULKAN_OCTREE_LOD_PIXELS")) {
            settings.octreeRaymarchLodPixels =
                std::clamp(static_cast<float>(std::atof(env)), 1.0f, 64.0f);
        }
        // VULKAN_OCTREE_LOD_DIST=<near,far>: A/B the primary step-budget ramp
        // distances in metres (the widget's "LOD distance" fields).
        if (const char* env = std::getenv("VULKAN_OCTREE_LOD_DIST")) {
            const std::string text(env);
            const size_t comma = text.find(',');
            const float nearDist = std::clamp(
                static_cast<float>(std::atof(text.c_str())), 0.0f, 100000.0f);
            const float farDist = comma == std::string::npos
                ? std::max(nearDist + 1.0f, 3000.0f)
                : std::clamp(static_cast<float>(
                                 std::atof(text.c_str() + comma + 1)),
                             0.0f, 100000.0f);
            settings.octreeRaymarchLodFullDist = nearDist;
            settings.octreeRaymarchLodFarDist = std::max(farDist, nearDist + 1.0f);
        }
        // Unified ray transport A/B: VULKAN_RAY_TRANSPORT=a|b|c|d|e|f or a
        // numeric bitmask 0..15 (1 unified traversal, 2 adaptive medium,
        // 4 interval merging, 8 contribution termination). Optional bounded
        // medium step budget and contribution epsilon are clamped here.
        if (const char* env = std::getenv("VULKAN_RAY_TRANSPORT")) {
            std::string s(env);
            for (char& c : s) c = static_cast<char>(std::tolower(
                static_cast<unsigned char>(c)));
            while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
                s.erase(s.begin());
            while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
                s.pop_back();
            int mode = settings.rayTransportMode;
            if (s == "a" || s == "reference" || s == "off")
                mode = 0;
            else if (s == "b" || s == "unified")
                mode = 1;
            else if (s == "c" || s == "adaptive")
                mode = 2;
            else if (s == "d" || s == "merge" || s == "merging")
                mode = 4;
            else if (s == "e" || s == "contribution")
                mode = 8;
            else if (s == "f" || s == "all" || s == "combined")
                mode = 15;
            else {
                char* end = nullptr;
                const long value = std::strtol(s.c_str(), &end, 0);
                if (end != s.c_str() && *end == '\0') mode = static_cast<int>(value);
            }
            settings.rayTransportMode = std::clamp(mode, 0, 15);
        }
        if (const char* env = std::getenv("VULKAN_RAY_TRANSPORT_MEDIUM_STEPS")) {
            settings.rayTransportMediumSteps =
                std::clamp(std::atoi(env), 2, 16);
        }
        if (const char* env = std::getenv("VULKAN_RAY_TRANSPORT_EPSILON")) {
            settings.rayTransportContributionEpsilon =
                std::clamp(static_cast<float>(std::atof(env)), 0.0f, 0.05f);
        }
        // Optional headless texture-array resolution override (256..4096) for
        // low-memory captures and shader-compile experiments.
        if (const char* env = std::getenv("VULKAN_TEXTURE_ARRAY_SIZE")) {
            settings.textureArraySize =
                std::clamp(std::atoi(env), 256, 4096);
        }
        // Experimental Shared Virtual SDF Octree overrides. Defaults stay off;
        // these mirror the Raymarch widget controls for headless A/B runs.
        if (const char* env = std::getenv("VULKAN_PROCEDURAL_VIRTUAL_OCTREE")) {
            settings.proceduralVirtualOctreeEnabled =
                env[0] != '\0' && env[0] != '0';
        }
        if (const char* env = std::getenv("VULKAN_PROCEDURAL_VIRTUAL_SHARED_CACHE")) {
            settings.proceduralVirtualSharedCache =
                env[0] != '\0' && env[0] != '0';
        }
        if (const char* env = std::getenv("VULKAN_PROCEDURAL_VIRTUAL_DEPTH")) {
            settings.proceduralVirtualMaxDepth =
                std::clamp(std::atoi(env), 1, 6);
        }
        if (const char* env = std::getenv("VULKAN_PROCEDURAL_VIRTUAL_MAX_NODES")) {
            settings.proceduralVirtualMaxNodes =
                std::clamp(std::atoi(env), 1, 1024);
        }
        if (const char* env = std::getenv("VULKAN_PROCEDURAL_VIRTUAL_MIN_CELL")) {
            settings.proceduralVirtualMinCellSize =
                std::clamp(static_cast<float>(std::atof(env)), 0.0f, 100000.0f);
        }
        if (const char* env = std::getenv("VULKAN_PROCEDURAL_VIRTUAL_STRATEGY")) {
            std::string s(env);
            for (char& c : s) c = static_cast<char>(std::tolower(
                static_cast<unsigned char>(c)));
            int strategy = settings.proceduralVirtualStrategy;
            if (s == "centre" || s == "center") strategy = 0;
            else if (s == "corners") strategy = 1;
            else if (s == "adaptive") strategy = 2;
            else if (s == "adaptive-reuse" || s == "adaptive_reuse" ||
                     s == "adaptive_parent") strategy = 6;
            else if (s == "centre-reuse" || s == "center-reuse") strategy = 4;
            else {
                char* end = nullptr;
                const long v = std::strtol(s.c_str(), &end, 0);
                if (end != s.c_str() && *end == '\0')
                    strategy = static_cast<int>(v);
            }
            settings.proceduralVirtualStrategy = std::clamp(strategy, 0, 7);
        }
        if (const char* env = std::getenv("VULKAN_PROCEDURAL_VIRTUAL_STATS")) {
            settings.proceduralVirtualStats =
                env[0] != '\0' && env[0] != '0';
        }
        // VULKAN_BENCH_EXIT_AFTER=<frames>: request a clean exit (and the
        // normal exit screenshot) after N frames rendered once content is
        // ready. Used by scripts/compare_raymarch_eps.sh; 0 disables.
        if (const char* env = std::getenv("VULKAN_BENCH_EXIT_AFTER")) {
            const long frames = std::atol(env);
            benchExitAfterFrames_ = frames > 0 ? static_cast<uint64_t>(frames) : 0;
        }
        if (const char* env =
                std::getenv("VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_BENCH_FRAMES")) {
            const long frames = std::atol(env);
            if (frames > 0) {
                progressiveGpuBenchRequested_ = true;
                progressiveGpuBenchTargetFrames_ =
                    static_cast<uint64_t>(frames);
                progressiveGpuBenchGpuSamples_.reserve(
                    static_cast<size_t>(frames));
                progressiveGpuBenchTraversalSamples_.reserve(
                    static_cast<size_t>(frames));
                progressiveGpuBenchSolidShadeSamples_.reserve(
                    static_cast<size_t>(frames));
                progressiveGpuBenchWaterShadeSamples_.reserve(
                    static_cast<size_t>(frames));
            }
        }
        if (const char* env = std::getenv(
                "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_BENCH_WARMUP")) {
            const long frames = std::atol(env);
            progressiveGpuBenchWarmupFrames_ =
                frames > 0 ? static_cast<uint64_t>(frames) : 0u;
        }
        // Opt-in Task H validation trace: one production GpuProfiler sample
        // per ready frame while a stress scenario drives camera/publication
        // changes. Default off; never alters rendering state.
        taskHFrameTrace_ =
            std::getenv("VULKAN_TASK_H_FRAME_TRACE") != nullptr;
        // VULKAN_SCENE_WINDOW=1: open the active scene in a tiled scene window
        // once content is ready (headless window-workspace validation).
        if (std::getenv("VULKAN_SCENE_WINDOW") != nullptr)
            sceneWindowAutoOpen_ = true;
        // VULKAN_SCENE_WINDOW_TEST=1: create a second Test scene and tile both,
        // validating the split-screen workspace headlessly.
        if (std::getenv("VULKAN_SCENE_WINDOW_TEST") != nullptr)
            sceneWindowTestPhase_ = 0;
        if (const char* action = std::getenv("VULKAN_SCENE_WINDOW_ACTION"))
            sceneWindowAction_ = action;
        // VULKAN_CAMERA_PATH=static|pan5|pan60|dolly|strafe: deterministic
        // benchmark camera derived from VULKAN_CAMERA (or the default pose).
        // The path advances once per update; dolly/strafe use 1 m and 0.5 m
        // per frame at the nominal 60 fps benchmark cadence.
        benchCamera_.configureFromEnvironment(camera);

        // VULKAN_DROPLET_DT forces a fixed per-frame simulation delta (headless
        // validation on slow software rasterizers, where the real frame delta
        // is clamped to 0.1 s and the fall would take minutes of wall time).
        if (const char* env = std::getenv("VULKAN_DROPLET_DT")) {
            dropletForcedDt = std::max(0.0f, static_cast<float>(std::atof(env)));
        }
        // VULKAN_DROPLET_RADIUS overrides the particle radius (visibility in
        // low-resolution captures).
        if (const char* env = std::getenv("VULKAN_DROPLET_RADIUS")) {
            settings.dropletRadius = std::max(0.05f, static_cast<float>(std::atof(env)));
        }

    }

    void createSceneInfrastructure(const std::function<void(const char*)>& step) {
        // Build the scene descriptor layouts/sets. Owned by the application (not by
        // the generic VulkanApp framework) so the engine core stays agnostic about
        // scene bindings. Must exist before SceneRenderer::init() writes the static
        // descriptor set below.
        sceneDescriptorLayout = std::make_unique<SceneDescriptorLayout>();
        sceneDescriptorLayout->create(*this);
        playSetupAlert("setup-layout");
        step("scene descriptor layout");

        // Build the scene render queues from the parallel graphics-family queue
        // pool built by VulkanApp::createLogicalDevice. They alias graphicsQueue
        // when the device exposes fewer physical graphics queues. Owned via the
        // generic VulkanApp::sceneQueues member (forward-declared; the framework
        // only forwards), so the engine core stays agnostic about scene staging.
        sceneQueues = std::make_unique<SceneQueues>();
        sceneQueues->configure(getParallelGraphicsQueues(), getGraphicsQueue());
        {
            const VkQueue graphics = getGraphicsQueue();
            auto status = [graphics](VkQueue q) {
                return q == graphics ? "aliased" : "dedicated";
            };
            std::cout << "[SceneQueues] solid=" << status(sceneQueues->solidQueue)
                      << " sky=" << status(sceneQueues->skyQueue)
                      << " sdf=" << status(sceneQueues->sdfQueue)
                      << " vegetation=" << status(sceneQueues->vegetationQueue)
                      << " brush=" << status(sceneQueues->brushQueue)
                      << " bbox=" << status(sceneQueues->bboxQueue)
                      << std::endl;
        }

        sceneRenderer = new SceneRenderer();
        // Human/anatomy validation needs its RADV ACO-safe flat shading
        // module before the renderer's asynchronous init builds the eager
        // flat pipeline. Detect the startup validation controls here; an
        // explicit VULKAN_OCTREE_COMPACT_CHARACTER_SHADE=0 disables it.
        if (sceneRenderer->octreeRaymarchRenderer) {
            const char* compactEnv =
                std::getenv("VULKAN_OCTREE_COMPACT_CHARACTER_SHADE");
            bool humanStartup = false;
            if (const char* mode = std::getenv("VULKAN_ANIMATION_AUTOTEST"))
                if (mode && std::strstr(mode, "human_anatomy_validation"))
                    humanStartup = true;
            if (const char* view = std::getenv("VULKAN_HUMAN_ANATOMY_VIEW"))
                if (view && *view) humanStartup = true;
            if (const char* views = std::getenv("VULKAN_HUMAN_ANATOMY_VIEWS"))
                if (views && *views) humanStartup = true;
            if (const char* sweep = std::getenv("VULKAN_HUMAN_ANATOMY_SWEEP"))
                if (sweep && *sweep) humanStartup = true;
            if (std::getenv("VULKAN_HUMAN_CHARACTER_SCENE")) humanStartup = true;
            bool compactHuman = humanStartup;
            if (compactEnv && *compactEnv)
                compactHuman = std::strcmp(compactEnv, "0") != 0;
            sceneRenderer->octreeRaymarchRenderer
                ->setCharacterCompactFlatShader(compactHuman);
        }
        // Settings already default to the Minimal tier; apply the boot preset
        // once here so the renderer-owned gates (atmospheric rays, wind) match
        // it. VULKAN_GRAPHICS_QUALITY=maximum|minimal selects the preset for
        // headless runs; the headless gate overrides parsed in
        // applySetupEnvOverrides are re-asserted by applyGraphicsPreset.
        GraphicsQuality bootQuality =
            activeSettingsDocument_.graphicsMode == "maximum"
                ? GraphicsQuality::Maximum
                : GraphicsQuality::Minimal;
        const bool envQuality = headlessGraphicsQuality(bootQuality);
        // When the active `.vksettings` supplied complete Settings values, keep
        // them; an explicit VULKAN_GRAPHICS_QUALITY override (or a document
        // without a settings block) applies the matching profile settings.
        const bool applyProfile =
            envQuality || !activeSettingsDocument_.hasSettings;
        applyGraphicsPreset(bootQuality, applyProfile);
        std::cout << "[MyApp] graphics quality preset: "
                  << (bootQuality == GraphicsQuality::Maximum ? "maximum" : "minimal")
                  << " (source=" << (envQuality ? "env" : "vksettings") << ")"
                  << std::endl;
        applyAtmosphereEnvOverrides();
        applyCloudEnvOverrides();
        applyEarthAtmosphereEnvOverrides();
        applySkyEnvOverrides();
        applyVolumetricEnvOverrides();
        // Initialize application-owned water params with two default elements
        {
            // First (default) water material: shore waves enabled. All other
            // layers keep the struct default (enableWaves = false), i.e. calm.
            WaterSettings wp0 = WaterSettings();
            wp0.enableWaves = true;
            waterParams.push_back(wp0);
        }
        {
            WaterSettings wp = WaterSettings();
            wp.noiseOctaves = 1;
            wp.causticColor = glm::vec3(1.0f, 0.98f, 0.9f); // sunlight tint
            // One water region: a single green tint for this demo layer.
            wp.waterColor = glm::vec3(0.03f, 0.30f, 0.12f);
            wp.waterTint = 0.6f;
            wp.causticIntensity = 0.2f;
            wp.causticSoftness = 0.5f;
            wp.tessMinLevel = 2.0f;
            wp.tessMaxLevel = 16.0f;
            // Polished mirror like layer 2: a 100% mirror transmits nothing,
            // so refraction is off (it would only be masked out anyway) and
            // the partial-mirror shoreline dissolve never applies.
            wp.enableRefraction = false;
            wp.reflectionStrength = 1.0f;
            wp.fresnelPower = 1.0f;
            waterParams.push_back(wp); // Add a third layer to demonstrate pagination in UI even without texture arrays
        }
        {
            WaterSettings wp = WaterSettings();
            wp.enableRefraction = false;
            wp.noiseOctaves = 0;
            wp.noisePeriod = 0.0f;
            wp.causticColor = glm::vec3(1.0f, 1.0f, 1.0f);
            // White -> black depth-region ramp for this stylized demo layer.
            wp.waterColor = glm::vec3(0.04f, 0.22f, 0.36f); // one water region
            wp.waterTint = 1.0f;
            wp.causticIntensity = 0.0f; // caustics off on this layer
            wp.waveAmplitude = 0.0f;
            wp.blurRadius = 4.0f;
            wp.enableBlur = true;
            wp.reflectionStrength = 1.0f;
            wp.fresnelPower = 1.0f;
            wp.tessMinLevel = 1.0f;
            wp.tessMaxLevel = 1.0f;
            waterParams.push_back(wp); // Add a third layer to demonstrate pagination in UI even without texture arrays
        }
        // Headless water foam A/B: VULKAN_WATER_FOAM=0|1 controls the existing
        // per-layer enableFoam flag (the SDF water path now consumes it for
        // whitecap and shoreline contact foam).
        if (const char* env = std::getenv("VULKAN_WATER_FOAM")) {
            const bool on = env[0] != '0';
            for (WaterSettings& wp : waterParams) wp.enableFoam = on;
        }
    }

    void createWorldAndBrushes() {
        // Create scene objects and build the octree synchronously in setup().
        // Chunk tessellation is deferred and processed on a background thread.
        // Vulkan GPU uploads happen on the main thread via processPendingMeshes().
        scenePicker_.addBookmark(
            reinterpret_cast<const char*>(u8"\uf07c##scene_bm_scenes"),
            "Go to configured scenes folder",
            std::filesystem::path(SettingsDocument::loadActive().resolveDirectory(
                SettingsDocumentKind::Scene)));
        scenePicker_.addCompatibleExtension(".scene");

        // Scene tabs: tab 0 owns its own World (octrees + ChunkManager) and
        // camera. Only the active tab is wired into `world` and the renderer.
        // Scene documents: the manager owns every tab (world + camera) and
        // mirrors the active one into `world`/`camera` through the references
        // captured at construction.
        if (!sceneManager_) {
            sceneManager_ = std::make_unique<scene::SceneManager>(
                sceneTypes_, camera, world);
            sceneManager_->setHost(this);
            sceneManager_->setCameraPoseOverride(
                std::getenv("VULKAN_CAMERA") != nullptr);
            sceneManager_->createInitialTab();
        }
        // Global tree layers are app-owned. The CPU build starts lazily when
        // the first tab that adopts them (Main, Open World or a loaded file)
        // asks for them, so Lisbon/Madeira/Test tabs never pay for the shared
        // forest they do not use. It runs in the background and is published
        // from postSubmit().
        if (!biomeTreeCache_) {
            biomeTreeCache_ = std::make_shared<sceneforest::BiomeTreeCache>();
        }
        if (biomeTreeCache_)
            biomeTreeCache_->setMemoryBudgetController(&memoryBudgetController_);
        if (biomeTreeCache_ && proceduralMaterials_ &&
            proceduralMaterials_->ready()) {
            biomeTreeCache_->setMaterialActivationCallback(
                [this](int rawBrush) {
                    if (proceduralMaterials_)
                        proceduralMaterials_->requestBrushActivation(rawBrush);
                });
            if (treeMaterialGeneration_ == 0) {
                ++treeMaterialGeneration_;
                proceduralMaterials_->beginActivationGeneration(
                    treeMaterialGeneration_);
            }
        }
        if (!plantCache_) {
            plantCache_ = std::make_shared<PlantCache>();
        }
        if (!globalTrees_) {
            globalTrees_ =
                std::make_unique<GlobalTrees>(biomeTreeCache_,
                                              &memoryBudgetController_);
        }
        world = &sceneManager_->activeWorld();
        camera = sceneManager_->activeCamera();
        sceneRenderer->setWorld(world);

        // Animation Graph Editor bridge (pure transport/adapters; render
        // callbacks are resolved lazily because animationStudio_ is created
        // later in createUiWidgets()).
        if (!animationEditor_) {
            animationEditor_ = std::make_unique<AnimationEditorApi>();
            AnimationEditorApi::RenderCallbacks callbacks;
            callbacks.start = [this](const std::string& projectPath, std::string* error) -> bool {
                if (!animationStudio_) {
                    if (error) *error = "animation studio is not initialized";
                    return false;
                }
                if (!sceneContentReady() || sceneContentLoading()) {
                    if (error) *error = "scene content is not ready for animation rendering";
                    return false;
                }
                if (!animationStudio_->loadProject(projectPath, error)) return false;
                if (!animationStudio_->startRender()) {
                    if (error) *error = animationStudio_->lastErrorMessage();
                    return false;
                }
                publishAnimationEditorRenderStatus();
                return true;
            };
            animationEditor_->setRenderCallbacks(std::move(callbacks));
        }

        // Agent API: the controller borrows the live app state and calls back
        // for render-thread operations that belong to MyApp/VulkanApp.
        if (!agent_) {
            app::AgentContext ctx{
                .camera = camera,
                .world = world,
                .useRemote = useRemote,
                .sceneManager = sceneManager_,
                .sceneRenderer = sceneRenderer,
                .brushManager = brushManager,
                .brushUndo = brushUndo_,
                .materialMixLibrary = materialMixLibrary,
                .settings = settings,
                .sceneTypes = sceneTypes_,
                .selectedTestShape = selectedTestShape_,
                .testTextConfig = testTextConfig_,
                .raymarchDirty = raymarchDirty_,
                .raymarchDirtyTime = raymarchDirtyTime_,
                .contentLoading = [this] { return sceneContentLoading(); },
                .syncLayers = [this] { syncLayers(); },
                .markRaymarchWorldDirty = [this] { markRaymarchWorldDirty(); },
                .refreshTreeImpostorAssets = [this] { refreshTreeImpostorAssets(); },
                .dispatchAllEvents = [this] { dispatchAllEvents(); },
                .undoBrushLayer = [this](Layer::Id layer, bool group) { undoBrushLayer(layer, group); },
                .repopulateLayer = [this](Layer::Id layer) { repopulateLayer(layer); },
                .applyBrushEvent = [this](const BrushEntry& entry, const glm::vec3& sweepStart,
                                          Layer::Id layer) {
                    applyBrushEventToLayer(entry, sweepStart, layer);
                },
                .captureFrame = [this](const AgentRenderRequest& request, AgentRenderResult& out,
                                       std::string& error) {
                    if (request.hasWildlifeBehavior || request.hasWildlifePhase ||
                        request.hasWildlifeSpeed || request.hasWildlifeAltitude ||
                        request.hasWildlifeTerrain || request.hasWildlifePosX ||
                        request.hasWildlifePosZ) {
                        wildlifeBaselineRuntime_.setDiagnosticPoseOverride(
                            request.hasWildlifeBehavior, request.wildlifeBehavior,
                            request.hasWildlifePhase, request.wildlifePhase,
                            request.hasWildlifeSpeed, request.wildlifeSpeed,
                            request.hasWildlifeAltitude, request.wildlifeAltitude,
                            request.hasWildlifeTerrain, request.wildlifeTerrain,
                            request.hasWildlifePosX, request.wildlifePosX,
                            request.hasWildlifePosZ, request.wildlifePosZ);
                    } else {
                        wildlifeBaselineRuntime_.clearDiagnosticPoseOverride();
                    }
                    FrameCaptureParams params;
                    params.format = request.format;
                    params.includeUi = request.includeUi;
                    return captureFrameImage(params, out.bytes, out.contentType,
                                             out.width, out.height, error, 20000);
                },
                .applyVehicleScenario = [this](const std::string& scenario,
                                               std::string& error) {
                    return applyVehicleLabScenario(scenario, &error);
                },
                .renderInfo = [this](int& width, int& height, bool& captureAvailable) {
                    width = static_cast<int>(getWidth());
                    height = static_cast<int>(getHeight());
                    captureAvailable = supportsFrameCapture();
                },
                .surfaceEffectStoreDocument = [this] {
                    return surfaceEffectStore.toJsonString();
                },
                .animationEditor = animationEditor_.get(),
            };
            agent_ = std::make_unique<app::AgentController>(std::move(ctx));
        }

        // VULKAN_GENERATE_SCENE=main|openworld|lisbon|madeira|test:
        // build the procedural landscape headlessly (the File > Generate Scene
        // menu entry) so
        // atmospheric captures have real terrain, mountains and vegetation
        // instead of the empty initial tab. Asynchronous like the menu path:
        // VULKAN_BENCH_EXIT_AFTER waits for sceneContentReady() before it
        // starts counting, so the capture happens on finished content.
        if (const char* gen = std::getenv("VULKAN_GENERATE_SCENE")) {
            const std::string kind(gen);
            if (kind == "main") {
                sceneManager_->requestGenerate(scene::kMainType, {});
            } else if (kind == "openworld") {
                sceneManager_->requestGenerate(scene::kOpenWorldType, {});
            } else if (kind == "dynamic" || kind == "dynamicmaterials" ||
                       kind == "dynamic-materials") {
                sceneManager_->requestGenerate(scene::kDynamicMaterialsType, {});
            } else if (kind == "lisbon") {
                sceneManager_->requestGenerate(scene::kLisbonType, {});
            } else if (kind == "madeira") {
                sceneManager_->requestGenerate(scene::kMadeiraType, {});
            } else if (kind == "desert") {
                sceneManager_->requestGenerate(scene::kDesertType, {});
            } else if (kind == "test") {
                scene::LoadOptions options;
                options.testShape = selectedTestShape_;
                options.testText = testTextConfig_;
                options.testMaterialBrushes = testMaterialBrushes_;
                sceneManager_->requestGenerate(scene::kTestType, options);
            } else if (kind == "lighting") {
                sceneManager_->requestGenerate(scene::kLightingTestType, {});
            } else if (kind == "realism" || kind == "realism-test" ||
                       kind == "realismtest") {
                sceneManager_->requestGenerate(scene::kRealismTestType, {});
            } else if (kind == "sdf-materials" || kind == "sdf" ||
                       kind == "sdfmaterials") {
                sceneManager_->requestGenerate(scene::kSdfMaterialTestType, {});
            } else if (kind == "surface-effects-lab" || kind == "surface-effects" ||
                       kind == "surfaceeffectslab") {
                sceneManager_->requestGenerate(scene::kSurfaceEffectsLabType, {});
            } else if (kind == "volumetric" || kind == "volumetric-sunlight" ||
                       kind == "volumetricsunlight") {
                sceneManager_->requestGenerate(scene::kVolumetricSunlightType, {});
            } else if (kind == "surface-mapping" || kind == "mapping" ||
                       kind == "surfacemapping") {
                scene::LoadOptions options;
                options.testMaterialBrushes = testMaterialBrushes_;
                sceneManager_->requestGenerate(scene::kSurfaceMappingTestType,
                                               options);
            } else if (kind == "football-stadium" ||
                       kind == "footballstadium" ||
                       kind == "football_stadium") {
                sceneManager_->requestGenerate(scene::kFootballStadiumType, {});
            } else if (kind == "human-character" ||
                       kind == "human_character" ||
                       kind == "human" || kind == "character") {
                sceneManager_->requestGenerate(scene::kHumanCharacterType, {});
            } else if (kind == "human-anatomy-validation" ||
                       kind == "human_anatomy_validation" ||
                       kind == "human-anatomy" || kind == "human_anatomy") {
                sceneManager_->requestGenerate(
                    HumanAnatomyValidationProject::kSceneTypeId, {});
            } else if (kind == "human-locomotion-validation" ||
                       kind == "human_locomotion_validation" ||
                       kind == "human-locomotion" ||
                       kind == "human_locomotion") {
                sceneManager_->requestGenerate(
                    HumanLocomotionValidationProject::kSceneTypeId, {});
            } else if (kind == "human-environment-interaction-validation" ||
                       kind == "human_environment_interaction_validation" ||
                       kind == "human-environment-interaction" ||
                       kind == "human_environment_interaction") {
                sceneManager_->requestGenerate(
                    HumanEnvironmentInteractionValidationProject::kSceneTypeId,
                    {});
            } else if (kind == "human-social-interaction-validation" ||
                       kind == "human_social_interaction_validation" ||
                       kind == "human-social-interaction" ||
                       kind == "human_social_interaction" ||
                       kind == "human-social" || kind == "human_social") {
                sceneManager_->requestGenerate(
                    HumanSocialInteractionValidationProject::kSceneTypeId, {});
            } else if (kind == "human-voice-speech-validation" ||
                       kind == "human_voice_speech_validation" ||
                       kind == "human-voice-speech" ||
                       kind == "human_voice_speech" ||
                       kind == "human-voice" || kind == "human_voice") {
                sceneManager_->requestGenerate(
                    HumanVoiceSpeechValidationProject::kSceneTypeId, {});
            } else if (kind == "vehicle-lab" || kind == "vehicle_lab" ||
                       kind == "vehicle" || kind == "vehicles") {
                sceneManager_->requestGenerate(scene::kVehicleLabType, {});
            } else if (kind == "clothes-lab" || kind == "clothes_lab" ||
                       kind == "clothes") {
                sceneManager_->requestGenerate("clothes-lab", {});
            } else if (kind == "clothes-lab-showcase" ||
                       kind == "clothes_lab_showcase" ||
                       kind == "clothes-showcase") {
                sceneManager_->requestGenerate("clothes-lab-showcase", {});
            } else if (kind == "matrix-sphere" || kind == "matrix_sphere" ||
                       kind == "matrix") {
                sceneManager_->requestGenerate(scene::kMatrixSphereType, {});
            } else if (kind == "tree-lab-validation" ||
                       kind == "tree_lab_validation" ||
                       kind == "tree-validation") {
                sceneManager_->requestGenerate(scene::kTreeLabValidationType,
                                               {});
            } else if (kind == "architecture-lab" || kind == "architecture") {
                sceneManager_->requestGenerate(scene::kArchitectureLabType, {});
            } else if (kind == "religious-architecture-lab" ||
                       kind == "religious-lab" || kind == "religious") {
                sceneManager_->requestGenerate(
                    scene::kReligiousArchitectureLabType, {});
            } else if (kind == "garden-lab" || kind == "gardens" ||
                       kind == "garden") {
                sceneManager_->requestGenerate(scene::kGardenLabType, {});
            } else if (kind == "agriculture-lab" ||
                       kind == "agriculture") {
                sceneManager_->requestGenerate(scene::kAgricultureLabType, {});
            }
            std::cout << "[MyApp] headless scene generation requested: "
                      << kind << std::endl;
        }

        // Try the remote chunk server first; on any failure the local octrees
        // stay authoritative (see useRemote guards below). The octree explorer
        // always shows the LOCAL scene (empty in remote mode) — remote chunks
        // live in RemoteScene stub nodes, not in an octree.
        if (!remoteDisabled) {
            RemoteScene::Endpoint ep;
            if (parseRemoteEndpoint(remoteEndpoint, ep)) {
                auto remote = std::make_unique<RemoteScene>();
                if (remote->connect(ep)) {
                    useRemote = true;
                    remoteScene = std::move(remote);
                    world->setActiveScene(remoteScene.get());
                    std::cout << "[MyApp::setup] rendering RemoteScene from "
                              << ep.host << ":" << ep.port << "\n";
                }
            } else {
                std::cout << "[MyApp::setup] bad remote endpoint '" << remoteEndpoint
                          << "'; keeping LocalScene\n";
            }
        }
        if (!useRemote) {
            std::cout << "[MyApp::setup] rendering LocalScene\n";
        }
        playSetupAlert("setup-world");

        octreeExplorerWidget = std::make_shared<OctreeExplorerWidget>(&world->scene(), &camera);
        widgetManager.addWidget(octreeExplorerWidget);
        std::vector<BrushEntry>& entries =  brushManager.getEntries();
        entries.clear();
        entries.resize(3);

        entries[0] = BrushEntry();
        entries[0].sdfType = 1;
        entries[0].materialIndex = 0;
        entries[0].translate = glm::vec3(0.0f, -256.0f, 0.0f);
        entries[0].scale = glm::vec3(64.0f);
        entries[0].hsv = glm::vec3(0.0f, 0.5f, 0.5f);
        entries[1] = BrushEntry();
        entries[1].sdfType = 1;
        entries[1].materialIndex = 1;
        entries[1].translate = glm::vec3(512.0f, 0.0f, 0.0f);
        entries[1].scale = glm::vec3(128.0f);
        entries[1].hsv = glm::vec3(120.0f, 0.8f, 1.0f);
        entries[2] = BrushEntry();
        entries[2].sdfType = 3;
        entries[2].materialIndex = 2;
        entries[2].translate = glm::vec3(-512.0f, 0.0f, 0.0f);
        entries[2].scale = glm::vec3(128.0f);
        entries[2].hsv = glm::vec3(240.0f, 0.7f, 1.0f);
        // The starter entries are authoring probes; keep them hidden from the
        // scene until the user enables Render Brush for an entry.
        for (BrushEntry& e : entries) e.renderEnabled = false;
        // minSize = tessellation frontier (HeightmapIslandTerrain default 30); the
        // octree walk emits cells at every ladder level (chunkLod 1..5) and
        // the GPU cull keeps the level matching the camera distance.
        // build() creates the {onAdded, onDeleted} renderer lambdas for each
        // scene layer; the dedup collectors in front of them (fed to
        // Scene::loadScene/action and Octree::apply) replay final per-node
        // state into these handlers on the tessellation threads.
        // sceneForChanges is the ACTIVE scene (remote stubs or local octree).
        ensureLayerHandlers();

        // Scene starts empty — use File > Generate Map to populate it.
    }

    // S1: final main-thread wiring after the four async renderer groups have
    // completed. Runs between frames (the boot loop calls it after present),
    // so ImGui descriptor creation during renderer init is safe.
    void finishRendererInit() {
        if (!sceneRenderer) return;
        sceneRenderer->finishInit(this, &textureArrayManager, &materialManager, waterParams,
                                  &materialMixManager);

        // Scene-wide procedural material profile table (set 0 binding 45) is
        // owned by the generator created during setupTexturesFinish().
        if (proceduralMaterials_ && sceneRenderer) {
            sceneRenderer->setProceduralMaterialBuffer(
                proceduralMaterials_->sceneParamsBuffer(),
                proceduralMaterials_->sceneParamsBufferSize());
            if (!labGpu_) labGpu_ = std::make_unique<app::ProceduralTextureLabGpu>();
            if (labGpu_->initialize(this)) {
                sceneRenderer->setProceduralLabBuffer(labGpu_->buffer(),
                                                      labGpu_->size());
                labGpu_->uploadIfChanged(
                    this, labState_,
                    proceduralMaterials_ ? &proceduralMaterials_->quality() : nullptr);
            } else {
                std::cerr << "[MyApp] procedural texture lab GPU table failed to initialize\n";
            }
            sceneRenderer->updateTextureDescriptorSet(this, &textureArrayManager);
        }

        // H3 (perf report 29): seed the debug collection gates from the settings
        // before any chunk is built, so the default (both overlays off) never
        // runs the SDF-cube / bounding-box subtree walks or retains their
        // records. Runtime toggles are applied per frame in postSubmit().
        applyDebugOverlaySettings();

        // Bind the video texture array now that both the service (setupTextures)
        // and the video layer renderer exist.
        if (sceneRenderer->videoRenderer) {
            sceneRenderer->videoRenderer->setVideoTexture(this, videoTextureService.get());
        }

        // Re-wire impostors now that VegetationRenderer::init() has stored the render pass.
        if (impostorService) impostorService->rewire();

        // Global surface texture mapping subsystem: creates its persistent
        // storage buffers and binds them into set 0 bindings 42..44.
        if (!surfaceMappingManager_) {
            surfaceMappingManager_ = std::make_unique<SurfaceMappingManager>();
            if (surfaceMappingManager_->initialize(this, &settings) && sceneRenderer) {
                sceneRenderer->setSurfaceMappingBuffers(
                    surfaceMappingManager_->dataBuffer(),
                    surfaceMappingManager_->dataBufferSize(),
                    surfaceMappingManager_->gridBuffer(),
                    surfaceMappingManager_->gridBufferSize(),
                    surfaceMappingManager_->statsBuffer(),
                    surfaceMappingManager_->statsBufferSize());
                sceneRenderer->updateTextureDescriptorSet(this, &textureArrayManager);
                surfaceMappingManager_->clearBuffersDirty();
            }
        }

        printf("[MyApp::setup] Created and initialized SceneRenderer\n");
    }

    void createTextureViewerPanel() {
        textureViewer = std::make_shared<TextureViewerWidget>();
        textureViewer->init(&textureArrayManager, &materials);
        textureViewer->setMaterialMixLibrary(&materialMixLibrary);
        textureViewer->setImageCount(static_cast<uint32_t>(textureTriples_.size()));
        textureViewer->setVideoSlotNamesProvider([this]() {
            std::vector<std::string> names;
            if (!videoTextureService) return names;
            const uint32_t capacity = videoTextureService->slotCapacity();
            names.resize(capacity);
            for (const auto& s : videoTextureService->states()) {
                if (s.slot >= capacity) continue;
                char label[128];
                std::snprintf(label, sizeof(label), "%u: %s", s.slot, s.name.c_str());
                names[s.slot] = label;
            }
            for (uint32_t i = 0; i < capacity; ++i) {
                if (names[i].empty()) names[i] = std::to_string(i) + ": <empty>";
            }
            return names;
        });
        textureViewer->setVideoService(videoTextureService.get());
        textureViewer->setVideoMaterialIndex(videoCubeMaterialIndex);
        textureViewer->setOnFocusVideoCube([this]() {
            // In front of the demo cube at (0,512,4096); yaw 180 faces +Z.
            camera = Camera(glm::vec3(0.0f, 700.0f, 3300.0f), Math::eulerToQuat(180.0f, 0.0f, 0.0f));
        });
        textureViewer->setVideoPreviewProvider([this](uint32_t slot, int map) -> ImTextureID {
            if (!videoTextureService) return 0;
            switch (map) {
                case 0: return videoTextureService->previewTexture(slot);
                // The derived array stores roughness only; every derived tab
                // (normal/height/roughness ids) previews the same channel.
                case 1:
                case 2:
                case 3: return videoTextureService->derivedPreviewTexture(slot, 2);
                default: return 0;
            }
        });
        textureViewer->setOnMaterialChanged([this](size_t idx) {
            materialManager.update(idx, materials[idx], this);
        });
        textureViewer->setSurfaceEffects(&surfaceEffectStore);
        textureViewer->setOnSurfaceEffectsChanged([this](size_t idx) {
            (void)idx;
            surfaceEffectStore.markChanged();
            if (!materialManager.syncSurfaceEffects(surfaceEffectStore, this)) {
                std::cerr << "[SurfaceEffects] upload rejected: "
                          << materialManager.surfaceEffectError() << std::endl;
            }
        });
    }

    void createUiWidgets() {
        // ── Scene-owned weather: activate the initial tab's WeatherSystem and
        // bind it to the live renderer blocks. The default selection (Summer /
        // Partly Cloudy / Afternoon) reproduces the engine's original values,
        // so a fresh scene is unchanged until a different look is selected.
        activeWeather_ = &activeEnvironment().weather;
        activeWeather_->rebindTargets(makeWeatherTargets());
        // The sky UBO owns the snow and dust blocks; give SkySphere stable
        // pointers to the ACTIVE scene's live blocks before the first upload.
        if (sceneRenderer->skyRenderer) {
            sceneRenderer->skyRenderer->setSnowSettings(
                &activeWeather_->snowSettings());
            sceneRenderer->skyRenderer->setDustSettings(
                &activeWeather_->dustSettings());
            sceneRenderer->skyRenderer->setWeatherEffects(
                &activeWeather_->precipitationSettings(),
                &activeWeather_->lightningRuntime());
        }
        activeWeather_->applyImmediately();
        // Headless look selection (VULKAN_SEASON / VULKAN_WEATHER /
        // VULKAN_TIME / VULKAN_SNOW*); must run after the default look so an
        // explicit request wins.
        activeWeather_->applyEnvOverrides();
        // Headless overrides were parsed before this boot stage; re-assert
        // them so the weather defaults never mask an explicit env request.
        applyAtmosphereEnvOverrides();
        applyCloudEnvOverrides();
        applyEarthAtmosphereEnvOverrides();
        applySkyEnvOverrides();
        applyVolumetricEnvOverrides();
        applySunEnvOverride();
        // Seed the initial scene document with the look it is actually showing.
        captureLiveEnvironment(activeEnvironment());

        physicsWidget = std::make_shared<PhysicsWidget>(settings);
        widgetManager.addWidget(physicsWidget);
        // Create settings widget (was missing previously)
        settingsWidget = std::make_shared<SettingsWidget>(
            settings, &sceneRenderer->getAtmosphereSettings(),
            &sceneRenderer->getCloudSettings(), &sceneRenderer->getSkySettings(),
            surfaceMappingManager_.get(), &activeSettingsDocument_);
        sdfCompressionWidget = std::make_shared<SdfCompressionWidget>(
            [this]() -> Scene* { return world ? &world->activeScene() : nullptr; });
        // One weather window with tabs for the light/sky/stars/clouds/
        // atmosphere/water/wind blocks (their standalone windows are gone).
        // The widget is rebound to each active scene's own WeatherSystem.
        weatherWidget = std::make_shared<WeatherWidget>(
            activeWeather_, activeLightCollection(),
            sceneRenderer->getSkySettings(),
            sceneRenderer->getCloudSettings(),
            sceneRenderer->getAtmosphereSettings(),
            sceneRenderer->waterRenderer.get(), &waterParams,
            sceneRenderer->vegetationRenderer.get(), &settings);
        volumetricLightingWidget = std::make_shared<VolumetricLightingWidget>(
            settings.volumetricSunlight);

        // Right-aligned main-UI preset buttons (publishes SetGraphicsQualityEvent).
        graphicsQualityWidget = std::make_shared<GraphicsQualityWidget>(&commandManager);
        profilingWidget = std::make_shared<ProfilingWidget>(&statsData_);
        statsWidget = std::make_shared<StatsWidget>(
            &statsData_,
            [this]() -> const SdfCompressionStats* {
                return world ? &world->activeScene().sdfCompressionStats()
                             : nullptr;
            });

        renderTargetsWidget = std::make_shared<RenderTargetsWidget>(
            this,
            sceneRenderer, sceneRenderer->solidRenderer.get(), sceneRenderer->skyRenderer.get());
        if (renderTargetsWidget) renderTargetsWidget->setFrameInfo(getCurrentFrame(), getWidth(), getHeight());

        cameraWidget = std::make_shared<CameraWidget>(
            &camera, [this]() { commandManager.queue(std::make_shared<ResetActiveCameraCommand>()); });
        controllerParametersWidget = std::make_shared<ControllerParametersWidget>(&controllerManager, &brushManager);
        gamepadWidget = std::make_shared<GamepadWidget>(&controllerManager, &nunchukPublisher);
        // Auto-connect to a Wiimote (with or without Nunchuk) on startup.
        nunchukPublisher.connect();
        vulkanResourcesManagerWidget = std::make_shared<VulkanResourcesManagerWidget>(&resources);
        vulkanResourcesManagerWidget->updateWithApp(this);
        queueTimelineWidget = std::make_shared<QueueTimelineWidget>(this);
        queueTimelineWidget->updateWithApp(this);
        raymarchWidget = std::make_shared<RaymarchWidget>(
            sceneRenderer->sdfRenderer.get(), &camera,
            sceneRenderer->vegetationRenderer.get(), &settings);
        textWidget = std::make_shared<TextWidget>(sceneRenderer->sdfRenderer.get());
        // Bladed grass tufts (triangle blades + captured impostors).
        grassWidget = std::make_shared<GrassWidget>(sceneRenderer->vegetationRenderer.get());
        // TestScene shape selector: only drawn while a TestObjects tab is
        // active; the callback defers the rebuild to postSubmit.
        testSceneWidget = std::make_shared<TestSceneWidget>(
            [this](TestShape shape) {
                commandManager.queue(std::make_shared<SelectTestShapeCommand>(shape));
            },
            [this](const TestTextConfig& config) {
                commandManager.queue(std::make_shared<SetActiveTestTextConfigCommand>(config));
            },
            [this](const std::array<int, 2>& brushes) {
                commandManager.queue(std::make_shared<SetTestMaterialBrushesCommand>(brushes));
            },
            proceduralMaterials_.get(), &textureArrayManager);
        // Live tree editor. The apply callback stores the snapshot on the active
        // tab and asks for a rebuild only while the tree itself is on screen;
        // parameter edits made under another shape are kept for later.
        treeWidget = std::make_shared<TreeWidget>(
            [this](const tree::TreeParameters& params) {
                commandManager.queue(std::make_shared<SetActiveTreeParamsCommand>(params));
            },
            [this](TestShape shape) {
                commandManager.queue(std::make_shared<SelectTestShapeCommand>(shape));
            },
            [this](tree::TreePreset preset) {
                if (preset == tree::TreePreset::Count) return;
                commandManager.queue(std::make_shared<SelectTestShapeCommand>(
                    testShapeForTreePreset(preset)));
            },
            [this](const std::string&) {
                if (biomeTreeCache_)
                    biomeTreeCache_->invalidateAuthoredLibrarySnapshot();
            });
        // Open World-only terrain panel. The apply callback snapshots the
        // settings on the main thread and queues the deferred SceneManager
        // rebuild; the widget itself is gated by active scene type in
        // MyApp::renderImGui()/syncOpenWorldTerrainWidget().
        openWorldTerrainWidget = std::make_shared<OpenWorldTerrainWidget>(
            [this](const OpenWorldTerrainSettings& terrainSettings) {
                return applyOpenWorldTerrain(terrainSettings);
            });
        openWorldTerrainWidget->setWorldGenerationCancelCallback([this]() {
            if (worldGenerationCache_) worldGenerationCache_->requestCancel();
        });
        openWorldTerrainWidget->hide();
        openWorldTerrainWidget->setAvailable(false);
        // Generic SDF fire volume (spec §19) is the fire path; flame
        // anchors stream in from brush-4 lava chunks as they publish (see
        // SceneRenderer::processPendingMeshes ingest hook).
        if (sceneRenderer->sdfRenderer) {
            sceneRenderer->sdfRenderer->setRenderMode(SdfRenderer::RenderMode::Volume);
        }
        mp3Widget = std::make_shared<MusicWidget>();
        proceduralMaterialsWidget = std::make_shared<ProceduralMaterialsWidget>(
            proceduralMaterials_.get(), &textureArrayManager, &settings,
            &brushManager, &materialMixLibrary);
        proceduralTextureLabWidget = std::make_shared<ProceduralTextureLabWidget>(
            &labState_, proceduralMaterials_.get(), &textureArrayManager, &settings,
            [this](bool geometryRebuild) { onLabEdited(geometryRebuild); },
            [this](float yawDeltaDeg, float pitchDeltaDeg) {
                commandManager.queue(std::make_shared<OrbitCameraCommand>(yawDeltaDeg, pitchDeltaDeg));
            },
            [this](float factor) {
                commandManager.queue(std::make_shared<ZoomCameraCommand>(factor));
            },
            [this]() {
                commandManager.queue(std::make_shared<ResetLabCameraCommand>());
            });

        // Animation Studio controller + panel (integrated from the Panels menu).
        animationStudio_ = std::make_unique<AnimationStudioController>();
        animationStudio_->initialize(this);
        animationStudioWidget_ = std::make_shared<AnimationStudioWidget>(animationStudio_.get());
        speechAudioBackend_ = std::make_unique<MiniaudioSpeechAudioBackend>();
        speechMicrophoneCapture_ = std::make_unique<MiniaudioMicrophoneCapture>();
        humanCharacterController_.setSpeechAudioBackend(speechAudioBackend_.get());
        humanCharacterController_.setSpeechMicrophoneCapture(
            speechMicrophoneCapture_.get());
        humanCharacterStudioWidget =
            std::make_shared<HumanCharacterStudioWidget>(&humanCharacterController_);
        humanCharacterStudioWidget->hide();
        clothesLabWidget = std::make_shared<ClothesLabWidget>(&clothesLabController_);
        clothesLabWidget->hide();
        clothesLabWidget->setAvailable(false);
        vehicleLabWidget = std::make_shared<VehicleLabWidget>(
            &vehicleLabController_,
            [this](const glm::vec3& target, float radius) {
                focusVehicleLabSelected(target, radius);
            },
            [this](const glm::vec3& position, const glm::vec3& target) {
                applyVehicleLabView(position, target);
            });
        vehicleLabWidget->hide();
        vehicleLabWidget->setAvailable(false);
        auto civilizationRegenerate = [this]() { applyCivilizationLabRecipe(); };
        auto civilizationCamera = [this](int mode) { applyCivilizationLabView(mode); };
        architectureLabWidget = std::make_shared<ArchitectureLabWidget>(
            &civilizationLabController_, civilizationRegenerate, civilizationCamera);
        religiousLabWidget = std::make_shared<ReligiousLabWidget>(
            &civilizationLabController_, civilizationRegenerate, civilizationCamera);
        gardenLabWidget = std::make_shared<GardenLabWidget>(
            &civilizationLabController_, civilizationRegenerate, civilizationCamera);
        agricultureLabWidget = std::make_shared<AgricultureLabWidget>(
            &civilizationLabController_, civilizationRegenerate, civilizationCamera);
        for (auto& widget : {std::static_pointer_cast<Widget>(architectureLabWidget),
                             std::static_pointer_cast<Widget>(religiousLabWidget),
                             std::static_pointer_cast<Widget>(gardenLabWidget),
                             std::static_pointer_cast<Widget>(agricultureLabWidget)}) {
            widget->hide();
            widget->setAvailable(false);
        }

        // Radial menu (input-agnostic overlay, not a Widget subclass)
        radialMenu = std::make_shared<RadialMenu>();
        radialMenuHandler = std::make_unique<RadialMenuHandler>(
            getWindow(), &commandManager, radialMenu.get(),
            &nunchukPublisher, &gamepadPublisher, &controllerManager,
            &brushManager, &textureArrayManager, activeDirectionalLight());
        radialMenuHandler->setupPages();
        // Bind the weather system/widget/radial menu to the active scene's
        // owned lights (the initial tab may already have a preset).
        bindSceneLighting();
  // Create octree explorer widget bound to loaded scene
    }

    void registerUiWidgets() {
        widgetManager.addWidget(textureViewer);
        widgetManager.addWidget(proceduralMaterialsWidget);
        widgetManager.addWidget(proceduralTextureLabWidget);
        widgetManager.addWidget(cameraWidget);
        widgetManager.addWidget(controllerParametersWidget);
        widgetManager.addWidget(gamepadWidget);
        widgetManager.addWidget(settingsWidget);
        widgetManager.addWidget(sdfCompressionWidget);
        widgetManager.addWidget(graphicsQualityWidget);
        widgetManager.addWidget(profilingWidget);
        widgetManager.addWidget(statsWidget);
        if (statsWidget && std::getenv("VULKAN_MEMORY_WIDGET") != nullptr)
            statsWidget->show();
        widgetManager.addWidget(weatherWidget);
        widgetManager.addWidget(volumetricLightingWidget);
        widgetManager.addWidget(renderTargetsWidget);
        widgetManager.addWidget(vulkanResourcesManagerWidget);
        widgetManager.addWidget(queueTimelineWidget);
        widgetManager.addWidget(raymarchWidget);
        widgetManager.addWidget(textWidget);
        widgetManager.addWidget(grassWidget);
        widgetManager.addWidget(testSceneWidget);
        widgetManager.addWidget(treeWidget);
        widgetManager.addWidget(openWorldTerrainWidget);
        widgetManager.addWidget(mp3Widget);
        widgetManager.addWidget(impostorWidget);
        widgetManager.addWidget(foliageWidget);
        widgetManager.addWidget(animationStudioWidget_);
        widgetManager.addWidget(humanCharacterStudioWidget);
        widgetManager.addWidget(clothesLabWidget);
        widgetManager.addWidget(vehicleLabWidget);
        widgetManager.addWidget(architectureLabWidget);
        widgetManager.addWidget(religiousLabWidget);
        widgetManager.addWidget(gardenLabWidget);
        widgetManager.addWidget(agricultureLabWidget);
    }

    void setupInputAndCamera() {
        // Subscribe event handlers
        eventManager.subscribe(&camera);  // Camera handles translate/rotate events
        eventManager.subscribe(this);     // MyApp handles close/fullscreen events
        commandManager.subscribe(&commandRouter); // command -> event bridge

        // Mouse input needs the GLFW window to poll cursor / chain scroll.
        mousePublisher.attachWindow(getWindow());
        
        // Set up camera projection matrix
        float aspectRatio = static_cast<float>(getWidth()) / static_cast<float>(getHeight());
        glm::mat4 proj = glm::perspective(glm::radians(60.0f), aspectRatio, settings.nearPlane, settings.farPlane);
        proj[1][1] *= -1; // Vulkan Y-flip
        camera.setProjection(proj);
        
        // Position camera to view the terrain
        printf("[Camera Setup] Final Position: (%.1f, %.1f, %.1f)\n", camera.getPosition().x, camera.getPosition().y, camera.getPosition().z);
        printf("[Camera Setup] Forward: (%.3f, %.3f, %.3f)\n", camera.getForward().x, camera.getForward().y, camera.getForward().z);
    }

    void createBrushAndLayerWidgets() {
        brushPreview_.configure(this, sceneRenderer, brushManager,
                                cachedSweepStart, cachedTargetSweepStart_);
        // Create brush3dWidget after setupTextures() so loadedTextureLayers is set.
        brush3dWidget = std::make_shared<Brush3dWidget>(&textureArrayManager, loadedTextureLayers, brushManager, &commandManager);
        brush3dWidget->setScene(&world->activeScene());
        // Brush mapper: per-brush image source (Image / Video).
        brush3dWidget->setBrushMap(&brushMap, static_cast<uint32_t>(textureTriples_.size()));
        brush3dWidget->setOnBrushMapChanged([this](size_t idx) {
            if (idx < brushMap.size()) materialManager.updateBrushMap(idx, brushMap[idx], this);
        });
        widgetManager.addWidget(brush3dWidget);

        // Recursive composite SDF editor and the dedicated Texture Mixer window.
        compositeBrushWidget = std::make_shared<CompositeBrushWidget>(brushManager);
        widgetManager.addWidget(compositeBrushWidget);
        mixerWidget = std::make_shared<MixerWidget>(brushManager, materialMixLibrary,
                                                    textureArrayManager);
        widgetManager.addWidget(mixerWidget);

        // Dynamic scene layers + per-layer renderer selection.
        layersWidget = std::make_shared<LayersWidget>(&world->activeScene(), sceneRenderer,
            [this]() { syncLayers(); },
            [this](Layer::Id layer) { repopulateLayer(layer); });
        // Global tree layers are raymarched, never chunk-meshed: a gate change
        // only marks the node table dirty (real/far hand-off) and re-uploads
        // the billboard assets.
        layersWidget->setOnGlobalLayerChanged([this](Layer::Id layer) {
            (void)layer;
            markRaymarchWorldDirty();
            raymarchDirty_ = true;
            raymarchDirtyTime_ = 1.0f;
            if (sceneRenderer && sceneRenderer->treeImpostorRenderer) {
                refreshTreeImpostorAssets();
            }
        });
        widgetManager.addWidget(layersWidget);
        playSetupAlert("setup-ui");
    }

    void createProfilingResources() {
        profiler_.create(this);
    }

    void configureSurfaceEffectsLabMaterials() {
        if (materials.size() < static_cast<size_t>(kSurfaceEffectLabMaterialBase) +
                                   static_cast<size_t>(kSurfaceEffectLabMaterialCount))
            return;
        SurfaceEffectLabSetup::configureLabMaterials(materials, brushMap.entries);
        for (uint32_t slot = 0; slot < kSurfaceEffectLabMaterialCount; ++slot) {
            const size_t index = static_cast<size_t>(kSurfaceEffectLabMaterialBase) + slot;
            if (index < materials.size())
                materialManager.update(index, materials[index], this);
            if (index < brushMap.size())
                materialManager.updateBrushMap(index, brushMap[index], this);
        }
    }

    // Headless benchmark profiles (VULKAN_SURFACE_EFFECT_BENCH=baseline|visual1|
    // visual4|visual8|material|graph|geometry|combined). Applies deterministic
    // stacks to a disjoint material range without touching the default scene.
    void applySurfaceEffectBenchmarkProfile(size_t firstSlot, size_t slotCount) {
        const char* env = std::getenv("VULKAN_SURFACE_EFFECT_BENCH");
        if (!env || !*env) return;
        std::string profile(env);
        for (char& c : profile)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        auto addVisual = [&](SurfaceEffectStack& st, int count) {
            for (int k = 0; k < count; ++k) {
                SurfaceEffectLayer& l = st.addLayer(SurfaceEffectType::Scratches);
                l.name = "Bench Scratches " + std::to_string(k + 1);
                l.setTypeDefaults();
                l.mode = SurfaceEffectMode::Visual;
                l.seed = 101u + static_cast<uint32_t>(k) * 37u;
                l.spatialScale = glm::vec3(0.16f + 0.025f * static_cast<float>(k));
                l.frequency = 1.0f + 0.15f * static_cast<float>(k);
                l.intensity = 0.85f;
                l.clamp();
            }
        };
        auto addGeometry = [&](SurfaceEffectStack& st) {
            auto& cracks = st.addLayer(SurfaceEffectType::Cracks);
            cracks.name = "Bench Geometric Cracks";
            cracks.setTypeDefaults();
            cracks.mode = SurfaceEffectMode::Geometric;
            cracks.maskType = SurfaceEffectMaskType::Fracture;
            cracks.channels.setAllEnabled(false);
            cracks.depth = 0.018f; cracks.maxBound = 0.028f;
            cracks.wavelength = 0.08f; cracks.lipschitz = 3.0f;
            cracks.clamp();
            auto& erosion = st.addLayer(SurfaceEffectType::Erosion);
            erosion.name = "Bench Geometric Erosion";
            erosion.setTypeDefaults();
            erosion.mode = SurfaceEffectMode::Geometric;
            erosion.channels.setAllEnabled(false);
            erosion.depth = 0.012f; erosion.maxBound = 0.02f;
            erosion.wavelength = 0.11f; erosion.lipschitz = 3.0f;
            erosion.clamp();
        };
        auto addMaterial = [&](SurfaceEffectStack& st) {
            for (int k = 0; k < 2; ++k) {
                auto& l = st.addLayer(SurfaceEffectType::MaterialLayer);
                l.name = k == 0 ? "Bench Rock Overlay" : "Bench Moss Overlay";
                l.setTypeDefaults();
                l.materialIndex = k == 0 ? 7 : 74;
                l.spatialScale = glm::vec3(0.45f + 0.12f * static_cast<float>(k));
                l.maskType = SurfaceEffectMaskType::Fbm;
                l.maskThreshold = 0.46f;
                l.maskEdge = 0.16f;
                l.maskWarp = 0.5f;
                l.channels.albedo.blendMode = SurfaceEffectBlendMode::MaskedMaterial;
                l.clamp();
            }
        };
        auto addGraph = [&](SurfaceEffectStack& st) {
            auto& l = st.addLayer(SurfaceEffectType::Graph);
            l.name = "Bench Graph Layer";
            l.setTypeDefaults();
            l.graphIndex = 0;
            l.graphEntryTable = false;
            l.spatialScale = glm::vec3(0.42f);
            l.intensity = 0.65f;
            l.clamp();
        };
        for (size_t i = 0; i < slotCount; ++i) {
            const size_t index = firstSlot + i;
            if (index >= surfaceEffectStore.stacks.size()) break;
            SurfaceEffectStack& st = surfaceEffectStore.stack(index);
            st.clear();
            if (profile == "baseline" || profile == "off") {
                continue;
            } else if (profile.rfind("visual", 0) == 0) {
                int n = 4;
                if (profile.size() > 6) n = std::clamp(std::atoi(profile.c_str() + 6), 1, 16);
                addVisual(st, n);
            } else if (profile == "material") {
                addMaterial(st);
            } else if (profile == "graph") {
                addGraph(st);
            } else if (profile == "geometry" || profile == "geometric") {
                addGeometry(st);
            } else if (profile == "combined") {
                addVisual(st, 4);
                addMaterial(st);
                addGeometry(st);
            } else {
                std::cerr << "[SurfaceEffects] unknown benchmark profile '" << profile
                          << "'\n";
            }
        }
        surfaceEffectStore.markChanged();
    }

    void prepareSurfaceEffectsLabScene() {
        if (materials.size() < static_cast<size_t>(kSurfaceEffectLabMaterialBase) +
                                   static_cast<size_t>(kSurfaceEffectLabMaterialCount))
            return;
        configureSurfaceEffectsLabMaterials();
        if (std::getenv("VULKAN_SURFACE_EFFECT_DISABLE") != nullptr) {
            for (auto& stack : surfaceEffectStore.stacks) stack.clear();
        } else {
            SurfaceEffectLabSetup::configureStacks(surfaceEffectStore);
            applySurfaceEffectBenchmarkProfile(kSurfaceEffectLabMaterialBase,
                                               kSurfaceEffectLabMaterialCount);
        }
        surfaceEffectStore.markChanged();
        if (!materialManager.syncSurfaceEffects(surfaceEffectStore, this)) {
            std::cerr << "[SurfaceEffects] lab upload rejected: "
                      << materialManager.surfaceEffectError() << std::endl;
        }
        surfaceEffectsLabConfigured_ = true;
        std::cout << "[SurfaceEffects] lab configured: slots="
                  << kSurfaceEffectLabMaterialCount << " activeStacks="
                  << materialManager.surfaceEffectActiveMaterialCount()
                  << " layers=" << materialManager.surfaceEffectActiveLayerCount()
                  << " geometryLayers=" << materialManager.surfaceEffectGeometryLayerCount()
                  << std::endl;
    }

    void scheduleInitialSceneLoad() {
        // The app starts with an EMPTY local scene. Nothing is loaded or
        // generated until the user picks a scene loader from File > Generate
        // Scene, or loads a `.vkscene` scene document / legacy `.scene` file.
        if (useRemote) {
            remoteLoadPending = true;
            std::cout << "[MyApp::setup] Loading chunks from remote server on first frame\n";
            return;
        }

        // Headless Test-scene material-picker selection:
        // VULKAN_TEST_MATERIAL_BASE=<0..112> [VULKAN_TEST_MATERIAL_PROC=1]
        // and VULKAN_TEST_MATERIAL2_BASE/_PROC for the second role of
        // multi-material shapes.
        auto readMaterialEnv = [](const char* baseEnv, const char* procEnv,
                                   int& out) {
            if (const char* b = std::getenv(baseEnv)) {
                int base = std::atoi(b);
                base = std::clamp(base, 0, static_cast<int>(kProceduralTextureBaseCount) - 1);
                const bool proc = std::getenv(procEnv) &&
                    std::atoi(std::getenv(procEnv)) != 0;
                out = proc ? makeProceduralBrush(base) : base;
            }
        };
        readMaterialEnv("VULKAN_TEST_MATERIAL_BASE",
                        "VULKAN_TEST_MATERIAL_PROC", testMaterialBrushes_[0]);
        readMaterialEnv("VULKAN_TEST_MATERIAL2_BASE",
                        "VULKAN_TEST_MATERIAL2_PROC", testMaterialBrushes_[1]);

        // Headless tab-switch validation: start with a populated tab, then
        // create/load a second tab and switch back (see postSubmit).
        if (std::getenv("VULKAN_TAB_TEST") != nullptr) tabTestPhase_ = 0;

        // Headless deterministic tests keep their explicit scene documents without
        // changing the interactive default (which stays empty). Requests flow
        // through SceneManager exactly like the File menu.
        if (const char* scenePath = std::getenv("VULKAN_SCENE")) {
            sceneManager_->requestLoadFile(scenePath);
            std::cout << "[MyApp::setup] loading scene file '" << scenePath
                      << "' (VULKAN_SCENE)\n";
        } else if (std::getenv("VULKAN_BLEND_TEST") != nullptr) {
            sceneManager_->requestGenerate(scene::kBlendTestType, {});
            std::cout << "[MyApp::setup] Blend test scene selected\n";
        } else if (std::getenv("VULKAN_PATTERN_TEST") != nullptr) {
            sceneManager_->requestGenerate(scene::kPatternTestType, {});
            std::cout << "[MyApp::setup] Pattern test scene selected\n";
        } else if (std::getenv("VULKAN_DISPLACEMENT_TEST") != nullptr) {
            sceneManager_->requestGenerate(scene::kDisplacementTestType, {});
            std::cout << "[MyApp::setup] Displacement test scene selected\n";
        } else if (std::getenv("VULKAN_VISIBILITY_TEST") != nullptr) {
            sceneManager_->requestGenerate(scene::kVisibilityTestType, {});
            std::cout << "[MyApp::setup] Visibility test scene selected\n";
        } else if (std::getenv("VULKAN_LIGHTING_TEST") != nullptr) {
            sceneManager_->requestGenerate(scene::kLightingTestType, {});
            std::cout << "[MyApp::setup] Lighting test scene selected\n";
        } else if (std::getenv("VULKAN_MUSIC_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kMusicType, {});
            std::cout << "[MyApp::setup] Music scene selected\n";
        } else if (std::getenv("VULKAN_TEST_SCENE") != nullptr) {
            if (const char* shapeEnv = std::getenv("VULKAN_TEST_SHAPE")) {
                const int index = std::atoi(shapeEnv);
                if (index >= 0 && index < static_cast<int>(TestShape::Count)) {
                    selectedTestShape_ = static_cast<TestShape>(index);
                }
            }
            {
                const tree::TreePreset preset =
                    treePresetForShape(selectedTestShape_);
                if (preset != tree::TreePreset::Count) {
                    treeParams_ = tree::treePresetParameters(preset);
                }
            }
            scene::LoadOptions options;
            options.testShape = selectedTestShape_;
            options.testText = testTextConfig_;
            options.testMaterialBrushes = testMaterialBrushes_;
            sceneManager_->requestGenerate(scene::kTestType, options);
            std::cout << "[MyApp::setup] Test Objects scene selected: "
                      << kTestShapeNames[static_cast<size_t>(selectedTestShape_)]
                      << "\n";
        } else if (std::getenv("VULKAN_PROCEDURAL_TEXTURE_LAB") != nullptr ||
                   std::getenv("VULKAN_LAB_SCENE") != nullptr) {
            if (const char* presetEnv = std::getenv("VULKAN_LAB_PRESET")) {
                const std::string presetName = presetEnv;
                const LabPreset* builtIn = findBuiltInLabPreset(presetName);
                if (builtIn) {
                    labState_ = builtIn->state;
                    labState_.touch();
                } else {
                    LabPreset loaded;
                    std::string error;
                    const std::string path = "lab_presets/" + presetName + ".ptlab";
                    if (loadLabPreset(loaded, path, &error)) {
                        labState_ = loaded.state;
                        labState_.touch();
                    } else {
                        std::cerr << "[ProceduralTextureLab] preset '" << presetName
                                  << "' not found: " << error << "\n";
                    }
                }
            }
            if (const char* v = std::getenv("VULKAN_LAB_MAX_ACTIVE")) {
                labState_.distribution.maxActiveMaterials = static_cast<uint32_t>(
                    std::clamp(std::atoi(v), 1,
                               static_cast<int>(kLabMaxCompositionEntries)));
            }
            if (const char* v = std::getenv("VULKAN_LAB_FILL_ENTRIES")) {
                const int want = std::clamp(std::atoi(v), 1,
                    static_cast<int>(kLabMaxCompositionEntries));
                uint32_t nextBase = 8u;
                while (static_cast<int>(labState_.entries.size()) < want &&
                       labState_.addMaterial(nextBase % kProceduralTextureBaseCount)) {
                    ++nextBase;
                }
                labState_.selectedEntry = 0u;
            }
            if (const char* v = std::getenv("VULKAN_LAB_SHAPE")) {
                const int index = std::atoi(v);
                if (index >= 0 && index < static_cast<int>(kLabShapeCount))
                    labState_.viewer.shape = static_cast<LabShape>(index);
            }
            if (const char* v = std::getenv("VULKAN_LAB_OBJECT_SCALE")) {
                labState_.viewer.objectScale = std::clamp(
                    static_cast<float>(std::atof(v)), 0.1f, 4.0f);
            }
            if (const char* v = std::getenv("VULKAN_LAB_ROTATION")) {
                float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
                if (std::sscanf(v, "%f,%f,%f", &yaw, &pitch, &roll) >= 1)
                    labState_.viewer.objectRotationDeg = glm::vec3(yaw, pitch, roll);
            }
            if (const char* v = std::getenv("VULKAN_LAB_MAPPING_SCALE")) {
                labState_.viewer.mappingScale = std::clamp(
                    static_cast<float>(std::atof(v)), 0.05f, 16.0f);
            }
            if (const char* v = std::getenv("VULKAN_LAB_OBJECT_SPACE")) {
                if (std::atoi(v) != 0)
                    labState_.viewer.mappingSpace = LabMappingSpace::Object;
            }
            if (std::getenv("VULKAN_LAB_LOADED") != nullptr) {
                for (LabCompositionEntry& e : labState_.entries)
                    e.settings.sdfEnabled = false;
            }
            if (const char* v = std::getenv("VULKAN_LAB_PREVIEW")) {
                const int mode = std::atoi(v);
                if (mode >= 0 && mode < static_cast<int>(kLabPreviewModeCount))
                    labState_.previewMode = static_cast<LabPreviewMode>(mode);
            }
            if (const char* v = std::getenv("VULKAN_LAB_BACKGROUND")) {
                labState_.distribution.backgroundCoverage = std::clamp(
                    static_cast<float>(std::atof(v)), 0.0f, 1.0f);
            }
            sanitizeLabState(labState_);
            labState_.touch();
            scene::LoadOptions options;
            options.labViewer = labState_.viewer;
            sceneManager_->requestGenerate(scene::kProceduralTextureLabType, options);
            std::cout << "[MyApp::setup] Procedural Texture Lab scene selected ("
                      << labState_.entries.size() << " entries, max active "
                      << labState_.distribution.maxActiveMaterials << ")\n";
        } else if (std::getenv("VULKAN_REALISM_TEST") != nullptr) {
            sceneManager_->requestGenerate(scene::kRealismTestType, {});
            std::cout << "[MyApp::setup] Realism test scene selected\n";
        } else if (std::getenv("VULKAN_SURFACE_EFFECTS_LAB") != nullptr ||
                   std::getenv("VULKAN_SURFACE_EFFECT_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kSurfaceEffectsLabType, {});
            std::cout << "[MyApp::setup] Surface Effects Lab scene selected\n";
        } else if (std::getenv("VULKAN_REAL_BRICK_WALL_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kRealBrickWallDestructionType, {});
            std::cout << "[MyApp::setup] Real Brick Wall Destruction scene selected\n";
        } else if (std::getenv("VULKAN_WALL_DESTRUCTION_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kWallDestructionType, {});
            std::cout << "[MyApp::setup] Wall Destruction scene selected\n";
        } else if (std::getenv("VULKAN_FOOTBALL_STADIUM_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kFootballStadiumType, {});
            std::cout << "[MyApp::setup] Football Stadium scene selected\n";
        } else if (std::getenv("VULKAN_HUMAN_ANATOMY_SCENE") != nullptr ||
                   std::getenv("VULKAN_HUMAN_ANATOMY_VALIDATION_SCENE") != nullptr) {
            sceneManager_->requestGenerate(
                HumanAnatomyValidationProject::kSceneTypeId, {});
            std::cout << "[MyApp::setup] Human Anatomy Validation scene selected\n";
        } else if (std::getenv("VULKAN_HUMAN_LOCOMOTION_SCENE") != nullptr) {
            sceneManager_->requestGenerate(
                HumanLocomotionValidationProject::kSceneTypeId, {});
            std::cout << "[MyApp::setup] Human Locomotion Validation scene selected\n";
        } else if (std::getenv("VULKAN_HUMAN_INTERACTION_SCENE") != nullptr ||
                   std::getenv("VULKAN_HUMAN_ENVIRONMENT_INTERACTION_SCENE") !=
                       nullptr) {
            sceneManager_->requestGenerate(
                HumanEnvironmentInteractionValidationProject::kSceneTypeId, {});
            std::cout << "[MyApp::setup] Human Environment Interaction Validation scene selected\n";
        } else if (std::getenv("VULKAN_HUMAN_SOCIAL_SCENE") != nullptr ||
                   std::getenv("VULKAN_HUMAN_SOCIAL_INTERACTION_SCENE") !=
                       nullptr) {
            sceneManager_->requestGenerate(
                HumanSocialInteractionValidationProject::kSceneTypeId, {});
            std::cout << "[MyApp::setup] Human Social Interaction Validation scene selected\n";
        } else if (std::getenv("VULKAN_HUMAN_VOICE_SCENE") != nullptr ||
                   std::getenv("VULKAN_HUMAN_SPEECH_SCENE") != nullptr) {
            sceneManager_->requestGenerate(
                HumanVoiceSpeechValidationProject::kSceneTypeId, {});
            std::cout << "[MyApp::setup] Human Voice and Speech Validation scene selected\n";
        } else if (std::getenv("VULKAN_HUMAN_CHARACTER_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kHumanCharacterType, {});
            std::cout << "[MyApp::setup] Human Character scene selected\n";
        } else if (std::getenv("VULKAN_SDF_MATERIALS_TEST") != nullptr ||
                   std::getenv("VULKAN_SDF_MATERIAL_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kSdfMaterialTestType, {});
            std::cout << "[MyApp::setup] SDF Materials test scene selected\n";
        } else if (std::getenv("VULKAN_SURFACE_MAPPING_SCENE") != nullptr) {
            scene::LoadOptions options;
            options.testMaterialBrushes = testMaterialBrushes_;
            sceneManager_->requestGenerate(scene::kSurfaceMappingTestType,
                                           options);
            std::cout << "[MyApp::setup] Surface Mapping test scene selected\n";
        } else if (std::getenv("VULKAN_DESERT_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kDesertType, {});
            std::cout << "[MyApp::setup] Desert scene selected\n";
        } else if (std::getenv("VULKAN_OPEN_WORLD") != nullptr) {
            sceneManager_->requestGenerate(scene::kOpenWorldType, {});
            std::cout << "[MyApp::setup] Open World scene selected\n";
        } else if (std::getenv("VULKAN_DYNAMIC_MATERIALS") != nullptr) {
            sceneManager_->requestGenerate(scene::kDynamicMaterialsType, {});
            std::cout << "[MyApp::setup] Dynamic Materials scene selected\n";
        } else if (std::getenv("VULKAN_LISBON") != nullptr) {
            sceneManager_->requestGenerate(scene::kLisbonType, {});
            std::cout << "[MyApp::setup] Lisbon scene selected\n";
        } else if (std::getenv("VULKAN_MAIN_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kMainType, {});
            std::cout << "[MyApp::setup] Main scene selected\n";
        } else if (std::getenv("VULKAN_MOON_SCENE") != nullptr ||
                   std::getenv("VULKAN_MOON_SURFACE_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kMoonTerrainType, {});
            std::cout << "[MyApp::setup] Lunar terrain scene selected\n";
        } else if (std::getenv("VULKAN_EARTH_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kEarthGlobalType, {});
            std::cout << "[MyApp::setup] Earth global planetary scene selected\n";
        } else {
            // Empty scene is a valid ready state; the manager's initial tab
            // is already marked ready and the renderer presents an empty world.
            std::cout << "[MyApp::setup] Empty scene: use File > Generate Scene "
                         "or File > Load Scene...\n";
        }
    }


    // Move vegetation texture setup into its own method for clarity
    void setupVegetationTextures();
    // Stream the selected brush entry's SDF description into the per-frame
    // BrushSdfUBO (preview raymarch + solid PAINT/REMOVE intersection).
    // Apply the selected brush SDF to the main scene's octree on the selected layer
    void applyBrushToScene();
    // ── Loader event listeners (Main scene infinite terrain) ─────────────
    // Attach/detach the active tab's loader-owned handler. Detaching before a
    // loader is replaced or destroyed keeps EventManager free of dangling
    // pointers; attaching resets the camera baseline so the new tab gets an
    // initial CameraMovedEvent on the next update.
    void attachTerrainListener(scene::SceneTab* tab);
    void detachTerrainListener();
    void publishCameraMovedEvent();
    // Runs deferred listener work after present and dispatches the returned
    // layer change collectors (never inside frame recording).
    void processTerrainListenerWork();
    // Apply one brush event to a layer's octree (shared by live apply and undo
    // replay); does not record history or advance previousTranslate.
    void applyBrushEventToLayer(const BrushEntry& entry, const glm::vec3& sweepStart, Layer::Id layer);
    // Push the brush's secondary-SDF authoring/segment state into its material.
    // Serialize/restore the layer base and manage the per-layer brush stack.
    void undoBrushLayer(Layer::Id layer, bool group);
    void pollBrushUndo();
    // ── Multi-scene window workspace ─────────────────────────────────────
    // Opens/focuses/closes tiled scene windows and owns their GPU views. The
    // tab bar remains the scene switcher for minimized scenes.
    void openSceneWindow(const scene::SceneTab* tab);
    void minimizeSceneWindow(const scene::SceneTab* tab);
    void closeAllSceneWindows();
    void tileAllSceneWindows();
    void pruneSceneWindows();
    void layoutSceneWindows();
    void updateSceneViewRenderers();
    void prepareSceneViewFrame(uint32_t frameIdx);
    void renderSceneWindowsUi();
    void recreateSceneViewTextures(SceneViewState& view);
    void destroySceneView(SceneViewState& view);
    void destroyAllSceneViews();
    SceneViewState* findSceneView(const scene::SceneTab* tab);
    SceneViewState* ensureSceneView(const scene::SceneTab* tab);
    int sceneTabIndex(const scene::SceneTab* tab) const;
    scene::SceneTab* activeSceneTab();

    // scene::SceneHost: GPU/renderer half of the scene lifecycle. SceneManager
    // owns tabs, cameras and the content thread; these hooks bind a tab to the
    // single shared render stack.
    void prepareContentLoad(scene::SceneTab& tab) override;
    void prepareLoadOptions(scene::LoadOptions& options) override;
    scene::LoadContext makeLoadContext(scene::SceneTab& tab) override;
    void contentLoadFinished(scene::SceneTab& tab, bool ok) override;
    bool applyAuthoredSceneEnvironment(scene::SceneTab& tab);
    void prepareTabSwitch(scene::SceneTab& from, scene::SceneTab& to) override;
    void finishTabSwitch(scene::SceneTab& to) override;
    void tabCreated(scene::SceneTab& tab) override;
    // Applies a TestShape selection: records the UI preference and asks the
    // manager for a rebuild using the current tree snapshot.
    void selectTestShape(TestShape shape);
    // Procedural Texture Lab integration (defined in src/app/MyApp.cpp).
    bool activeSceneIsLab() const;
    bool activeSceneIsOpenWorld() const;
    bool activeSceneIsBrickText() const;
    bool activeSceneIsMatrixSphere() const;
    bool activeSceneIsEarthGlobal() const;
    const EarthGlobalScene* activeEarthGlobalScene() const;
    bool activeSceneIsHumanCharacter() const;
    bool activeSceneIsClothesLab() const;
    bool activeSceneIsClothesLabShowcase() const;
    bool activeSceneIsVehicleLab() const;
    bool activeSceneHasHumanCharacter() const;
    bool activeSceneIsBiomeText() const;
    void syncCinematicSceneRuntime(float sceneTimeSeconds);
    void syncVehicleLabRuntime(float deltaTimeSeconds);
    bool activeSceneIsCivilizationLab() const;
    void syncCivilizationLabRuntime();
    void applyCivilizationLabRecipe();
    void applyCivilizationLabView(int mode);
    void focusVehicleLabSelected(const glm::vec3& target, float radius);
    void applyVehicleLabView(const glm::vec3& position, const glm::vec3& target);
    bool applyVehicleLabScenario(const std::string& scenario,
                                 std::string* error = nullptr);
    bool stampVehicleLabLayer();
    uint64_t vehicleLabGeometryHash() const;
    uint64_t vehicleLabMaterialHash() const;
    bool uploadVehicleLabMaterials(
        std::vector<uint32_t>* instanceBaseOut,
        std::vector<std::vector<uint32_t>>* instanceSlotsOut = nullptr);
    void syncHumanCharacterValidationState(const SceneDocument* document);
    void applyHumanCharacterValidationCamera();
    void syncClothesLabRuntime(const SceneDocument* document,
                               float sceneTimeSeconds,
                               bool beforeCharacterUpdate);
    void applyClothesLabCamera();
    bool applyOpenWorldTerrain(const OpenWorldTerrainSettings& terrainSettings);
    void syncOpenWorldTerrainWidget(bool forceReload);
    void updateWildlifeRuntime(float deltaTime);
    void updateInsectEcologyRuntime(float deltaTime);
    // Phase 8 spatial climate runtime bridge: applies the active Open World
    // climate config to the active scene WeatherSystem once per applied field
    // and publishes compact climate parameters for snow/wetness shading.
    void syncActiveClimate();
    void applyOpenWorldClimateToWeather(const struct ClimateConfig& config);
    // Scene-local vegetation LOD hand-off: uses the active Open World density
    // field's lodDistanceMeters when environmental vegetation is enabled, else
    // the global Settings::impostorDistance.
    float effectiveVegetationLodDistance() const;
    void setLabSceneActive(bool active);
    void onLabEdited(bool geometryRebuild);
    void requestLabRebuild();
    void orbitLabCamera(float yawDeltaDeg, float pitchDeltaDeg);
    void zoomLabCamera(float factor);
    void resetLabCamera();
    void syncLabCompositionTable();
    void applyLabStudioEnvironment(bool force);
    void refreshLabWidgetProfile();
    void onTestTextConfigChanged(const TestTextConfig& config);
    void onTestMaterialBrushesChanged(const std::array<int, 2>& brushes);
    bool gpuBusy() const override;
    // Owns the secondary-SDF pattern / blend-test material overrides. Created
    // once the material table and SceneMaterialController exist.
    std::unique_ptr<app::SceneMaterialOverrides> materialOverrides_;
    // MusicScene: push the current analysis frame into the nine secondary-SDF
    // pattern materials (CPU-side; the shader only reads the material fields).
    void applyMusicSceneAudio();
    // Content predicates forwarded to the manager (single source of truth).
    bool sceneContentLoading() const {
        return sceneManager_ && sceneManager_->contentLoading();
    }
    bool sceneContentReady() const {
        return sceneManager_ && sceneManager_->contentReady();
    }
    bool sceneContentBusy() const {
        return sceneManager_ && sceneManager_->contentBusy();
    }
    // True once every canonical scene-forest layer of the active scene has
    // its late-bound foliage/impostor assets attached, or the scene has no
    // scene-local forest. Used by headless animation autotests to wait for
    // Madeira/Lisbon's asynchronous forest drain before recording.
    bool sceneForestAssetsReady() const;
    // Start the scene server if settings.serveScene is set and it is not
    // running. Called before tessellation dispatch so the server sees every
    // chunk event of a fresh content build.
    void startSceneServerIfEnabled();
    // Builds the GPU droplet sim + renderer for the active scene (once).
    void ensureDroplets();
    void action();
    // Shared scene state reset (join thread, wait GPU, clear meshes/octrees/handlers)
    void resetSceneState(bool clearOctreeContent = true);

    // ── Phase 5 renderer/world chunk residency coordination ──────────────
    // Bind/unbind the production CPU-only gate provider to an explicitly
    // enabled LocalScene residency manager. Bind only while that scene is the
    // active local rendered scene; unbind before renderer/scene teardown.
    bool bindChunkResidency(LocalScene& scene);
    void unbindChunkResidency();
    // Explicit main-thread pump (called only when a local residency manager is
    // active): consumes queued invalidations, binds if needed, and runs
    // bounded residency maintenance unless SceneServer blocks transitions.
    void pumpChunkResidency();
    bool pumpProgressiveGpuStreaming(uint32_t frameIndex);
    bool pumpProgressiveGpuValidationDriver(uint32_t frameIndex);
    bool initializeProgressiveGpuValidationDriver();
    bool applyProgressiveGpuValidationSteps(std::size_t beginStep,
                                            std::size_t endStep);
    void resetProgressiveGpuValidationDriver();
    void consumeChunkResidencyInvalidations();
    uint64_t currentSceneContentEpoch() const;
    bool isRaymarchResultCurrent(const RaymarchBuildResult& result,
                                 const Scene* sourceScene) const;
    void invalidateForChunkResidencyEvent(const ChunkKey& key,
                                          bool clearCollector,
                                          bool skipEpochBump = false);
    // Replay the deduplicated scene change events into the renderer handlers
    // (replaces UniqueOctreeChangeHandler::handleEvents).
    void dispatchLayerEvents(Layer::Id layer);
    void dispatchAllEvents();
    // Rebuild collectors + renderer handlers for the active scene's current
    // layer list. Safe to call any time on the main thread: grows
    // SceneRenderer states + collectors, rebuilds handlers only when the
    // count changed (existing handlers stay valid — SceneRenderer states are
    // heap-allocated).
    void ensureLayerHandlers();
    // Sync after LayersWidget add/remove: ensure handlers + clear GPU for
    // removed layers. Called from update() (poll) and explicitly by the widget.
    void syncLayers();
    // Re-queue one layer's chunks for tessellation (used after re-enable or
    // renderer switch). Re-emits the layer into its collector and dispatches
    // it on a worker thread; GPU upload follows progressively on the main
    // thread. Safe to call from the UI thread.
    void repopulateLayer(Layer::Id layer);

    // App-global tree layers: install the shared Layer objects into a scene and
    // publish the finished assets once the background build joins.
    void installGlobalLayers(Scene& scene);
    // Per-tab wrapper: terrain scenes adopt the shared forest; Lisbon/Madeira
    // use their own scene-local forest instead.
    void installGlobalLayersForTab(scene::SceneTab& tab);
    // Drops the nine scene-local forest layers (Lisbon/Madeira) when a tab is
    // regenerated as a terrain scene, so the shared ids 3..11 stay free.
    void removeSceneForestLayers(LocalScene& scene);
    // Adds the five Lisbon-owned landmark layers (Cristo Rei, Ponte 25 de
    // Abril, Castelo de São Jorge, Aqueduto das Águas Livres, Padrão dos
    // Descobrimentos) when a Lisbon type is about to be generated. Idempotent
    // by name.
    void ensureSceneForestLayers(Scene& scene);
    // Adds the eight scene-local desert plant layers (four families x two
    // generations, reserved ids 17..24) before a Desert content load.
    void ensureDesertPlantLayers(Scene& scene);
    void removeDesertPlantLayers(LocalScene& scene);
    // Creates the extra layers declared by a `.vkscene` document (landmarks,
    // plants, scene-local forest) by explicit stable id/name/renderer.
    void ensureDocumentLayers(Scene& scene, const SceneDocument& document,
                              const SceneDocument* previousDocument = nullptr);
    // Serialize the active tab's `.vkscene` recipe (Save Scene with a
    // .vkscene path). Binary `.scene` snapshots still go through LocalScene.
    bool saveActiveSceneDocument(const std::string& path);
    // Effective presentation flags of a tab: a `.vkscene` document overrides
    // the built-in registry metadata for loaded/custom recipes.
    bool sceneTestShapePicker(const scene::SceneTab& tab) const;
    bool sceneMusicReactive(const scene::SceneTab& tab) const;
    void pollGlobalTrees();

    // ── H3 (perf report 29): debug overlay collection gate ─────────────────
    // Applies Settings::showSDFDebug / showBoundingBoxes to the debug
    // renderers' collection bits (startup + every frame, so a widget toggle is
    // picked up). The draw path keeps checking the settings itself; this only
    // starts/stops the subtree walks and their retained records. A false->true
    // transition runs one re-collection pass so the overlay is complete
    // immediately. Main thread only.
    void applyDebugOverlaySettings();

    // One-shot re-collection of both debug overlays for every live chunk
    // (no re-tessellation, no upload). See applyDebugOverlaySettings().

    // ── Octree SDF raymarch (only terrain path) ───────────────────────────
    // CPU signature of the solid-layer list (ids/enabled/renderer/octree
    // pointer) so add/remove/replace/re-renderer changes mark the node table
    // dirty without per-frame tree walks.
    uint64_t raymarchLayerSignature() const;
    // Debounced rebuild + publish of the node table. Mutations mark
    // raymarchDirty_ where they happen (brush apply, scene load), never from
    // chunk-upload traffic: tessellation does not change octree SDF data.
    void refreshRaymarchTable(float deltaTime);
    // Pack/upload the active scene's compressed GPU table when its documents,
    // compression config/LOD/debug settings or raymarch root order change.
    void refreshCompressedTable(uint64_t frameIndex);
    void clearCompressedTable();
    // Join an in-flight table/vegetation worker before destroying or clearing
    // the scene it reads.
    void waitForRaymarchBuild();
    void waitForRaymarchSamples();
    void pollRaymarchSamples();
    void startRaymarchSamples(std::unique_ptr<PendingRaymarchSamples> job);
    // Worker half of the raymarch rebuild: samples grass positions from the
    // table's surface nodes without touching the renderer or GPU state.
    // `previous` is the immutable published set captured by the worker; with
    // `scoped` set only the buckets that intersect `dirty` are re-placed and
    // the rest are carried over unchanged.
    // Main-thread half: clear the old set and enqueue the worker's buckets.
    // Replaces the previous vegetation set after a table rebuild.
    void generateVegetationFromRaymarchTable();
    // Record/merge the dirty layer region at the paint funnel.
    void markRaymarchDirtyRegion(Layer::Id layer, const glm::vec3& min,
                                 const glm::vec3& max);
    void markRaymarchDirtySphere(Layer::Id layer, const glm::vec3& center,
                                 float radius);
    void markRaymarchWholeLayerDirty(Layer::Id layer);
    void markRaymarchWorldDirty();
    // Copies every live Layer::impostor() into the GPU impostor renderer and
    // reveals/hides the hidden tree layer from the nearest instance distance.
    void refreshTreeImpostorAssets();
    void updateTreeRealLayer();
    // Rebuild and upload the instanced leaf cards when the layer assets or
    // FoliageSettings change. Cheap no-op in the steady state.
    void refreshTreeFoliageAssets();
    // Rebuilds/merges the SDF-repetition vegetation scene when the biome
    // samples, tree foliage layers, scene document or SDF vegetation settings
    // changed. Cheap no-op in the steady state.
    void syncSdfVegetationScene();
    uint64_t sdfVegetationSettingsSignature() const;
    uint64_t sdfGrassSceneSignature() const;
    uint64_t sdfLeafSceneSignature() const;
    uint64_t sdfPitchSceneSignature(const SceneDocument* document) const;
    bool sdfGrassSceneReady() const;
    bool treeFamilyEnabled(treebiome::Family family) const;

    // Start the background tessellation thread for the current scene. Every
    // layer dispatches on its own thread so all layers tessellate truly in
    // parallel. `completionLog` is printed verbatim once all threads join.
    void startTessellationThreads(const char* completionLog) {
        ensureLayerHandlers();
        std::vector<Layer::Id> ids;
        if (world) {
            Scene& scene = world->activeScene();
            for (size_t i = 0; i < scene.layerCount(); ++i)
                if (const Layer* l = scene.layerAt(i)) ids.push_back(l->id());
        }
        sceneDispatchRunning_.store(true, std::memory_order_relaxed);
        sceneProcessThread = std::thread([this, completionLog, ids]() {
            std::vector<std::thread> workers;
            workers.reserve(ids.size());
            for (Layer::Id id : ids)
                workers.emplace_back([this, id]() { dispatchLayerEvents(id); });
            for (auto& t : workers) t.join();
            sceneDispatchRunning_.store(false, std::memory_order_release);
            std::cout << completionLog;
        });
    }

    // Parse "host:port" into a RemoteScene endpoint. Returns false on garbage.
    static bool parseRemoteEndpoint(const std::string& s, RemoteScene::Endpoint& out) {
        const size_t colon = s.rfind(':');
        if (colon == std::string::npos || colon == 0 || colon + 1 >= s.size()) return false;
        try {
            const int port = std::stoi(s.substr(colon + 1));
            if (port <= 0 || port > 65535) return false;
            out.host = s.substr(0, colon);
            out.port = static_cast<uint16_t>(port);
            return !out.host.empty();
        } catch (...) {
            return false;
        }
    }

    // Download the remote snapshot into the collectors. On failure the caller
    // falls back to LocalScene (collectors are cleared first).
    void loadRemoteScene();
    // Recurring dispatch loop for the live remote stream. Reuses
    // sceneProcessThread (joined by the existing reset/shutdown paths).
    // The loop runs while remoteDispatchRun is set; stopRemoteDispatch()
    // flips it and joins (safe to call in local mode too: no-op).
    std::atomic<bool> remoteDispatchRun{false};
    void startRemoteDispatchLoop() {
        ensureLayerHandlers();
        remoteDispatchRun = true;
        sceneProcessThread = std::thread([this]() {
            std::cout << "[MyApp] remote dispatch loop started\n";
            while (remoteDispatchRun.load()) {
                dispatchAllEvents();
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
            std::cout << "[MyApp] remote dispatch loop stopped\n";
        });
    }
    void stopRemoteDispatch() {
        if (remoteDispatchRun.exchange(false)) {
            if (sceneProcessThread.joinable()) sceneProcessThread.join();
        }
    }
    // Disconnect the remote scene first (wakes mesh fetchers blocked on the
    // socket), before any thread joins or pool stops below.
    void stopRemoteStreaming() {
        stopRemoteDispatch();
        if (remoteScene) remoteScene->disconnect();
    }

// (setup implementation defined out-of-line below)

    bool drainTreeMaterialActivation() {
        if (!proceduralMaterials_ ||
            proceduralMaterials_->activationGeneration() == 0) {
            treeMaterialActivationFailed_ =
                proceduralTextureRecreationFailed_;
            return !treeMaterialActivationFailed_;
        }
        std::string activationError;
        if (!proceduralMaterials_->activatePendingBrushes(&activationError)) {
            treeMaterialActivationFailed_ = true;
            if (!treeMaterialActivationFailureLogged_) {
                treeMaterialActivationFailureLogged_ = true;
                std::cerr << "[TreeMaterials] activation failed: "
                          << activationError << std::endl;
            }
            return false;
        }
        treeMaterialActivationFailed_ = false;
        proceduralTextureRecreationFailed_ = false;
        treeMaterialActivationFailureLogged_ = false;
        return true;
    }

    bool treeMaterialActivationReady() const {
        if (!proceduralMaterials_)
            return true;
        if (proceduralMaterials_->activationGeneration() == 0)
            return !treeMaterialActivationFailed_ &&
                   !proceduralTextureRecreationFailed_;
        return !treeMaterialActivationFailed_ &&
               !proceduralTextureRecreationFailed_ &&
               proceduralMaterials_->isActivationReady(
                   proceduralMaterials_->activationGeneration());
    }

    void update(float deltaTime) override {
        if (animationStudio_) animationStudio_->beginInteractiveFrame(deltaTime);
        // Deterministic animation mode drives scene time from the evaluated
        // animation timestamp and fixed frame delta; real-time mode below
        // keeps the original wall-clock accumulation untouched.
        const float simDelta = deterministicAnimationActive_
            ? deterministicFrameDelta_ : deltaTime;

        // Vehicle Lab: configure on scene entry, tick panel animation and
        // re-stamp the dedicated Vehicle layer when component state changed.
        syncVehicleLabRuntime(simDelta);
        // Civilization Labs: configure recipe editor + live regeneration state.
        syncCivilizationLabRuntime();

        // Agent queue first: camera/scene/layer commands must be applied
        // before input and before this frame's camera-derived state is built.
        if (agent_ && !animationOfflineRenderActive_) agent_->drainTasks();

        // Pump dirty procedural material slots before frame recording. The
        // generator coalesces/throttles edits and dispatches only dirty stages.
        if (proceduralMaterials_) {
            proceduralMaterials_->setQuality(settings.proceduralSdf);
            proceduralMaterials_->update(this, simDelta);
            (void)drainTreeMaterialActivation();
        }
        // Cinematic scene runtimes: deterministic brick-sign construction and
        // biome-text composition/flow. Driven by the same scene clock as the
        // rendered frame and applied before the lab table upload below.
        {
            const float cinematicSceneTime = deterministicAnimationActive_
                ? deterministicSceneTime_ : (mainTime + deltaTime);
            syncCinematicSceneRuntime(cinematicSceneTime);
        }
        // Procedural Texture Lab: revision-gated table upload (only modified
        // entry records) and debounced structural rebuild requests.
        syncLabCompositionTable();
        if (labSceneActive_ && sceneManager_ &&
            std::getenv("VULKAN_LAB_PREVIEW_SWEEP") != nullptr &&
            sceneContentReady() && !sceneContentLoading() && !sceneContentBusy() &&
            labPreviewSweepIndex_ < static_cast<int>(kLabPreviewModeCount)) {
            labState_.previewMode = static_cast<LabPreviewMode>(labPreviewSweepIndex_);
            labState_.touch();
            if (proceduralTextureLabWidget)
                proceduralTextureLabWidget->applyPreviewDebugMode();
            std::cout << "[ProceduralTextureLab] preview sweep mode="
                      << labPreviewSweepIndex_ << " name="
                      << labPreviewModeName(labState_.previewMode) << std::endl;
            ++labPreviewSweepIndex_;
        }
        if (!labLiveEditDone_ && labSceneActive_ && sceneManager_ &&
            std::getenv("VULKAN_LAB_LIVE_EDIT") != nullptr &&
            sceneContentReady() && !sceneContentLoading() && !sceneContentBusy()) {
            labLiveEditDone_ = true;
            if (!labState_.entries.empty()) {
                LabCompositionEntry& edited = labState_.entries[0];
                edited.settings.primaryColor = glm::vec3(0.62f, 0.36f, 0.18f);
                edited.settings.roughness = 0.42f;
                edited.settings.jointDepth = 0.81f;
                if (labState_.entries.size() > 1u)
                    labState_.entries[1].amount = 0.55f;
            }
            labState_.distribution.backgroundCoverage = 0.08f;
            labState_.distribution.noiseScale = 0.031f;
            sanitizeLabState(labState_);
            labState_.touch();
            std::cout << "[ProceduralTextureLab] headless live edit applied (no scene rebuild): entries="
                      << labState_.entries.size() << " revision="
                      << labState_.revision << std::endl;
            syncLabCompositionTable();
        }
        if (labRebuildPending_ && labSceneActive_ && sceneManager_ &&
            !sceneContentBusy() && !sceneContentLoading()) {
            requestLabRebuild();
        }

        if (deltaTime > 0.0f) profiler_.times().fps = 1.0f / deltaTime;
        auto cpuUpdateT0 = std::chrono::high_resolution_clock::now();

        // Suppress all normal input when radial menu is visible
        bool radialMenuVisible = radialMenu && radialMenu->IsVisible();

        if (!radialMenuVisible && !deterministicAnimationActive_) {
            keyboardPublisher.update(getWindow(), &commandManager, camera, simDelta, &controllerManager, &brushManager, false);
            gamepadPublisher.update(&commandManager, camera, simDelta, &controllerManager, &brushManager, false);
            nunchukPublisher.update();
            nunchukPublisher.applyControls(&commandManager, camera, simDelta,
                                           &controllerManager, &brushManager,
                                            (world && !useRemote && !sceneContentLoading() &&
                                             world->scene().findLayer(LAYER_OPAQUE))
                                                ? world->scene().findLayer(LAYER_OPAQUE)->octree() : nullptr);
        } else if (deterministicAnimationActive_) {
            // Camera/brush input is locked while animation playback or an
            // offline render owns the scene state.
            nunchukPublisher.update();
        } else {
            // Still poll nunchuk state so Home/A button edge detection works
            nunchukPublisher.update();
            // Poll gamepad left stick for radial menu input
            gamepadPublisher.pollLeftStick();
        }

        // Mouse: suppress when radial menu is visible or ImGui captures mouse.
        // A tiled scene pane is an ImGui window, but its image area is the 3D
        // viewport: allow look/drag there while real widgets still win.
        bool mouseSuppressed = deterministicAnimationActive_ ||
            (ImGui::GetIO().WantCaptureMouse && !scenePaneCameraHover_)
            || radialMenuVisible;
        mousePublisher.update(&commandManager, camera, &controllerManager,
                             &brushManager, mouseSuppressed);
        commandManager.processQueued();
        eventManager.processQueued();

        // Music analysis advances every frame, even with the UI hidden or the
        // Music widget closed: MusicScene / water read the features in
        // preRenderPass. tick() is main-thread only and never blocks.
        if (mp3Widget && !deterministicAnimationActive_) {
            mp3Widget->tick();
            if (sceneRenderer && sceneRenderer->waterRenderer) {
                const AudioFeatures& af = mp3Widget->audioFeatures();
                const bool active = mp3Widget->musicReactiveActive() && af.valid;
                sceneRenderer->waterRenderer->updateMusicAudio(
                    af.amplitude, af.bassEnergy, af.midEnergy, af.highEnergy,
                    af.beatIntensity, active);
            }
        }
        if (!deterministicAnimationActive_) applyMusicSceneAudio();
        if (speechAudioBackend_) {
            speechAudioBackend_->setListener(camera.getPosition(),
                                             camera.getForward(),
                                             camera.getUp());
            speechAudioBackend_->update(deltaTime);
        }
        humanCharacterController_.setSpeechListener(camera.getPosition(),
                                                    camera.getForward(),
                                                    camera.getUp());

        // ── Radial menu toggle and input ──
        if (radialMenuHandler) {
            radialMenuVisible = radialMenuHandler->update(loadedTextureLayers);
        }

        // Phase 0: deterministic benchmark camera overrides any input motion
        // after the event queue has been processed.
        if (!deterministicAnimationActive_) applyBenchCameraPath();
        if (animationStudio_) animationStudio_->applyInteractiveState();
        if (!animationOfflineRenderActive_ && activeSceneIsHumanCharacter())
            applyHumanCharacterValidationCamera();
        if (!animationOfflineRenderActive_ && activeSceneIsClothesLab())
            applyClothesLabCamera();
        if (!animationOfflineRenderActive_) checkAnimationAutoTest();
        publishAnimationEditorRenderStatus();

        // Every camera path above has now run (input, agent commands, bench
        // path). Publish the resulting pose once so camera-following systems
        // see all of them through one event instead of polling.
        publishCameraMovedEvent();

        // Headless window-workspace validation: open the active scene in a
        // tiled window as soon as its content is displayable.
        if (sceneWindowAutoOpen_ && !sceneWindowAutoOpened_ &&
            sceneManager_ && sceneContentReady() && !sceneContentLoading()) {
            openSceneWindow(activeSceneTab());
            sceneWindowAutoOpened_ = true;
        }

        // Headless split-screen validation: one extra Test tab, then tile both.
        if (sceneWindowTestPhase_ >= 0 && sceneManager_ &&
            sceneContentReady() && !sceneContentLoading()) {
            if (sceneWindowTestPhase_ == 0 && sceneManager_->tabCount() == 1) {
                sceneWindowTestPhase_ = 1;
                scene::LoadOptions options;
                options.testShape = selectedTestShape_ == TestShape::DirectionalSphereVoronoi
                    ? TestShape::DirectionalSpherePerlin
                    : TestShape::DirectionalSphereVoronoi;
                options.testText = testTextConfig_;
                sceneManager_->requestNewTab(scene::kTestType, options, true);
                std::cout << "[SceneWindows] second Test tab requested\n";
            } else if (sceneWindowTestPhase_ == 1 &&
                       sceneManager_->tabCount() >= 2) {
                sceneWindowTestPhase_ = 2;
                tileAllSceneWindows();
                std::cout << "[SceneWindows] tiled " << sceneManager_->tabCount()
                          << " scenes\n";
            } else if (sceneWindowTestPhase_ == 2 &&
                       !sceneWindowAction_.empty() &&
                       ++sceneWindowActionFrame_ == 4) {
                const scene::SceneTab* focused = sceneWindowLayout_.focused();
                if (sceneWindowAction_ == "maximize") {
                    sceneWindowLayout_.maximize(focused);
                } else if (sceneWindowAction_ == "minimize") {
                    minimizeSceneWindow(focused);
                } else if (sceneWindowAction_ == "close") {
                    const int closeIndex = sceneTabIndex(focused);
                    minimizeSceneWindow(focused);
                    if (closeIndex >= 0 && sceneManager_->tabCount() > 1)
                        sceneManager_->requestClose(static_cast<size_t>(closeIndex));
                } else if (sceneWindowAction_ == "closeall") {
                    closeAllSceneWindows();
                } else if (sceneWindowAction_ == "restore") {
                    sceneWindowLayout_.maximize(focused);
                    sceneWindowLayout_.maximize(nullptr);
                }
                std::cout << "[SceneWindows] action: " << sceneWindowAction_
                          << std::endl;
            }
        }

        // Phase 3 capture helper: count only post-load frames, then request
        // the normal clean exit so the existing exit-screenshot path saves the
        // final swapchain image.
        // Headless captures must wait for the asynchronous raymarch table:
        // counting "content ready" frames before the first revision would
        // capture an empty scene. Remote/inactive raymarch is immediately ready.
        const bool raymarchReady =
            useRemote || !sceneRenderer || !sceneRenderer->octreeRaymarchRenderer ||
            (raymarchTable_.version != 0 && !raymarchBuildFuture_.valid());
        const bool mappingReady =
            !surfaceMappingManager_ || surfaceMappingManager_->readyForCapture();
        // A cold asynchronous procedural shader compile must not exit the
        // headless run on frames that still render the flat fallback; wait for
        // the requested variant's job(s) to publish and be adopted.
        const bool proceduralPipelinesReady =
            useRemote || !sceneRenderer ||
            !sceneRenderer->octreeRaymarchRenderer ||
            !sceneRenderer->octreeRaymarchRenderer->proceduralPipelinesPending();
        if (benchExitAfterFrames_ > 0 && sceneContentReady() &&
            !sceneContentLoading() && raymarchReady && mappingReady &&
            proceduralPipelinesReady) {
            if (++benchReadyFrames_ >= benchExitAfterFrames_) {
                std::cout << "[Bench] capture frame reached (" << benchExitAfterFrames_
                          << " ready frames); requesting exit" << std::endl;
                benchExitAfterFrames_ = 0;
                requestClose();
            }
        }


        // Phase 5: explicit opt-in residency pump. Only runs when the active
        // LocalScene already owns an explicitly enabled manager; consumes
        // queued invalidations and performs bounded maintenance before the
        // raymarch table refresh below. Served scenes remain a no-op inside.
        if (!isLoading && world && !useRemote &&
            sceneContentReady() && !sceneContentLoading()) {
            pumpChunkResidency();
        }

        // Drain the pending mesh queue populated by the background scene-loading
        // thread.  GPU uploads happen here on the main thread so newly generated
        // chunks become visible progressively without blocking the render loop.
        // Process pending meshes at a controlled rate (10 per frame).
        // Chunks closest to the camera are uploaded first. Drains pending
        // entries from the ONE shared queue.
        // S2: while the content worker owns the octrees, skip every scene
        // reader (syncLayers, maxChunkLod, drain/publish). There are no new
        // chunks during the build, and the tree must not be read concurrently.
        if (sceneRenderer && !isLoading && !sceneContentLoading()) {
            // Dynamic layers: pick up LayersWidget add/remove without restart.
            syncLayers();
            std::deque<PendingMeshData> pendingBatch;
            sceneRenderer->drainPendingMeshes(pendingBatch, 16);
            sceneRenderer->processPendingMeshes(this, pendingBatch);
        }

        if (!isLoading && world && !useRemote &&
            sceneContentReady() && !sceneContentLoading()) {
            pumpChunkResidencyRuntimeValidation();
        }
        // Octree SDF raymarch: rebuild the node table on a debounce and keep
        // every frame slot's revision current. Uploading here is safe: the
        // frame-slot fence for getCurrentFrame() was waited before update().
        // S2: the table reads the octree; build it only once content is final.
        if (sceneRenderer && sceneRenderer->octreeRaymarchRenderer &&
            sceneContentReady() &&
            !sceneContentLoading()) {
            // Do not publish a raymarch revision referencing tree procedural
            // brushes until their checked activation succeeded for this scene
            // generation. Pending requests stay queued for retry on the next
            // main/render-thread drain.
            if (treeMaterialActivationReady()) {
                refreshRaymarchTable(simDelta);
                const uint64_t frameIndex = getCurrentFrame();
                OctreeRaymarchRenderer& raymarch =
                    *sceneRenderer->octreeRaymarchRenderer;
                bool progressiveActive =
                    raymarch.hasPublishedProgressiveGpuRepresentation();
                if (raymarch.progressiveGpuStreamingEnabled()) {
                    // Always pump after publication too: this drives Task G
                    // successive refinements and Task F frame-slot rebinding/
                    // completion for every frame (the earlier short-circuit
                    // skipped both whenever a representation was published).
                    if (pumpProgressiveGpuStreaming(
                            static_cast<uint32_t>(frameIndex)))
                        progressiveActive = true;
                }
                if (!progressiveActive)
                    raymarch.upload(frameIndex, raymarchTable_);
                refreshCompressedTable(frameIndex);
            }
        }
        updateWildlifeRuntime(simDelta);
        updateInsectEcologyRuntime(simDelta);
        combinedAnimalRenderBodies_.clear();
        if (!wildlifeRenderBodies_.empty() || !insectRenderBodies_.empty()) {
            const std::size_t cap = kDynamicSdfMaxBodies;
            for (const DynamicSdfBodyGpu& b : wildlifeRenderBodies_) {
                if (combinedAnimalRenderBodies_.size() >= cap) break;
                combinedAnimalRenderBodies_.push_back(b);
            }
            for (const DynamicSdfBodyGpu& b : insectRenderBodies_) {
                if (combinedAnimalRenderBodies_.size() >= cap) break;
                combinedAnimalRenderBodies_.push_back(b);
            }
        }
        if (sceneRenderer && sceneRenderer->octreeRaymarchRenderer) {
            OctreeRaymarchRenderer* r = sceneRenderer->octreeRaymarchRenderer.get();
            r->setDynamicSdfSimulation(wallDestructionRenderActive_
                ? &wallDestructionSimulation_ : nullptr);
            r->setDynamicSdfMasonrySimulation(realBrickSimulationActive_
                ? &realBrickSimulation_ : nullptr);
            const std::vector<DynamicSdfBodyGpu>* dynamicBodiesOverride =
                nullptr;
            if (activeSceneIsBrickText()) {
                dynamicBodiesOverride = &brickTextRuntime_.bodies();
            } else if (activeSceneIsClothesLab() &&
                       clothesLabController_.renderReady()) {
                dynamicBodiesOverride = &clothesLabController_.renderBodies();
            } else if (activeSceneHasHumanCharacter()) {
                dynamicBodiesOverride = &humanCharacterController_.bodies();
            } else if (!combinedAnimalRenderBodies_.empty()) {
                dynamicBodiesOverride = &combinedAnimalRenderBodies_;
            }
            r->setDynamicSdfBodiesOverride(dynamicBodiesOverride);
            const std::vector<glm::vec4>* characterWordsOverride = nullptr;
            if (activeSceneIsClothesLab() && clothesLabController_.renderReady())
                characterWordsOverride = &clothesLabController_.renderWords();
            else if (activeSceneHasHumanCharacter() && !activeSceneIsBrickText())
                characterWordsOverride =
                    &humanCharacterController_.characterSdfWords();
            r->setDynamicSdfCharacterWordsOverride(characterWordsOverride);
            r->uploadDynamicSdf(static_cast<uint32_t>(getCurrentFrame()));
        }

#ifdef DEBUG
        // VRAM headroom watchdog: on 4 GB iGPUs (e.g. Radeon 680M) exceeding
        // device-local memory makes radv/amdgpu cancel the CS -> device lost
        // (observed at the end of the bulk chunk-upload burst). Log the
        // device-local heap usage every ~5 s so regressions are visible in
        // run.log instead of surfacing only as a mysterious device lost.
        if (++vramWatchdogCounter_ >= 300) {
            vramWatchdogCounter_ = 0;
            logVmaHeapBudget();
        }
#endif

        // Drive the async streaming subsystem each frame. prepareFrameWaits()
        // registers upload completion semaphores with this frame's submit, and
        // processUploads() submits as many queued jobs as staging allows — no
        // fixed per-frame cap. (Terrain/water copies currently still go
        // through IndirectRenderer; this is the integration point for migrating
        // them onto UploadManager.)
        if (sceneRenderer)
            sceneRenderer->streamer.update(this);

        // Streaming uploads stay asynchronous. The raymarch path owns local
        // terrain and does not need the old blocking initial flush; other
        // scene content registers its upload semaphores via prepareFrameWaits().

        // Drain the vegetation placement queue so chunkBuffers is populated
        // before preRenderPass records read barriers.  Must happen here
        // because barriers cannot be emitted inside dynamic rendering, and
        // draw() runs inside beginPass/endPass.
        if (sceneRenderer && sceneRenderer->vegetationRenderer) {
            sceneRenderer->vegetationRenderer->processPendingChunks(64);
        }

        if (deterministicAnimationActive_) {
            // Deterministic mode: scene time is the evaluated animation
            // timestamp (derived from the frame index), never accumulated from
            // wall-clock deltas. Stateful steps use the fixed frame delta.
            mainTime = deterministicSceneTime_;
            lastFrameDelta = deterministicFrameDelta_;
        } else {
            mainTime += deltaTime;
            lastFrameDelta = deltaTime;
        }
        // Frozen clock (VULKAN_CLOUD_TIME, reference scenes): every shared-wind
        // consumer (clouds, water ripples, weather dust, src/world/vegetation/foliage
        // sway) samples the same deterministic clock, so separate runs are
        // reproducible.
        const float sceneClock =
            (cloudTimeFreeze_ >= 0.0f) ? cloudTimeFreeze_ : mainTime;
        // Weather transitions (season/time-of-day/preset) write the live
        // scene's directional light and settings blocks before the sky/cloud/
        // atmosphere uploads below. The active scene owns its WeatherSystem;
        // only its primary-light widget binding is refreshed per frame.
        refreshPrimaryLightBinding();
        syncActiveClimate();
        if (activeWeather_) {
            activeWeather_->update(simDelta);
            // Distance-delayed thunder one-shots (skipped in deterministic
            // offline renders, which do not play realtime audio).
            if (!deterministicAnimationActive_) {
                const weather::PrecipitationSettings& precip =
                    activeWeather_->precipitationSettings();
                if (precip.thunderAudioEnabled && mp3Widget) {
                    weather::ThunderEvent ev;
                    while (activeWeather_->popThunderEvent(ev)) {
                        mp3Widget->playOneShot(
                            "assets/weather/thunder.wav", ev.volume,
                            0.85f + 0.25f * (static_cast<float>(ev.seed & 15u) / 15.0f));
                    }
                }
            }
        }
        // Anatomy validation key-light override is re-applied after weather
        // updates so static/transition weather writes cannot erase it before
        // fillLightingUniform packs the UBO.
        if (anatomyKeyDirOverrideActive_) {
            if (lighting::LightCollection* lights = activeLightCollection()) {
                lights->withFirstDirectional(
                    [&](lighting::DirectionalLight& light) {
                        light.setDirection(anatomyKeyDirOverride_);
                    });
            }
        }
        const float vegetationLodDistance = effectiveVegetationLodDistance();
        if (sceneRenderer && sceneRenderer->vegetationRenderer) {
            sceneRenderer->vegetationRenderer->setWindTime(sceneClock);
            sceneRenderer->vegetationRenderer->setImpostorDistance(
                vegetationLodDistance);
        }
        if (sceneRenderer && sceneRenderer->foliageRenderer) {
            // Leaf cards follow the shared wind field's global speed: the fBm
            // field's own direction is per-point, so the card sway uses the
            // ambient amplitude with a fixed diagonal for its bulk direction.
            const auto& wind = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->getWindSettings()
                : weather::WindSettings{};
            const glm::vec3 windDirection(0.85f, 0.0f, 0.45f);
            const float windStrength = wind.enabled
                ? std::max(0.0f, wind.fbmAmplitude / 16.0f) : 0.0f;
            // The near cards only need to reach the real-to-impostor hand-off;
            // beyond it the atlas billboards own the tree, so cap the card
            // cull distance at the shared impostor distance.
            foliage::FoliageSettings drawSettings = settings.foliage;
            if (vegetationLodDistance > 0.0f &&
                (drawSettings.cullDistance <= 0.0f ||
                 drawSettings.cullDistance > vegetationLodDistance)) {
                drawSettings.cullDistance = vegetationLodDistance;
            }
            sceneRenderer->foliageRenderer->setSettings(drawSettings);
            sceneRenderer->foliageRenderer->update(
                sceneClock, windDirection, windStrength);
            // The far billboards use the same bulk wind so the hand-off
            // between cards and impostors does not change the sway direction.
            if (sceneRenderer->treeImpostorRenderer) {
                sceneRenderer->treeImpostorRenderer->setWindTime(sceneClock);
                sceneRenderer->treeImpostorRenderer->setWind(
                    glm::vec2(windDirection.x, windDirection.z),
                    std::min(1.0f, windStrength));
            }
        }
        if (sceneRenderer && sceneRenderer->skyRenderer) {
            sceneRenderer->skyRenderer->setCloudTime(sceneClock);
            if (cloudDriftOverride_) {
                cloudWindDrift_ = cloudDriftValue_;
                sceneRenderer->skyRenderer->setCloudWindDrift(cloudWindDrift_);
            }
            // Cloud and ground-dust drift: integrate the shared wind field's
            // ambient fBm velocity at reference points so both patterns travel
            // with the SAME wind the src/world/vegetation/water/fire/trails sample. The
            // GPU samples the field per pixel; the bulk offset is a path
            // integral, so the host accumulates it with a CPU mirror of the
            // field (src/core/math/WindFieldCpu.hpp). Cloud reference = the camera's XZ
            // at a mid-cloud altitude; dust reference = the camera's XZ inside
            // the live ground layer, scaled by dust.windResponse. The
            // accumulated offsets keep the drift continuous as the camera moves.
            sceneRenderer->skyRenderer->setDustWindDrift(dustWindDrift_);
            if (sceneRenderer->vegetationRenderer && cloudTimeFreeze_ < 0.0f &&
                sceneRenderer->vegetationRenderer->getWindSettings().enabled) {
                const auto& ws = sceneRenderer->vegetationRenderer->getWindSettings();
                WindFieldCpu::FbmParams fbm;
                fbm.frequency = ws.fbmFrequency;
                fbm.lacunarity = ws.fbmLacunarity;
                fbm.gain = ws.fbmGain;
                fbm.amplitude = ws.fbmAmplitude;
                fbm.vertical = ws.fbmVertical;
                fbm.seed = ws.fbmSeed;
                fbm.speed = ws.speed;
                fbm.octaves = ws.fbmOctaves;
                const float dt = std::max(simDelta, 0.0f);
                if (!cloudDriftOverride_) {
                    const glm::vec3 refPoint(camera.getPosition().x, 3000.0f,
                                             camera.getPosition().z);
                    const glm::vec3 windVec =
                        WindFieldCpu::windAmbient(refPoint, mainTime, fbm);
                    cloudWindDrift_ += glm::vec2(windVec.x, windVec.z) * dt;
                    sceneRenderer->skyRenderer->setCloudWindDrift(cloudWindDrift_);
                }
                if (activeWeather_) {
                    const weather::DustSettings& dust =
                        activeWeather_->dustSettings();
                    const float response =
                        std::clamp(dust.windResponse, 0.0f, 4.0f);
                    if (response > 0.0f) {
                        const float layerHeight = std::max(dust.height, 0.1f);
                        const glm::vec3 dustRef(
                            camera.getPosition().x,
                            dust.baseHeight + layerHeight * 0.35f,
                            camera.getPosition().z);
                        const glm::vec3 dustWind =
                            WindFieldCpu::windAmbient(dustRef, mainTime, fbm);
                        dustWindDrift_ += glm::vec2(dustWind.x, dustWind.z) *
                                          (response * dt);
                        sceneRenderer->skyRenderer->setDustWindDrift(
                            dustWindDrift_);
                    }
                }
            }
            sceneRenderer->skyRenderer->setCloudsEnabled(settings.cloudsEnabled);
            // Ray-cast quality also drives the sky cloud raymarch (one cloud
            // ray per NxN screen-pixel block).
            sceneRenderer->skyRenderer->setRaycastPixelSize(settings.raycastPixelSize);
            updateMoonRuntime();
            sceneRenderer->skyRenderer->update(this);
        }

        // ── Brush undo (Ctrl+Z, Shift+Ctrl+Z for the <1 s group) ────────────
        pollBrushUndo();

        // ── Brush apply mode (Click vs Drag) ────────────────────────────────
        // In Drag mode, SPACE (keyboard) or B (Wiimote) applies continuously
        // every frame while held, enabling drag-apply across the terrain.
        // In Click mode, the edge-triggered event from the publisher handles
        // the single press — the continuous check below is skipped.
        {
            const ControllerParameters& cp = *controllerManager.getParameters();
            bool applyHeld = false;

            // Keyboard: SPACE held on BRUSH page in Drag mode
            bool spaceHeld = glfwGetKey(getWindow(), GLFW_KEY_SPACE) == GLFW_PRESS;
            if (spaceHeld
                && controllerManager.keyboardContext.activeCategory() == PageCategory::BRUSH
                && cp.keyboardBrushMode == BrushApplyMode::Drag)
            {
                applyHeld = true;
            }

            // Wiimote: B button held on BRUSH page in Drag mode
            // WIIMOTE_BUTTON_B = 0x0004 (defined in wiiuse.h)
            if (!applyHeld) {
                static constexpr uint16_t kWiimoteButtonB = 0x0004;
                WiimoteState wmState = nunchukPublisher.getState();
                bool bHeld = (wmState.buttons & kWiimoteButtonB) != 0;
                if (bHeld
                    && controllerManager.wiimoteContext.activeCategory() == PageCategory::BRUSH
                    && cp.wiimoteBrushMode == BrushApplyMode::Drag)
                {
                    applyHeld = true;
                }
            }

            if (applyHeld) {
                brushApplyToScenePending = true;
            }
        }

        // Camera-distance hand-off between the real tree octree and its baked
        // billboard instances. Runs late so it sees this frame's camera.
        updateTreeRealLayer();
        // Leaf-card rebuild when the Foliage editor or a content rebuild
        // changed the builder inputs. No-op in the steady state.
        refreshTreeFoliageAssets();
        // SDF-repetition vegetation scene sync (grass patches from biome
        // samples + leaf clusters from tree layers/authored canopies).
        syncSdfVegetationScene();

        // Surface-map preprocessing pump + GPU buffer publication (descriptor
        // refresh only when a buffer capacity changes; steady state is a
        // no-op). Runs before preRenderPass packs the scene UBO.
        if (surfaceMappingManager_) {
            uint32_t mappingModes = 0u;
            for (const MaterialProperties& m : materials) {
                if (m.surfaceMappingMode != SurfaceMappingMode::Triplanar)
                    mappingModes |=
                        surfaceMappingModeBit(m.surfaceMappingMode);
            }
            surfaceMappingManager_->setRequestedModes(mappingModes);
            surfaceMappingManager_->update(this, camera.getPosition());
            if (surfaceMappingManager_->buffersDirty() && sceneRenderer) {
                sceneRenderer->setSurfaceMappingBuffers(
                    surfaceMappingManager_->dataBuffer(),
                    surfaceMappingManager_->dataBufferSize(),
                    surfaceMappingManager_->gridBuffer(),
                    surfaceMappingManager_->gridBufferSize(),
                    surfaceMappingManager_->statsBuffer(),
                    surfaceMappingManager_->statsBufferSize());
                sceneRenderer->updateTextureDescriptorSet(this, &textureArrayManager);
                surfaceMappingManager_->clearBuffersDirty();
            }
        }

        profiler_.times().cpuUpdate = std::chrono::duration<float, std::milli>(
            std::chrono::high_resolution_clock::now() - cpuUpdateT0).count();
    }

    // Begin a ONE_TIME_SUBMIT primary command buffer for an async pass.
    // `name` completes the error context after "vkBeginCommandBuffer failed
    // for"; `tag` selects the log prefix. On failure the buffer is freed and
    // VK_NULL_HANDLE is returned so the caller can decide how to bail out.
    VkCommandBuffer beginAsyncTask(const char* name, const char* tag = "[Async]") {
        VkCommandBuffer cmd = allocatePrimaryCommandBuffer();
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (vkBeginCommandBuffer(cmd, &beginInfo) != VK_SUCCESS) {
            std::cerr << tag << " vkBeginCommandBuffer failed for " << name << std::endl;
            freeCommandBuffer(cmd);
            return VK_NULL_HANDLE;
        }
        return cmd;
    }

    void preRenderPass(VkCommandBuffer &commandBuffer) override {

        // M12 (perf report 22): same idle path for a vegetation render-scale
        // change (the veg pass is written on the vegetation queue, so a
        // graphics-scoped wait would not cover it; this is a major rebuild).
        if (sceneRenderer && sceneRenderer->vegetationRenderScale() != settings.vegetationRenderScale) {
            vkDeviceWaitIdle(getDevice());
            sceneRenderer->setVegetationRenderScale(settings.vegetationRenderScale);
            sceneRenderer->recreateVegetationTargets(this, getWidth(), getHeight());
        }
        // Volumetric sunlight resolution scale: resize the scaled HDR targets
        // on change (idle-guarded; the volumetric pass runs on the solid queue,
        // so a graphics wait alone would not cover all in-flight work).
        if (sceneRenderer && sceneRenderer->volumetricSunlightRenderer) {
            const float wantedScale = std::clamp(
                settings.volumetricSunlight.resolutionScale, 0.25f, 1.0f);
            if (std::fabs(sceneRenderer->volumetricSunlightRenderer->resolutionScale() -
                          wantedScale) > 1.0e-4f) {
                vkDeviceWaitIdle(getDevice());
                sceneRenderer->recreateVolumetricTargets(this, wantedScale);
            }
        }
        // C1 (perf report 23): a texture-array resolution change rebuilds the
        // five material arrays (device idle, full re-upload, mixer refresh).
        // Layer indices are resolution-independent, so every consumer binding
        // (materials, mixer targets, pickers) stays valid; this runs once, on
        // the frame the setting changes.
        {
            const uint32_t wantSize = static_cast<uint32_t>(std::clamp(settings.textureArraySize, 256, 4096));
            if (textureArrayManager.layerAmount != 0 && textureArrayManager.width != wantSize) {
                recreateTextureArrays(wantSize);
            }
        }

        uint32_t frameIdx = getCurrentFrame();

        // Per-frame cull buffers: each IndirectRenderer needs its own per-frame
        // compact/visibleCount buffer to avoid cross-frame overwrite races.
        // Must be set BEFORE prepareCull below so culls use
        // the same per-frame compact/visibleCount slots (setCullFrame in
        // draw() would make every draw read a stale, never-culled slot).
        sceneRenderer->solidRenderer->getIndirectRenderer().setCullFrame(frameIdx);
        if (sceneRenderer->debugSDFRenderer) {
            sceneRenderer->debugSDFRenderer->setCullFrame(frameIdx);
            // The solid IndirectRenderer performs the SDF cube cull + compaction in
            // its OWN IndirectRenderer.comp dispatch (folded into the terrain cull), so point
            // the SDF debug renderer at it to draw from its SDF output buffers.
            sceneRenderer->debugSDFRenderer->setIndirectRenderer(&sceneRenderer->solidRenderer->getIndirectRenderer());
        }
        if (sceneRenderer->boundingBoxRenderer) {
            sceneRenderer->boundingBoxRenderer->setCullFrame(frameIdx);
            // Bounding-box frustum cull is folded into the solid IndirectRenderer's
            // IndirectRenderer.comp dispatch, so draw from its bbox output buffers.
            sceneRenderer->boundingBoxRenderer->setIndirectRenderer(&sceneRenderer->solidRenderer->getIndirectRenderer());
        }

        // Profiling: consume the completed frame's timestamps, then reset the
        // slots owned by this (main) command buffer.
        profiler_.setEnabled(profilingEnabled);
        profiler_.readback(this, frameIdx);
        // VULKAN_BENCH_REPORT=1: steady-state average for the benchmark table.
        // Accumulated here (not in the Profiling/Stats widgets) so headless
        // captures with VULKAN_HIDE_UI report identically. Only counted once the scene content
        // is ready AND the first raymarch revision is published: counting the
        // empty/loading frames reported a 2.9 ms GPU average against a 48.3 ms
        // steady frame (the 867-frame / 32-ready-frame case).
        //
        // T9: the window is tied to the update-side ready counter instead of
        // re-evaluating readiness, so there is exactly one sample per ready
        // frame. The raymarch-publish frame is ready *here* (update() already
        // published the table) but never incremented benchReadyFrames_, so the
        // old gate counted it too and every report said frames=N+1. The
        // no-EXIT_AFTER interactive report (ready counter never advances)
        // keeps the always-open window.
        const bool benchSceneReady =
            sceneContentReady() && !sceneContentLoading() &&
            (useRemote || !sceneRenderer || !sceneRenderer->octreeRaymarchRenderer ||
             (raymarchTable_.version != 0 && !raymarchBuildFuture_.valid() &&
              !sceneRenderer->octreeRaymarchRenderer->proceduralPipelinesPending())) &&
            (!surfaceMappingManager_ || surfaceMappingManager_->readyForCapture());
        const bool benchWindowOpen =
            benchExitAfterFrames_ == 0 ||
            benchReadyFrames_ > benchSampledReadyFrames_;
        if ((benchReport_ || m7TileLocalBench_) && profilingEnabled &&
            benchSceneReady && benchWindowOpen) {
            const app::GpuProfiler::Times& t = profiler_.times();
            benchSumGpu_ += t.gpuTotal();
            benchSumPost_ += t.postProcess;
            benchSumSky_ += t.sky;
            benchSumCpuUpdate_ += t.cpuUpdate;
            benchSumCpuRecord_ += t.cpuRecord;
            benchSumCull_ += t.cull;
            benchSumBrush_ += t.brush;
            benchSumVideo_ += t.video;
            benchSumCards_ += t.cards;
            benchSumImpostors_ += t.impostors;
            benchSumTraversal_ += t.octreeTraversal;
            benchSumSolid_ += t.solidDraw;
            benchSumVeg_ += t.vegetation;
            benchSumCpuRecordCull_ += t.cpuRecordCull;
            benchSumCpuRecordUbo_ += t.cpuRecordUbo;
            benchSumCpuRecordDesc_ += t.cpuRecordDesc;
            benchSumCpuRecordBarrier_ += t.cpuRecordBarrier;
            benchSumShadeSolid_ += t.octreeSolidShade;
            benchSumShadeWater_ += t.octreeWaterShade;
            benchSumWaterGround_ += t.surfaceWaterGround;
            benchSumWaterRain_ += t.surfaceWaterRain;
            benchSumWaterAccum_ += t.surfaceWaterAccumulate;
            benchSumWaterRedist_ += t.surfaceWaterRedistribute;
            // T9 tail samples: same population as the means above.
            benchGpuSamples_.push_back(static_cast<double>(t.gpuTotal()));
            benchCpuUpdateSamples_.push_back(static_cast<double>(t.cpuUpdate));
            benchCpuRecordSamples_.push_back(static_cast<double>(t.cpuRecord));
            if (m7TileLocalBench_) {
                m7TraversalSamples_.push_back(
                    static_cast<double>(t.octreeTraversal));
                m7GpuSamples_.push_back(static_cast<double>(t.gpuTotal()));
                m7SolidShadeSamples_.push_back(
                    static_cast<double>(t.octreeSolidShade));
                m7WaterShadeSamples_.push_back(
                    static_cast<double>(t.octreeWaterShade));
            }
            benchFrames_ += 1;
            benchSampledReadyFrames_ = benchReadyFrames_;
            if (taskHFrameTrace_) {
                std::cout << "[Task H Frame] frame=" << frameIdx
                          << " gpu=" << t.gpuTotal()
                          << " traversal=" << t.octreeTraversal
                          << " solid_shade=" << t.octreeSolidShade
                          << " water_shade=" << t.octreeWaterShade
                          << " water=" << t.water
                          << " post=" << t.postProcess
                          << " sky=" << t.sky
                          << " cpu_update=" << t.cpuUpdate
                          << " cpu_record=" << t.cpuRecord << std::endl;
            }
        }
        // Task G steady-state production GPU benchmark after the requested
        // progressive stage has been published (or on the default full-table
        // path). Warmup rebinds all frame slots to the target revision before
        // sampling; every value below comes from production GpuProfiler
        // timestamps recorded in the real frame command buffers.
        if (progressiveGpuBenchRequested_ && profiler_.enabled() &&
            benchSceneReady && !progressiveGpuBenchCompleted_) {
            const bool progressiveMode =
                sceneRenderer && sceneRenderer->octreeRaymarchRenderer &&
                sceneRenderer->octreeRaymarchRenderer
                    ->progressiveGpuStreamingEnabled();
            if (!progressiveMode) progressiveGpuBenchStageReady_ = true;
            if (progressiveGpuBenchStageReady_) {
                if (progressiveGpuBenchWarmupSeen_ <
                    progressiveGpuBenchWarmupFrames_) {
                    ++progressiveGpuBenchWarmupSeen_;
                } else {
                    const app::GpuProfiler::Times& t = profiler_.times();
                    progressiveGpuBenchSumGpu_ += t.gpuTotal();
                    progressiveGpuBenchSumTraversal_ += t.octreeTraversal;
                    progressiveGpuBenchSumSolidShade_ += t.octreeSolidShade;
                    progressiveGpuBenchSumWaterShade_ += t.octreeWaterShade;
                    progressiveGpuBenchSumPost_ += t.postProcess;
                    progressiveGpuBenchSumSky_ += t.sky;
                    progressiveGpuBenchSumSolid_ += t.solidDraw;
                    progressiveGpuBenchSumWater_ += t.water;
                    progressiveGpuBenchSumCpuUpdate_ += t.cpuUpdate;
                    progressiveGpuBenchSumCpuRecord_ += t.cpuRecord;
                    progressiveGpuBenchGpuSamples_.push_back(
                        static_cast<double>(t.gpuTotal()));
                    progressiveGpuBenchTraversalSamples_.push_back(
                        static_cast<double>(t.octreeTraversal));
                    progressiveGpuBenchSolidShadeSamples_.push_back(
                        static_cast<double>(t.octreeSolidShade));
                    progressiveGpuBenchWaterShadeSamples_.push_back(
                        static_cast<double>(t.octreeWaterShade));
                    ++progressiveGpuBenchFramesSeen_;
                    if (progressiveGpuBenchFramesSeen_ >=
                        progressiveGpuBenchTargetFrames_) {
                        const double n =
                            static_cast<double>(progressiveGpuBenchFramesSeen_);
                        const std::string stageName = progressiveMode
                            ? progressiveGpuTestTargetName_
                            : std::string("full");
                        std::cout
                            << "[Task G Bench] stage=" << stageName
                            << " frames=" << progressiveGpuBenchFramesSeen_
                            << " warmup=" << progressiveGpuBenchWarmupSeen_
                            << " gpu_mean=" << progressiveGpuBenchSumGpu_ / n
                            << " gpu_median="
                            << percentile(progressiveGpuBenchGpuSamples_, 50.0)
                            << " gpu_p95="
                            << percentile(progressiveGpuBenchGpuSamples_, 95.0)
                            << " traversal_mean="
                            << progressiveGpuBenchSumTraversal_ / n
                            << " traversal_median="
                            << percentile(progressiveGpuBenchTraversalSamples_, 50.0)
                            << " traversal_p95="
                            << percentile(progressiveGpuBenchTraversalSamples_, 95.0)
                            << " solid_shade_mean="
                            << progressiveGpuBenchSumSolidShade_ / n
                            << " solid_shade_median="
                            << percentile(progressiveGpuBenchSolidShadeSamples_, 50.0)
                            << " solid_shade_p95="
                            << percentile(progressiveGpuBenchSolidShadeSamples_, 95.0)
                            << " water_shade_mean="
                            << progressiveGpuBenchSumWaterShade_ / n
                            << " water_shade_median="
                            << percentile(progressiveGpuBenchWaterShadeSamples_, 50.0)
                            << " water_shade_p95="
                            << percentile(progressiveGpuBenchWaterShadeSamples_, 95.0)
                            << " gpu_max="
                            << percentile(progressiveGpuBenchGpuSamples_, 100.0)
                            << " traversal_max="
                            << percentile(progressiveGpuBenchTraversalSamples_, 100.0)
                            << " solid_shade_max="
                            << percentile(progressiveGpuBenchSolidShadeSamples_, 100.0)
                            << " water_shade_max="
                            << percentile(progressiveGpuBenchWaterShadeSamples_, 100.0)
                            << " post_mean=" << progressiveGpuBenchSumPost_ / n
                            << " sky_mean=" << progressiveGpuBenchSumSky_ / n
                            << " solid_mean=" << progressiveGpuBenchSumSolid_ / n
                            << " water_mean=" << progressiveGpuBenchSumWater_ / n
                            << " cpu_update_mean="
                            << progressiveGpuBenchSumCpuUpdate_ / n
                            << " cpu_record_mean="
                            << progressiveGpuBenchSumCpuRecord_ / n
                            << std::endl;
                        progressiveGpuBenchCompleted_ = true;
                        requestClose();
                    }
                }
            }
        }
        if (sceneRenderer && sceneRenderer->sdfRenderer) {
            sceneRenderer->sdfRenderer->readProfile(frameIdx);
        }
        profiler_.resetSlot(commandBuffer, frameIdx, 16, 4);

        auto cpuRecordT0 = std::chrono::high_resolution_clock::now();

        // T6: cpu_record sub-timers. They partition the main-thread record
        // path into cull / UBO build / descriptor update / barrier recording;
        // the async pass bodies are recorded by worker threads, so their join
        // wall time lands in the barrier bucket (the bodies are what record
        // this frame's image-layout transitions and pipeline barriers).
        using CpuRecordClock = std::chrono::high_resolution_clock;
        auto cpuRecordMsSince = [](CpuRecordClock::time_point start) {
            return std::chrono::duration<float, std::milli>(
                CpuRecordClock::now() - start).count();
        };

        // Rebuild projection matrix FIRST so viewProj below reflects current near/far settings
        {
            float aspectRatio = static_cast<float>(getWidth()) / static_cast<float>(getHeight());
            const float requestedFov = animationFovOverride_ > 0.0f
                ? animationFovOverride_
                : (agent_ ? agent_->fovDegrees() : 60.0f);
            const float fovDegrees = std::clamp(requestedFov, 5.0f, 170.0f);
            glm::mat4 proj = glm::perspective(glm::radians(fovDegrees), aspectRatio, settings.nearPlane, settings.farPlane);
            proj[1][1] *= -1; // Vulkan Y-flip
            camera.setProjection(proj);
        }

        // Procedural Texture Lab: apply the studio rig/environment right
        // before packing the scene UBO (after any weather update), and keep
        // the true SDF displacement path enabled for the lab scene.
        if (labSceneActive_) {
            settings.displacementEnabled = true;
            applyLabStudioEnvironment(false);
        }

        // Build per-frame UBO (viewProj now includes the updated projection)
        glm::mat4 viewProj = camera.getViewProjectionMatrix();
        uboStatic.viewProjection = viewProj;
        uboStatic.invViewProjection = glm::inverse(viewProj);
        // Debug-only foliage overdraw camera dump (legacy diagnostic format;
        // the foliage draw consumes the same viewProj this frame).
        if (const char* dumpPath = std::getenv("VULKAN_DUMP_FOLIAGE")) {
            const std::string file = std::string(dumpPath) + ".vp";
            if (FILE* f = std::fopen(file.c_str(), "wb")) {
                std::fwrite(glm::value_ptr(viewProj), sizeof(float), 16, f);
                std::fclose(f);
            }
        }
        uboStatic.viewPosition = camera.getPosition();
        // Optional moving-sun validation path (headless VULKAN_SUN_DRIFT).
        if (sunDriftActive_) {
            if (lighting::DirectionalLight* primary = activeDirectionalLight()) {
                if (!sunDriftCaptured_) {
                    primary->getSpherical(sunDriftBaseAzimuth_,
                                          sunDriftBaseElevation_);
                    sunDriftCaptured_ = true;
                }
                sunDriftClock_ += std::clamp(lastFrameDelta, 0.0f, 0.1f);
                primary->setFromSpherical(
                    sunDriftBaseAzimuth_ + sunDriftRate_ * sunDriftClock_,
                    sunDriftBaseElevation_);
            }
        }
        // Scene-owned lighting: only the active scene's collection is packed.
        // The first enabled directional also fills the legacy single-sun
        // fields used by the sky, raster, water and GI paths.
        if (lighting::LightCollection* lights = activeLightCollection()) {
            const TreeLightEmitter treeEmitter = activeTreeLightEmitter();
            float spotNightFactor = 1.0f;
            if (const lighting::DirectionalLight* sun = lights->firstEnabledDirectional()) {
                // Day sun direction.y is negative (above horizon); night sun is
                // below the horizon (positive y). Keep authored stadium
                // floodlight banks off in daylight and fade them in at dusk.
                spotNightFactor = glm::smoothstep(-0.04f, 0.18f,
                                                  sun->getDirection().y);
            }
            fillLightingUniform(
                uboStatic, *lights,
                treeEmitter.enabled ? treeEmitter.position : glm::vec3(0.0f),
                treeEmitter.enabled
                    ? treeEmitter.color * treeEmitter.intensity
                    : glm::vec3(0.0f),
                treeEmitter.enabled ? treeEmitter.range : 0.0f,
                spotNightFactor);
        } else {
            uboStatic.lightDirection = glm::vec3(0.0f, 1.0f, 0.0f);
            uboStatic.lightElevation = 1.0f;
            uboStatic.lightColor = glm::vec3(0.0f);
            uboStatic.lightCounts = glm::uvec4(0u);
        }
        // Derived scene-owned Moonlight directional entry (appended; existing
        // directional light slots/offsets and LightCollection limits unchanged).
        uboStatic.moonLight = DirectionalLightUniform{};
        if (moonRuntime_.moonlightEnabled) {
            // moonRuntime_.lightDirection is Moon -> scene (the existing
            // directional convention: shaders negate it to get L toward light).
            glm::vec3 dir = moonRuntime_.lightDirection;
            const float len = glm::length(dir);
            if (len > 1.0e-8f) dir /= len;
            else dir = glm::vec3(0.0f, 1.0f, 0.0f);
            uboStatic.moonLight.directionEnabled = glm::vec4(dir, 1.0f);
            uboStatic.moonLight.colorShadow = glm::vec4(
                moonRuntime_.moonlightColor,
                moonRuntime_.castShadows ? 1.0f : 0.0f);
            uboStatic.moonLight.params = glm::vec4(
                moonRuntime_.moonlightIntensity,
                moonRuntime_.shadowSoftness, 0.0f, 0.0f);
        }
        // Seasonal foliage target shared by grass, solid foliage materials and
        // tree impostors (src/world/weather/Foliage.glsl).
        uboStatic.foliageTint = activeWeather_
            ? activeWeather_->foliageTint() : glm::vec3(0.25f, 0.48f, 0.14f);
        uboStatic.foliageTintStrength = activeWeather_
            ? activeWeather_->foliageTintStrength() : 0.0f;
        // Canonical scene UBO fields (see src/render/gpu/ubo/UniformObject.hpp)
        uboStatic.debugMode = settings.debugMode;
        uboStatic.roughnessEnabled = settings.roughnessEnabled ? 1u : 0u;
        uboStatic.ambientOcclusionEnabled = settings.aoEnabled ? 1u : 0u;
        uboStatic.triplanarThreshold = settings.triplanarThreshold;
        uboStatic.triplanarExponent = settings.triplanarExponent;
        if (surfaceMappingManager_) {
            surfaceMappingManager_->applyToUniformObject(uboStatic);
        } else {
            uboStatic.mappingFlags = glm::uvec4(0u);
            uboStatic.mappingSeedGridMin = glm::vec4(0.0f);
            uboStatic.mappingSeedGridDim = glm::uvec4(0u);
            uboStatic.mappingSeedMeta = glm::uvec4(0u);
            uboStatic.mappingChartGridMin = glm::vec4(0.0f);
            uboStatic.mappingChartGridDim = glm::uvec4(0u);
            uboStatic.mappingChartMeta = glm::uvec4(0u);
            uboStatic.mappingParams = glm::vec4(0.0f);
        }
        uboStatic.tessNearDist = settings.tessMinDistance;
        uboStatic.tessFarDist = settings.tessMaxDistance;
        uboStatic.tessellationFactor = settings.tessellationFactor;
        uboStatic.tessellationEnabled = settings.tessellationEnabled ? 1u : 0u;
        // Screen-space octree raymarch hit tolerance (0 = off, see Settings).
        uboStatic.raymarchScreenEps = settings.octreeRaymarchScreenEps;
        // Distance-adaptive octree raymarch LOD (Raymarch widget): the
        // screen-space cell target and the primary step-budget ramp.
        uboStatic.raymarchLodPixels = settings.octreeRaymarchLodPixels;
        uboStatic.raymarchLodFullDist = settings.octreeRaymarchLodFullDist;
        uboStatic.raymarchLodFarDist = settings.octreeRaymarchLodFarDist;
        // Unified ray transport runtime controls (also pushed to the octree
        // renderer below; the post composite reads the scene UBO copy).
        const uint32_t rayTransportFlags = static_cast<uint32_t>(
            std::clamp(settings.rayTransportMode, 0, 15));
        const uint32_t rayTransportMediumSteps = static_cast<uint32_t>(
            std::clamp(settings.rayTransportMediumSteps, 2, 16));
        const float rayTransportEps = std::clamp(
            settings.rayTransportContributionEpsilon, 0.0f, 0.05f);
        uboStatic.rayTransport = glm::uvec4(rayTransportFlags,
                                            rayTransportMediumSteps, 0u, 0u);
        uboStatic.rayTransportParams = glm::vec4(rayTransportEps, 0.0f, 0.0f, 0.0f);
        if (sceneRenderer && sceneRenderer->octreeRaymarchRenderer) {
            sceneRenderer->octreeRaymarchRenderer->setRayTransport(
                rayTransportFlags, rayTransportMediumSteps, rayTransportEps);
        }
        // The new path is only globally active when at least one uploaded
        // material actually configures it. This keeps the default renderer
        // (no material displacement) bit-identical to the old path: the root
        // rejection box stays the stored surface AABB and no extra AO /
        // shadow-caster work is scheduled.
        // Sync the active raw scene brush indices from the published raymarch
        // table before the SDF gates and shader-variant selection below. Only
        // brushes referenced by the active scene/material mix count; loaded-only
        // scenes pass only non-procedural raw brushes and never activate
        // procedural SDF or its shader variant.
        if (proceduralMaterials_) {
            (void)drainTreeMaterialActivation();
            proceduralMaterials_->setActiveLabComposition(
                (labSceneActive_ || activeSceneIsBiomeText()) && labGpu_ &&
                    labGpu_->ready() && labGpu_->activeEntryCount() > 0,
                labGpu_ ? labGpu_->maxReliefMeters() : 0.0f);
            if (treeMaterialActivationReady()) {
                proceduralMaterials_->setActiveSceneBrushes(
                    raymarchTable_.activeBrushIndices);
            } else {
                proceduralMaterials_->setActiveSceneBrushes({});
            }
        }
        const bool surfaceLabActive =
            sceneManager_ && sceneManager_->activeType() &&
            sceneManager_->activeType()->id == scene::kSurfaceEffectsLabType;
        if (surfaceLabActive && !surfaceEffectsLabConfigured_)
            prepareSurfaceEffectsLabScene();
        if (!surfaceLabActive) surfaceEffectsLabConfigured_ = false;
        const bool activeProceduralMaterial =
            proceduralMaterials_ &&
            proceduralMaterials_->hasActiveProceduralMaterials();
        const bool activeProceduralSdf =
            settings.displacementEnabled && proceduralMaterials_ &&
            proceduralMaterials_->hasActiveSdfMaterials();
        bool anyMaterialDisplacement = false;
        float maxMaterialDisplacementBound = 0.0f;
        // Only materials actually referenced by the published raymarch table
        // may activate the global displacement path or enlarge its conservative
        // bound. The material table also contains app-global catalogue/test
        // slots (for example the secondary-SDF pattern materials); counting
        // those unused slots turned the displacement master on for scenes such
        // as Open World and activated legacy 8--32 m tessellation displacement
        // on terrain materials, producing raymarch holes.
        std::vector<std::uint8_t> activeMaterialMask(materials.size(), 0u);
        for (int32_t rawBrush : raymarchTable_.activeBrushIndices) {
            if (!isValidBrush(rawBrush)) continue;
            const int base = brushBaseIndex(rawBrush);
            if (base >= 0 && static_cast<size_t>(base) < activeMaterialMask.size())
                activeMaterialMask[static_cast<size_t>(base)] = 1u;
        }
        for (size_t materialLoopIndex = 0;
             materialLoopIndex < materials.size(); ++materialLoopIndex) {
            if (!activeMaterialMask[materialLoopIndex]) continue;
            const MaterialProperties& m = materials[materialLoopIndex];
            const float surfaceGeoBound =
                surfaceEffectStore.stack(materialLoopIndex).effectiveGeometryBound();
            const bool pattern = m.displacementPattern > 0;
            const float amplitude = pattern ? m.displacementPatternDisplacement
                                            : m.displacementAmplitude;
            // Primitive CSG is sized by radius/height, so it is configured even
            // when the Displace-mode amplitude is zero.
            const bool primitive = secondary_sdf::isPrimitive(m.displacementPattern);
            const bool primitiveConfigured =
                primitive && (m.displacementPatternRadius > 0.0f ||
                              m.displacementPatternHeight > 0.0f);
            const bool targetPrimitiveConfigured =
                secondary_sdf::isPrimitive(m.displacementPatternTarget) &&
                (m.displacementPatternTargetRadius > 0.0f ||
                 m.displacementPatternTargetHeight > 0.0f);
            if (m.displacementStrength > 0.0f &&
                (amplitude != 0.0f || primitiveConfigured ||
                 targetPrimitiveConfigured)) {
                anyMaterialDisplacement = true;
                float bound;
                if (pattern) {
                    bound = std::abs(amplitude) * m.displacementStrength *
                            std::clamp(m.displacementSegmentIntensity, 0.0f, 1.0f);
                    if (m.displacementPatternOperation !=
                        SecondarySdfOperation::Displace) {
                        // CSG secondary shapes extend beyond the surface
                        // offset; keep the root rejection box conservative.
                        bound = std::max(bound * 2.0f,
                                         m.displacementPatternRepeat * 0.5f);
                        if (primitive) {
                            bound = std::max(
                                bound,
                                std::max(m.displacementPatternRadius,
                                         m.displacementPatternHeight * 0.5f));
                        }
                        if (secondary_sdf::isPrimitive(m.displacementPatternTarget)) {
                            bound = std::max(
                                bound,
                                std::max(m.displacementPatternTargetRadius,
                                         m.displacementPatternTargetHeight * 0.5f));
                        } else if (secondary_sdf::isSolid(m.displacementPatternTarget)) {
                            bound = std::max(
                                bound,
                                std::min(m.displacementPatternTargetRadius,
                                         m.displacementPatternRepeat * 0.49f));
                        }
                    }
                } else {
                    float nmax = std::max(std::abs(-0.5f + m.displacementOffset),
                                          std::abs(0.5f + m.displacementOffset));
                    float configured = m.displacementBounds > 0.0f
                        ? m.displacementBounds
                        : std::abs(amplitude) * m.displacementStrength;
                    bound = std::min(configured,
                                     std::abs(amplitude) * m.displacementStrength * nmax);
                }
                maxMaterialDisplacementBound = std::max(
                    maxMaterialDisplacementBound, bound + surfaceGeoBound);
            } else if (settings.displacementEnabled &&
                       settings.tessellationEnabled && m.mappingMode) {
                // Legacy texture displacement stays on the legacy tessellation
                // gate only (it never sets the new displacement master; the
                // shader legacy branch is gated by the same shared flag), so
                // scenes with only legacy mapping materials keep their flat
                // octree trace instead of suddenly displacing by 32 m.
                maxMaterialDisplacementBound = std::max(
                    maxMaterialDisplacementBound,
                    0.5f * std::abs(m.tessHeightScale) + surfaceGeoBound);
            } else if (surfaceGeoBound > 0.0f) {
                anyMaterialDisplacement = true;
                maxMaterialDisplacementBound = std::max(
                    maxMaterialDisplacementBound, surfaceGeoBound);
            }
        }
        // Procedural 3D SDF materials are displaced fields too: their live
        // profile table (binding 45) drives both shading and ray-marched
        // geometry. Include their conservative bound in the global rejection
        // box / bias budget whenever the displacement master switch is on and
        // an active procedural brush actually configures a live SDF profile.
        if (activeProceduralSdf) {
            anyMaterialDisplacement = true;
            maxMaterialDisplacementBound = std::max(
                maxMaterialDisplacementBound,
                proceduralMaterials_->maxSdfReliefMeters());
        }
        const bool anySurfaceEffectGeometry =
            surfaceEffectStore.hasGeometry();
        materialManager.syncSurfaceEffects(surfaceEffectStore, this);
        if (materialManager.surfaceEffectBuffersDirty() && sceneRenderer) {
            sceneRenderer->updateTextureDescriptorSet(this, &textureArrayManager);
            for (auto& state : sceneViewStates_) {
                if (state && state->renderer)
                    state->renderer->refreshSceneBindings(this);
            }
            sceneViewSurfaceEffectGeneration_ = materialManager.surfaceEffectGeneration();
            materialManager.clearSurfaceEffectBuffersDirty();
        }
        uboStatic.displacementEnabled =
            (settings.displacementEnabled && anyMaterialDisplacement) ? 1u : 0u;
        uboStatic.displacementAOEnabled =
            (settings.displacementAOEnabled && anyMaterialDisplacement) ? 1u : 0u;
        uboStatic.displacementMaxBound = maxMaterialDisplacementBound;
        {
            const SceneDocument* activeDocument = nullptr;
            if (sceneManager_ && sceneManager_->tabCount() > 0) {
                const auto& doc = sceneManager_->activeTab().document();
                activeDocument = doc.get();
            }
            if (activeDocument != stadiumWeatherDocument_) {
                stadiumWeatherDocument_ = activeDocument;
                stadiumWeatherControls_ = StadiumWeatherControls::defaults();
                if (activeDocument) {
                    if (const geojson::Value* block = documentJsonMember(
                            activeDocument->sceneConfiguration,
                            "proceduralWeathering");
                        block && block->isObject()) {
                        stadiumWeatherControls_.load(*block);
                    }
                }
            }
            const glm::uvec3 weatherPacked =
                stadiumWeatherControls_.packedYZW();
            uboStatic.surfaceRuntime = glm::uvec4(
                anySurfaceEffectGeometry ? 1u : 0u,
                weatherPacked.x, weatherPacked.y, weatherPacked.z);
        }
        // CPU primary-only root visibility inputs (evaluated inside the
        // renderer against the exact per-slot revision it binds). Snow bounds
        // mirror the shader's snowActive()/snowHeightBound() definition.
        if (sceneRenderer && sceneRenderer->octreeRaymarchRenderer) {
            bool snowActive = false;
            float snowBound = 0.0f;
            if (activeWeather_) {
                const weather::SnowSettings& snow =
                    activeWeather_->snowSettings();
                snowActive = snow.enabled && snow.amount > 0.0f &&
                             snow.maxHeight > 0.0f;
                if (snowActive) {
                    snowBound = std::max(snow.amount, 0.0f) *
                                std::max(snow.maxHeight, 0.0f) * 1.35f;
                }
            }
            sceneRenderer->octreeRaymarchRenderer->setPrimaryView(
                viewProj, uboStatic.viewPosition,
                uboStatic.displacementEnabled != 0u,
                uboStatic.tessellationEnabled != 0u,
                uboStatic.displacementMaxBound, snowActive, snowBound);
        }
        // Select the octree shader variants from the same active procedural
        // state: trace/telemetry need the procedural geometry module only when
        // a procedural SDF CSG field is active (displacement master on + active
        // relief); shading needs the full procedural module whenever an active
        // procedural brush evaluates the live 3D material. Loaded-only frames
        // stay on the flat variant; the first procedural request queues the
        // procedural pipelines on the asynchronous pipeline compiler and the
        // renderer keeps the flat variant bound until they are published.
        // Virtual SDF debug views are displayed by the dedicated SVSO
        // passthrough pipeline over the hit record, so they never need the
        // heavy procedural solid/water shading modules.
        const bool virtualDebugView =
            isVirtualSdfDebugMode(settings.debugMode);
        // The SDF wall-destruction scene renders its procedural brush floor
        // through the generated procedural texture cache layers (BrushMap
        // MSB remap) on the flat octree variant. Its dynamic SDF module is
        // linked into the solid shader, and forcing the huge live procedural
        // variant there has a >3 minute cold compile and multi-second frames;
        // keep the flattened texture path for this scene instead.
        const bool wallSceneActive =
            wallDestructionRenderActive_ || realBrickSimulationActive_ ||
            (sceneManager_ && sceneManager_->activeType() &&
             (sceneManager_->activeType()->id == scene::kWallDestructionType ||
              sceneManager_->activeType()->id ==
                  scene::kRealBrickWallDestructionType));
        // Graph layers/masks and Graph-driven geometry evaluate through the
        // data-driven Graph runtime compiled into the fast flat path; they no
        // longer request the heavy full procedural shading variant.
        // Optional compatibility switch for drivers whose compiler cannot
        // build the very large live procedural shading module (e.g. RADV
        // Mesa 25.2 on Rembrandt): keep the procedural geometry trace and
        // procedural displacement active, but bind the flat shading module
        // (baked texture layers) instead of queueing that pipeline.
        const bool proceduralShadingDisabled =
            std::getenv("VULKAN_DISABLE_PROCEDURAL_SHADING") != nullptr;
        const bool stadiumSceneActive =
            sceneManager_ && sceneManager_->activeType() &&
            sceneManager_->activeType()->id == scene::kFootballStadiumType;
        const bool proceduralShadeNeeded =
            activeProceduralMaterial && !virtualDebugView && !wallSceneActive &&
            !proceduralShadingDisabled;
        if (sceneRenderer && sceneRenderer->octreeRaymarchRenderer) {
            sceneRenderer->octreeRaymarchRenderer->setStadiumCompactShader(
                stadiumSceneActive);
            sceneRenderer->octreeRaymarchRenderer->setProceduralShaderRequired(
                activeProceduralSdf && uboStatic.displacementEnabled != 0u &&
                    !wallSceneActive,
                proceduralShadeNeeded);
            // SVSO material/table revision: bump only when the packed profile
            // table or the lab composition/transform table actually changed.
            const uint64_t paramsRev = proceduralMaterials_
                ? proceduralMaterials_->sceneParamsRevision() : 0ull;
            const uint64_t labRev = labGpu_
                ? labGpu_->lastUploadedRevision() : 0ull;
            if (paramsRev != virtualLastParamsRevision_ ||
                labRev != virtualLastLabRevision_) {
                virtualLastParamsRevision_ = paramsRev;
                virtualLastLabRevision_ = labRev;
                ++virtualMaterialRevision_;
            }
            sceneRenderer->octreeRaymarchRenderer->setVirtualSdfConfig(
                settings.proceduralVirtualOctreeEnabled,
                settings.proceduralVirtualSharedCache,
                static_cast<uint32_t>(std::clamp(
                    settings.proceduralVirtualMaxDepth, 1, 6)),
                static_cast<uint32_t>(std::clamp(
                    settings.proceduralVirtualMaxNodes, 1, 1024)),
                std::clamp(settings.proceduralVirtualMinCellSize,
                           0.0f, 100000.0f),
                static_cast<uint32_t>(std::clamp(
                    settings.proceduralVirtualStrategy, 0, 7)),
                settings.proceduralVirtualStats,
                virtualMaterialRevision_,
                activeProceduralSdf && uboStatic.displacementEnabled != 0u,
                isVirtualSdfDebugMode(settings.debugMode));
        }
        proceduralShaderTrace_ =
            activeProceduralSdf && uboStatic.displacementEnabled != 0u &&
            !wallSceneActive;
        proceduralShaderShade_ = proceduralShadeNeeded;
        uboStatic.nearPlane = settings.nearPlane;
        uboStatic.farPlane = settings.farPlane;
        uboStatic.normalMappingEnabled = settings.normalMappingEnabled ? 1u : 0u;
        uboStatic.shadowsEnabled = settings.enableShadows ? 1u : 0u;
        uboStatic.shadowSoftness = std::max(settings.shadowSoftness, 0.0f);
        uboStatic.shadowMaxDistance = std::max(settings.shadowMaxDistance, 0.0f);
        uboStatic.shadowMaxSteps = static_cast<uint32_t>(std::clamp(
            settings.shadowMaxSteps, 1, 256));
        // Global secondary-ray gates: off means the shader skips the march
        // entirely (water mirror / water refraction / diffuse GI).
        uboStatic.reflectionsEnabled = settings.enableReflections ? 1u : 0u;
        uboStatic.refractionsEnabled = settings.enableRefractions ? 1u : 0u;
        uboStatic.diffuseGIEnabled = settings.diffuseGIEnabled ? 1u : 0u;
        uboStatic.diffuseGISamples = static_cast<uint32_t>(std::clamp(
            settings.diffuseGISamples, 1, 16));
        uboStatic.diffuseGIDistance = std::max(settings.diffuseGIDistance, 0.0f);
        uboStatic.diffuseGIIntensity = std::max(settings.diffuseGIIntensity, 0.0f);
        uboStatic.diffuseGISteps = static_cast<uint32_t>(std::clamp(
            settings.diffuseGISteps, 8, 128));

        // Music-reactive secondary SDFs are driven through the pattern
        // material fields in applyMusicSceneAudio() (see update()) instead of a
        // new shader input: the shader already reads displacementPattern* /
        // segment* from the material SSBO, so no pipeline change is needed.

        // Brush params: brushTextureIndex, brushMode, brushHSV
        {
            uint32_t brushTexIdx = 0u;
            uint32_t brushMode = 0u;
            glm::vec3 brushHSV(0.0f, 0.5f, 0.5f);
            const BrushEntry* brushEntry = brushManager.getSelectedEntry();
            if (brushEntry) {
                brushTexIdx = static_cast<uint32_t>(brushEntry->materialIndex);
                brushMode = static_cast<uint32_t>(brushEntry->brushMode);
                brushHSV = brushEntry->hsv;
            }
            uboStatic.brushTextureIndex = brushTexIdx;
            uboStatic.brushMode = brushMode;
            uboStatic.brushPhase = deterministicAnimationActive_
                ? mainTime : static_cast<float>(glfwGetTime());
            uboStatic.brushHsv = brushHSV;
        }

        // Reset command buffer state tracker and wire it to all sub-renderers.
        sceneRenderer->frameCmdState.reset();
        sceneRenderer->setCmdState(&sceneRenderer->frameCmdState);

        // ── GPU culling (solid / vegetation / brush / water) and the early brush
        // pass now run on a SEPARATE async command buffer (the "cull" task) that
        // signals semMainCull. This keeps the heavy solid/vegetation shading on
        // this main command buffer free to overlap the cull + vegetation
        // offscreen work. The vegetation pass runs on its own async command
        // buffer and waits on semMainCull (directly or via queue ordering) so
        // the shared visibleLods / brush-depth buffers are current before it
        // reads them.

        // Upload UBO to GPU (VMA persistently mapped — no map/unmap needed).
        if (sceneRenderer) {
            memcpy(sceneRenderer->mainUniformBuffers[frameIdx].mappedData, &uboStatic, sizeof(UniformObject));
        } else {
            std::cerr << "[MyApp::preRenderPass] sceneRenderer is null, skipping UBO upload\n";
        }

        // Per-window cameras/tables. Each visible tiled scene gets its own
        // view-projection and node-table slot; the shared scene settings are
        // copied from uboStatic.
        prepareSceneViewFrame(frameIdx);
        // Volumetric sunlight UBO/history preparation. Runs after the scene
        // UBO is final (sun/colour/proj) and before the async solid task is
        // launched; the pass itself is recorded in that solid task after the
        // opaque depth target is published.
        if (sceneRenderer && sceneRenderer->volumetricSunlightRenderer) {
            glm::vec3 volSunDir = -uboStatic.lightDirection;
            const float volSunLen = glm::length(volSunDir);
            volSunDir = volSunLen > 1.0e-6f ? volSunDir / volSunLen
                                            : glm::vec3(0.0f, 1.0f, 0.0f);
            const float volDay = glm::smoothstep(
                -0.2f, 0.2f, -uboStatic.lightDirection.y);
            sceneRenderer->volumetricSunlightRenderer->prepareFrame(
                this, frameIdx, settings.volumetricSunlight, viewProj,
                uboStatic.viewPosition, volSunDir, uboStatic.lightColor, volDay);
        }
        // Matrix Digital Rain Sphere per-frame UBO/stream preparation and lazy
        // renderer initialization. Runs on the main thread before the async
        // solid task is launched; the pass itself is recorded in that task.
        if (sceneRenderer && sceneRenderer->matrixSphereRenderer &&
            activeSceneIsMatrixSphere()) {
            MatrixSphereRenderer* matrixRenderer =
                sceneRenderer->matrixSphereRenderer.get();
            if (!matrixRenderer->ready())
                matrixRenderer->init(this);
            if (matrixRenderer->ready()) {
                const uint32_t solidW =
                    sceneRenderer->solidRenderer->getRenderWidth();
                const uint32_t solidH =
                    sceneRenderer->solidRenderer->getRenderHeight();
                matrixRenderer->prepareFrame(
                    this, frameIdx, matrixSphereRuntime_.settings(),
                    matrixSphereRuntime_.rain(), uboStatic.viewProjection,
                    uboStatic.invViewProjection, uboStatic.viewPosition,
                    static_cast<float>(matrixSphereRuntime_.timeSeconds()),
                    solidW, solidH);
            }
        }
        // Persistent global Earth globe pass: prepare the compact map
        // upload + UBO on the main thread before the async solid task. Only
        // active while the earth-global scene is loaded.
        if (sceneRenderer && sceneRenderer->earthGlobeRenderer &&
            activeSceneIsEarthGlobal()) {
            const EarthGlobalScene* earthScene = activeEarthGlobalScene();
            if (earthScene && earthScene->earthBody() &&
                earthScene->globalRepresentation() &&
                earthScene->globalRepresentation()->mapBuilt() &&
                sceneRenderer->solidRenderer) {
                EarthGlobeRenderer* globe =
                    sceneRenderer->earthGlobeRenderer.get();
                if (!globe->ready()) globe->init(this);
                if (globe->ready()) {
                    const EarthGlobalRepresentation& global =
                        *earthScene->globalRepresentation();
                    EarthGlobeRenderer::FrameParams params;
                    params.mapPixels = &global.mapPixels();
                    params.mapWidth = global.mapWidth();
                    params.mapHeight = global.mapHeight();
                    params.dataRevision = global.dataRevision();
                    params.planetCentreLocal = glm::vec3(0.0f);
                    params.referenceRadiusMeters = static_cast<float>(
                        earthScene->earthBody()->radiusMeters());
                    params.maxReliefMeters =
                        global.terrain().maxReliefMeters();
                    params.seaLevelMeters =
                        global.parameters().seaLevelMeters;
                    const glm::dquat bodyOrientation =
                        earthScene->earthBody()->orientationAtTime(
                            static_cast<double>(mainTime));
                    params.planetFixedToLocal = glm::quat(
                        static_cast<float>(bodyOrientation.w),
                        static_cast<float>(bodyOrientation.x),
                        static_cast<float>(bodyOrientation.y),
                        static_cast<float>(bodyOrientation.z));
                    glm::vec3 sunDir = -uboStatic.lightDirection;
                    if (glm::length(sunDir) < 1.0e-5f) {
                        const glm::vec3 camDir = glm::length(
                            uboStatic.viewPosition) > 1.0e-5f
                            ? glm::normalize(uboStatic.viewPosition)
                            : glm::vec3(0.0f, 0.0f, 1.0f);
                        sunDir = glm::normalize(
                            camDir + glm::vec3(0.25f, 0.35f, 0.2f));
                    }
                    params.sunDirectionTowardSun = glm::normalize(sunDir);
                    params.sunColor = uboStatic.lightColor;
                    params.sunIntensity = 1.0f;
                    params.ambientStrength = 0.08f;

                    // Build the deterministic spherical atmosphere + cloud
                    // frame from the live WeatherSystem-authored blocks and
                    // Animation Lab/headless overrides.
                    EarthAtmosphereBuildInputs earthInputs;
                    earthInputs.atmosphere =
                        &sceneRenderer->getAtmosphereSettings();
                    earthInputs.clouds =
                        &sceneRenderer->getCloudSettings();
                    earthInputs.dynamics =
                        &sceneRenderer->getCloudSettings().dynamics;
                    earthInputs.overrides = earthAtmosphereOverrides_;
                    earthInputs.sunColor = uboStatic.lightColor;
                    earthInputs.sunIntensity = 1.0f;
                    earthInputs.ambientStrength = 0.08f;
                    earthInputs.timeSeconds = cloudTimeFreeze_ >= 0.0f
                        ? cloudTimeFreeze_ : mainTime;
                    earthInputs.planetRadiusMeters =
                        earthScene->earthBody()->radiusMeters();
                    earthInputs.cloudsEnabled = settings.cloudsEnabled;
                    params.atmosphere =
                        buildEarthAtmosphereFrame(earthInputs);
                    params.sunColor = params.atmosphere.sunColor;
                    params.sunIntensity = params.atmosphere.sunIntensity;
                    params.ambientStrength = params.atmosphere.ambientScale;
                    const SkySettings& earthSky =
                        sceneRenderer->getSkySettings();
                    params.moonDirectionLocal =
                        glm::length(moonRuntime_.physicalDirection) > 1.0e-5f
                        ? glm::normalize(moonRuntime_.physicalDirection)
                        : glm::vec3(0.0f, 0.0f, 1.0f);
                    params.moonAngularRadiusRad =
                        earthSky.moon.enabled
                        ? moonRuntime_.physicalAngularRadiusRad : 0.0f;
                    params.moonTint = earthSky.moon.tint;
                    params.moonBrightness = earthSky.moon.enabled
                        ? earthSky.moon.brightness *
                              std::max(moonRuntime_.phaseFactor, 0.0f)
                        : 0.0f;
                    params.viewProjection = uboStatic.viewProjection;
                    params.invViewProjection = uboStatic.invViewProjection;
                    params.cameraPosition = uboStatic.viewPosition;
                    // Double-precision camera planet-fixed position for the
                    // spherical atmosphere/cloud/clip geometry.
                    const glm::dvec3 relCamera =
                        glm::dvec3(params.cameraPosition) -
                        glm::dvec3(params.planetCentreLocal);
                    params.cameraPlanetFixedDouble = glm::rotate(
                        glm::conjugate(bodyOrientation), relCamera);
                    params.hasCameraPlanetFixedDouble = true;
                    params.cameraForward = camera.getForward();
                    params.cameraRight = camera.getRight();
                    params.cameraUp = camera.getUp();
                    const float tanHalfFovY = std::tan(glm::radians(
                        std::clamp(camera.getFovYDegrees(), 1.0f, 179.0f) *
                        0.5f));
                    const uint32_t solidW =
                        sceneRenderer->solidRenderer->getRenderWidth();
                    const uint32_t solidH =
                        sceneRenderer->solidRenderer->getRenderHeight();
                    params.tanHalfFovY = tanHalfFovY;
                    params.tanHalfFovX = tanHalfFovY *
                        (static_cast<float>(solidW) /
                         static_cast<float>(std::max(solidH, 1u)));
                    if (earthScene->terrainInitialized() &&
                        earthScene->terrainOctree()) {
                        const auto regions =
                            earthScene->terrainOctree()->activeRefinedRegions();
                        params.refinedRegionCount = static_cast<int>(
                            std::min<std::size_t>(regions.size(), 8u));
                        for (int ri = 0; ri < params.refinedRegionCount; ++ri) {
                            const EarthRefinementRegion& r =
                                regions[static_cast<std::size_t>(ri)];
                            params.refinedTerrainRegions[
                                static_cast<std::size_t>(ri)] = glm::vec4(
                                r.centerPlanetFixed.x, r.centerPlanetFixed.y,
                                r.centerPlanetFixed.z, r.regionRadiusMeters);
                        }
                    }
                    params.timeSeconds = mainTime;
                    params.width = solidW;
                    params.height = solidH;
                    globe->prepareFrame(this, frameIdx, params);
                }
            }
        }
        // T6 ubo bucket: projection rebuild + uboStatic field build + upload +
        // per-window UBO/table refresh above.
        profiler_.times().cpuRecordUbo = cpuRecordMsSince(cpuRecordT0);

        // Grass mode selector (Settings widget): SDF repetition (default),
        // bladed triangle tufts + impostors, or none. vegetationEnabled is the
        // bladed gate; SDF grass/leaves are synced from settings directly.
        if (settings.grassMode != appliedGrassMode) {
            const Settings::GrassMode previousMode = appliedGrassMode;
            appliedGrassMode = settings.grassMode;
            settings.vegetationEnabled =
                (settings.grassMode == Settings::GrassMode::Bladed);
            if (sceneRenderer && sceneRenderer->vegetationRenderer) {
                if (settings.grassMode == Settings::GrassMode::Bladed &&
                    raymarchSamplesPublished_) {
                    generateVegetationFromRaymarchTable();
                } else if (previousMode == Settings::GrassMode::Bladed) {
                    sceneRenderer->vegetationRenderer->clearAllInstances();
                }
            }
            syncSdfVegetationScene();
        }
        if (sceneRenderer && sceneRenderer->sdfRenderer) {
            // Ray-cast quality (1..8 px blocks; default 2) for the SDF pass.
            sceneRenderer->sdfRenderer->setRaycastPixelSize(settings.raycastPixelSize);
            // March tiers (perf report 25 M12): step budget + smoke resolve
            // samples. The setters dedupe unchanged values (params slots go
            // dirty only on change), so these per-frame calls are cheap; the
            // values stream through SdfParamsUBO with no idle and no target
            // rebuild (unlike the water/vegetation render-scale path above).
            // No idle-guarded recreate applies here by design.
            sceneRenderer->sdfRenderer->setMaxSteps(settings.sdfMaxSteps);
            sceneRenderer->sdfRenderer->setSmokeSamples(settings.sdfSmokeSamples);
            // Ray-marching master gate (Settings toggle / Minimal preset):
            // off clears the SDF targets.
            sceneRenderer->sdfRenderer->setRayMarchingEnabled(settings.rayMarchingEnabled);
            // M10 (report 25): current view-projection for the CPU container
            // screen-overlap gate on the solid-depth preload copy.
            sceneRenderer->sdfRenderer->setOcclusionViewProj(camera.getViewProjectionMatrix());
        }

        // ── Wind-trail particles (WindRenderer) ─────────────────────────────
        // Compute cannot be recorded inside a dynamic-rendering scope, so the
        // particle step runs HERE on the main command buffer (before the
        // swapchain scope is opened). The trail draw happens in draw() after
        // the composite. The simulation reads the SHARED wind field UBO (set=0
        // binding 27, owned by VegetationRenderer), so these particles follow
        // the exact same gust/tornado field as the vegetation, fire and clouds.
        if (sceneRenderer && sceneRenderer->windRenderer) {
            const VkBuffer windFieldBuffer = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->getWindFieldBuffer().buffer
                : VK_NULL_HANDLE;
            const bool windEnabled = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->getWindSettings().enabled
                : true;
            // The particle far plane is bounded by the camera far plane
            // (Settings > Camera). Clamp the authored values every frame so a
            // camera-far change immediately pulls the band in, even when the
            // Wind Trails widget is closed.
            WindParticlesSettings& windParticles = settings.windParticles;
            const float farPlaneLimit = std::max(settings.farPlane, 1.0f);
            windParticles.spawnFarDistance =
                std::clamp(windParticles.spawnFarDistance, 0.0f, farPlaneLimit);
            windParticles.spawnNearDistance =
                std::clamp(windParticles.spawnNearDistance, 0.0f, windParticles.spawnFarDistance);
            sceneRenderer->windRenderer->dispatch(
                this, commandBuffer, frameIdx, settings.windParticlesEnabled,
                settings.windParticles, uboStatic.viewProjection, uboStatic.invViewProjection,
                uboStatic.viewPosition, settings.farPlane,
                glm::vec2(static_cast<float>(getWidth()), static_cast<float>(getHeight())),
                mainTime, std::clamp(lastFrameDelta, 0.0f, 0.1f), windFieldBuffer, windEnabled,
                !animationOfflineRenderActive_);
        }

        // Wind raymarch overlay: params UBO + host->fragment barrier must be
        // recorded OUTSIDE the rendering scope (a pipeline barrier inside
        // dynamic rendering may only use framebuffer-space stages). The draw
        // itself happens in draw().
        if (sceneRenderer && sceneRenderer->windRaymarchRenderer) {
            const VkBuffer windFieldBuffer = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->getWindFieldBuffer().buffer
                : VK_NULL_HANDLE;
            sceneRenderer->windRaymarchRenderer->prepare(
                this, commandBuffer, frameIdx, settings.windRaymarchEnabled,
                settings.windRaymarch, uboStatic.invViewProjection, uboStatic.viewPosition,
                sceneRenderer->solidRenderer->getDepthView(frameIdx), windFieldBuffer, mainTime);
        }

        // Sparse world-space surface-water + GPU-rain simulation: prepare the
        // tile window/SDF region on the main thread; the compute passes are
        // recorded into the solid command buffer before shading.
        if (sceneRenderer && sceneRenderer->skyRenderer) {
            const VkBuffer windBuf = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->getWindFieldBuffer().buffer
                : VK_NULL_HANDLE;
            if (world && activeWeather_ && !useRemote && sceneContentReady() &&
                !sceneContentLoading()) {
                surfaceWater_.prepare(
                    this, world, sceneRenderer->octreeRaymarchRenderer.get(),
                    camera.getPosition(), std::clamp(lastFrameDelta, 0.0f, 0.1f),
                    static_cast<double>(mainTime),
                    activeWeather_->surfaceWaterSettings(),
                    activeWeather_->precipitationSettings(), windBuf,
                    !animationOfflineRenderActive_, &profiler_, frameIdx,
                    &sceneRenderer->getCloudSettings().dynamics);
            } else {
                // Loading/transition frames skip prepare; drop any stale
                // config so its old timestamp frame-slot context cannot be
                // recorded into this frame's solid command buffer.
                surfaceWater_.cancelPending();
            }
            sceneRenderer->skyRenderer->setSurfaceWaterParams(
                surfaceWater_.gridUniform(), surfaceWater_.layoutUniform(),
                surfaceWater_.visualUniform(), surfaceWater_.weatherUniform());
        } else {
            surfaceWater_.cancelPending();
        }

        // Octree SDF raymarch path: the ONLY terrain renderer. Every Solid +
        // Water layer is marched from the octree SDFs; there is no raster
        // branch, no toggle and no fallback. The table may be absent on the
        // first frames of a load (debounced rebuild), in which case the
        // fullscreen draw is a no-op and the depth target stays cleared.
        const bool octreeRaymarchActive = sceneRenderer
            && sceneRenderer->octreeRaymarchRenderer
            && sceneRenderer->brushRenderer;

        // The raster water pass is deleted. Water is shaded by the same
        // octree march (kind = Water root); only the target clearing remains
        // so the composite never samples stale bytes.
        const bool vegetationEnabled = settings.vegetationEnabled;
        // Bladed-grass impostor hand-off: captured blade tufts take over beyond
        // Settings::impostorDistance, so the impostor pass runs whenever
        // vegetation is enabled and the hand-off distance is set.
        const bool grassImpostorsEnabled =
            settings.vegetationEnabled &&
            effectiveVegetationLodDistance() > 0.0f;

        // GPU IFS aurora density compute: active only for AuroraType::Ifs when
        // the sky renderer owns its aurora texture and the live AuroraSettings
        // are enabled with positive intensity. Types 1..4 are evaluated
        // procedurally in the sky shader and skip the compute dispatch.
        // Evaluated on the main thread so the launch decision and the
        // sky/solid waits on tlAurora agree for this frame.
        const bool auroraComputeActive =
            sceneRenderer && sceneRenderer->skyRenderer &&
            sceneRenderer->skyRenderer->getAuroraView() != VK_NULL_HANDLE &&
            sceneRenderer->getSkySettings().aurora.enabled &&
            sceneRenderer->getSkySettings().aurora.intensity > 0.0f &&
            sceneRenderer->getSkySettings().aurora.type == AuroraType::Ifs;

        // ── Solid scene pass (sky offscreen + depth prepass + color pass) ──
        // Recorded on its OWN command buffer (solidCmd) and submitted to the
        // dedicated solidQueue. It waits on the cull task's visibleLods/brush
        // depth (semCullSolid), then signals semSolid. The main command buffer
        // (postprocess) and the water task composite wait on tlSolid
        // transitively. The "solid" task is launched later in draw().

        // ── Early brush pass moved to its own async command buffer (see the
        // "cull" task launched later in draw()). The brush pass writes brush
        // depth. (The legacy solid360 cubemap task was removed — water samples
        // the RT outputs + sky now.)

        // (Instance 1 depth pre-pass moved to the dedicated solid command buffer.)

        // (Instance 2 color pass moved to the dedicated solid command buffer.)


        // Launch asynchronous recording+submit for independent offscreen passes
        // using a persistent thread pool to avoid per-frame std::thread creation overhead.
        // Dependency graph (timeline semaphores, one per producer):
        //   aurora task    : IFS aurora density compute (when enabled) -> tlAurora
        //                    (waited by the sky probe + solid sky draw -> tlSky/tlSolid)
        //   cull task      : brush early pass + all GPU culls -> tlCull
        //   vegetation task: own offscreen color+depth -> tlVeg
        //   sdf task       : own offscreen color+depth (debug SDF cubes) -> tlSdf
        //   bbox task       : own offscreen color+depth (mesh bounding boxes) -> tlBbox
        // The main command buffer waits on the producer timelines via
        // m_extraWaitSemaphores / m_compositeTimelineWaits, which the tasks
        // register their signal semaphores into.
        // Frame-graph timeline semaphores: one per producer. A timeline semaphore's
        // counter is monotonic, so a single semaphore per producer is waited by every
        // consumer of that frame — collapsing the many binary per-consumer semaphores
        // into one. Created once and reused across frames; per-frame ordering is the
        // monotonically increasing tlFrameValue. They are NOT destroyed per frame
        // (unlike the old binary semaphores) — ResourceManager owns them until teardown.
        static VkSemaphore tlCull = VK_NULL_HANDLE, tlSky = VK_NULL_HANDLE;
        static VkSemaphore tlAurora = VK_NULL_HANDLE;
        static VkSemaphore tlSolid = VK_NULL_HANDLE, tlSolidTraversal = VK_NULL_HANDLE, tlBrush = VK_NULL_HANDLE;
        static VkSemaphore tlVeg = VK_NULL_HANDLE, tlSdf = VK_NULL_HANDLE, tlBbox = VK_NULL_HANDLE;
        static VkSemaphore tlViews = VK_NULL_HANDLE;
        static uint64_t tlFrameValue = 0;
        // Last frame value signaled on tlVeg (0 = none yet). The vegetation
        // consolidation copy waits on it so its overwrite of the inactive
        // instance pair never races the previous era's vegetation draws
        // (vegetation queue). Without this wait the copy overwrote instance
        // bytes under in-flight draws and every streaming consolidation flashed
        // wrong instances for a frame.
        static uint64_t lastVegSignal = 0;
        static bool tlInit = false;
        if (!tlInit) {
            tlCull      = createTimelineSemaphore();
            tlSky       = createTimelineSemaphore();
            tlAurora    = createTimelineSemaphore();
            tlSolid     = createTimelineSemaphore();
            tlSolidTraversal = createTimelineSemaphore();
            tlBrush     = createTimelineSemaphore();
            tlVeg       = createTimelineSemaphore();
            tlSdf       = createTimelineSemaphore();
            tlBbox      = createTimelineSemaphore();
            tlViews     = createTimelineSemaphore();
            tlInit = true;
        }
        const uint64_t v = ++tlFrameValue;
        std::future<void> asyncCullFuture;
        std::future<void> asyncVegFuture, asyncSdfFuture, asyncBboxFuture;
        std::future<void> asyncSolidFuture, asyncSkyFuture, asyncViewsFuture;

        // --- GPU IFS aurora density compute (signals tlAurora) ---
        // Launched before the cull/sky/solid tasks so its submit is queued
        // first. Joined immediately (GPU work stays asynchronous) so the submit
        // happens and its persistent timeline wait is registered before the
        // sky/solid tasks are enqueued and can wait on tlAurora@v.
        bool auroraSubmitted = false;
        if (auroraComputeActive) {
            std::future<void> asyncAuroraFuture = asyncThreadPool.enqueue(
                [this, frameIdx, v, &auroraSubmitted]() {
                    MyApp* app = this;
                    VkCommandBuffer auroraCmd = app->beginAsyncTask("aurora");
                    if (auroraCmd == VK_NULL_HANDLE) return;
                    CommandBufferState taskState;
                    this->sceneRenderer->setCmdState(&taskState);
                    this->sceneRenderer->skyRenderer->recordAuroraCompute(app, auroraCmd, frameIdx);
                    this->sceneRenderer->setCmdState(&this->sceneRenderer->frameCmdState);
                    // registerSignal=true + persistentSignal=true registers
                    // (tlAurora, v) with the main composite's timeline waits.
                    app->submitCommandBufferAsyncToQueue(auroraCmd, app->getSkyQueue(), &tlAurora,
                        {}, true, {}, {}, v, {}, true);
                    auroraSubmitted = true;
                });
            asyncAuroraFuture.get();
        }
        const bool auroraWaits = auroraComputeActive && auroraSubmitted;

        // --- Cull + early brush pass on its own command buffer (signals semMainCull) ---
        // T6 cull bucket: enqueue/record the indirect cull task and join it.
        const auto cpuRecordCullT0 = CpuRecordClock::now();
        if (sceneRenderer) {
            // Hand the vegetation renderer the cross-queue wait for its
            // consolidation copy BEFORE the cull task may submit one
            // (flicker fix: see lastVegSignal above).
            if (sceneRenderer->vegetationRenderer)
                sceneRenderer->vegetationRenderer->setConsolidationWait(tlVeg, lastVegSignal);
            asyncCullFuture = asyncThreadPool.enqueue([this, viewProj, frameIdx, v, grassImpostorsEnabled]() {
                MyApp* app = this;
                VkCommandBuffer cullCmd = app->beginAsyncTask("cull");
                if (cullCmd == VK_NULL_HANDLE) return;
                // Cull dispatch interval (24/25) is owned by this command
                // buffer and reset here exactly once per frame.
                profiler_.resetSlot(cullCmd, frameIdx, 24, 2);
                // Timeline semaphore: the cull results are signaled once on tlCull with
                // the current frame value v. Every consumer (veg, sdf, bbox,
                // solid, brush-solid, water, solid360, and the composite) waits on
                // tlCull@v, which is valid because a timeline semaphore may have many
                // waiters on the same value (unlike a binary semaphore).
                // Use a dedicated command-buffer state for this async command buffer.
                // Sharing frameCmdState with the main CB would let the cached
                // "last bound pipeline" from a different command buffer suppress the
                // vkCmdBindPipeline before a dispatch (the validation error we hit).
                CommandBufferState taskState;
                this->sceneRenderer->setCmdState(&taskState);
                this->sceneRenderer->solidRenderer->getIndirectRenderer().acquireBuffers(cullCmd);
                if (this->sceneRenderer->vegetationRenderer &&
                    (settings.vegetationEnabled || grassImpostorsEnabled))
                    this->sceneRenderer->vegetationRenderer->prepareCull();
                if (settings.showSDFDebug && this->sceneRenderer && this->sceneRenderer->debugSDFRenderer)
                    this->sceneRenderer->debugSDFRenderer->registerToIndirect();
                if (settings.showBoundingBoxes && this->sceneRenderer && this->sceneRenderer->boundingBoxRenderer)
                    this->sceneRenderer->boundingBoxRenderer->registerBoundingBoxesToIndirect();
                else if (this->sceneRenderer && this->sceneRenderer->boundingBoxRenderer)
                    this->sceneRenderer->boundingBoxRenderer->clearBoundingBoxesToIndirect();
                profiler_.markTop(cullCmd, frameIdx, 24);
                this->sceneRenderer->solidRenderer->getIndirectRenderer().prepareCull(cullCmd, viewProj, camera.getPosition(), settings.lodBias, settings.maxTargetLod);
                profiler_.markBottom(cullCmd, frameIdx, 25);
                if (settings.showSDFDebug && this->sceneRenderer && this->sceneRenderer->debugSDFRenderer)
                    this->sceneRenderer->debugSDFRenderer->prepareCull(cullCmd);
                // Signal the single cull timeline semaphore; consumers wait on tlCull@v.
                // Cull is the root producer. The composite does not wait tlCull
                // directly (it is transitively implied through tlSolid and the
                // brush preview's own registered signal). Every consumer that
                // needs cull results waits it explicitly or transitively.
                app->submitCommandBufferAsyncToQueue(cullCmd, app->getGraphicsQueue(), &tlCull, {}, false, {}, {}, v, {}, false);
            });
            asyncCullFuture.get();
            // Restore the per-frame state for the main CB's continued recording.
            this->sceneRenderer->setCmdState(&this->sceneRenderer->frameCmdState);

        }
        profiler_.times().cpuRecordCull = cpuRecordMsSince(cpuRecordCullT0);

        // SDF frame inputs + depth bindings, set on the MAIN THREAD before the
        // async SDF task records. vkUpdateDescriptorSets on a set referenced by
        // a pending command buffer is illegal (VUID 03047). refreshFrameBindings
        // is gated once per frame; the later SDF task only records barriers.
        // T6 descriptor bucket: those main-thread descriptor-set updates.
        const auto cpuRecordDescT0 = CpuRecordClock::now();
        if (sceneRenderer && sceneRenderer->sdfRenderer) {
            if (sceneRenderer->solidRenderer) {
                VkImageView dv = sceneRenderer->solidRenderer->getDepthView(frameIdx);
                if (dv != VK_NULL_HANDLE) {
                    // Image + extent too: render() pre-loads the SDF depth
                    // attachment with this solid depth so the hardware depth
                    // test rejects occluded SDF fragments at raster time.
                    sceneRenderer->sdfRenderer->setSceneDepth(dv,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        sceneRenderer->solidRenderer->getDepthImage(frameIdx),
                        sceneRenderer->solidRenderer->getRenderWidth(),
                        sceneRenderer->solidRenderer->getRenderHeight());
                }
            }
            // Water is raymarched into the solid color/depth; there is no
            // raster water-depth image to bind. Point binding 9 at the 1x1
            // water dummy and keep it disabled. Leaving the SdfRenderer's
            // self-depth placeholder there makes the same image both the
            // depth attachment and a sampled binding (VUID 00344).
            if (sceneRenderer->waterRenderer) {
                sceneRenderer->sdfRenderer->setWaterDepth(
                    sceneRenderer->waterRenderer->getDummyWaterColorView(),
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, false);
            }
            sceneRenderer->sdfRenderer->setFrame(frameIdx);
            // SDF march counters (profiling UI): re-applied per frame so a
            // renderer rebuild cannot leave a stale gate.
            sceneRenderer->sdfRenderer->setProfileCounters(
                sdfProfilingEnabled_ && sceneRenderer->sdfRenderer->profileCountersSupported());
            sceneRenderer->sdfRenderer->refreshFrameBindings(frameIdx);
        }
        profiler_.times().cpuRecordDesc = cpuRecordMsSince(cpuRecordDescT0);

        // T6 barrier bucket: record, submit and join the async pass command
        // buffers. Their bodies (brush preview, sky, scene views, solid,
        // vegetation, bounding boxes, SDF) are recorded by workers, so the
        // main thread's join wall time is where the frame's image-layout
        // transitions and pipeline barriers are paid; the video pass closes the
        // interval on this thread.
        const auto cpuRecordBarrierT0 = CpuRecordClock::now();

        // --- Solid scene pass on its OWN command buffer (submitted to solidQueue) ---
        // Records the sky offscreen + solid depth pre-pass + solid color pass and
        // transitions the solid color/depth images to SHADER_READ_ONLY_OPTIMAL, all
        // on a dedicated command buffer that runs on solidQueue. It waits on the cull
        // task's visibleLods / brush depth (semCullSolid), then signals semSolid
        // (consumed by the main composite command buffer). Submitting to solidQueue
        // (which may alias graphicsQueue on HW that exposes few graphics queues)
        // keeps the solid shading decoupled from the composite/postprocess work.
        //
        // Directional shadows are evaluated per surface hit by SDF raymarching in
        // the octree fragment shader: there is no shadow-map producer task, no
        // cascade cull/blur and no tlShadow timeline to wait on.

        // --- Brush preview offscreen on its own queue (signals tlBrush) ---
        // SDF-raymarched brush preview (color + front depth) into the brush
        // targets the composite overlays. No tessellated brush geometry and
        // no dependency on the solid pass: the solid shader evaluates the
        // same brush params (set=1) directly for PAINT/REMOVE. The signal is
        // registered for the composite, which samples the brush targets.
        if (sceneRenderer && sceneRenderer->brushRenderer) {
            brushPreview_.update(frameIdx);
            // Apply the pending stroke HERE, immediately after the preview
            // captured its exact transform/sweep pair. Deferring it to
            // postSubmit (after this frame was recorded) made the painted
            // geometry one full frame behind the brush preview. Rebuild
            // the raymarch table now so the solid raymarch recorded below
            // already contains the stroke.
            if (brushApplyToScenePending && !sceneContentLoading()) {
                brushApplyToScenePending = false;
                applyBrushToScene();
            }
            // A brush edit may also arrive from the UI during
            // renderImGui() (undo/redo). Start the worker here so the next
            // update() publishes it; the current frame keeps the previous
            // revision (one frame of edit latency). The brush preview itself
            // remains live because it is a separate SDF pass.
            if (raymarchDirty_ && sceneContentReady() &&
                !sceneContentLoading() &&
                sceneRenderer && sceneRenderer->octreeRaymarchRenderer) {
                refreshRaymarchTable(0.0f);
            }
            VkCommandBuffer brushCmd = beginAsyncTask("brush preview", "[MyApp]");
            if (brushCmd == VK_NULL_HANDLE) {
                // First begin failed (CB allocation hiccup): retry the
                // allocation so tlBrush@v is still signaled — the
                // composite's registered timeline wait would otherwise
                // deadlock.
                brushCmd = allocatePrimaryCommandBuffer();
                VkCommandBufferBeginInfo bi{};
                bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
                bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                if (brushCmd == VK_NULL_HANDLE || vkBeginCommandBuffer(brushCmd, &bi) != VK_SUCCESS) {
                    if (brushCmd != VK_NULL_HANDLE) freeCommandBuffer(brushCmd);
                    brushCmd = VK_NULL_HANDLE;
                }
            }
            if (brushCmd != VK_NULL_HANDLE) {
                CommandBufferState brushState;
                this->sceneRenderer->setCmdState(&brushState);
                // Brush preview interval (26/27) is owned by this command
                // buffer and reset here exactly once per frame.
                profiler_.resetSlot(brushCmd, frameIdx, 26, 2);
                profiler_.markTop(brushCmd, frameIdx, 26);
                this->sceneRenderer->brushRenderer->recordPass(this, brushCmd, frameIdx, getMainDescriptorSet(),
                    this->sceneRenderer->mainUniformBuffers[frameIdx].buffer);
                profiler_.markBottom(brushCmd, frameIdx, 27);
                this->sceneRenderer->setCmdState(&this->sceneRenderer->frameCmdState);
                VkSemaphore brushWait = tlCull;
                submitCommandBufferAsyncToQueue(brushCmd, getBrushQueue(), &tlBrush, {brushWait}, true, {}, {v}, v, {}, true);
            }
        }

        // --- Sky offscreen on its OWN queue (skyQueue), in parallel with the solid
        //     pass. Writes the equirectangular sky image (sampled by water, solid360
        //     and the main composite for reflections). Signals semSky; the main
        //     composite auto-waits it (registered signal) and water/solid360 wait it
        //     explicitly. The fullscreen sky draw stays in the solid color pass.
        //
        // H8 (perf report 22): the cloudless equirect is view-independent —
        // SkyRendererEquirect.frag reads only the SkyUniform block and the light
        // direction/elevation, never the camera — so it is cached and
        // re-rendered only when those inputs change.
        // With clouds ON the equirect is camera- AND time-dependent by design:
        // SkyRendererEquirect.frag marches from ubo.viewPosition with the continuous
        // sky.cloudTime, exactly like the on-screen sky. Caching it (even at
        // the old 2 Hz quantization) freezes reflections in 0.5 s steps while
        // the sky moves smoothly, and a fixed origin would shift the
        // world-anchored pattern by the camera offset. So while clouds are
        // active the probe re-renders every frame; when off, the H8 cache
        // applies unchanged (cloudT collapses to 0).
        {
            const SkySettings& sky = this->sceneRenderer->getSkySettings();
            // The aurora IFS fractal animates through a GPU compute texture
            // whose layer/frame index changes every frame; keep its previous
            // unconditional refresh. Procedural aurora types are covered by
            // the SkyUniform byte hash below (auroraTime/settings).
            const bool auroraActive =
                sky.aurora.enabled && sky.aurora.intensity > 0.0f;
            // Exact probe input signature: hash the ACTUAL SkyUniform bytes
            // (cloud time, wind time, wind drift, weather, moon, light, dust
            // blocks and all sanitised settings) plus the shader's scene-UBO
            // inputs (camera position, light direction/elevation/colour and
            // debug mode). This replaces the manual field list and lets the
            // cache hit whenever camera + weather + clocks are unchanged, even
            // with volumetric clouds enabled, while live animated inputs still
            // change every frame and re-render as before.
            uint64_t sigHash = 1469598103934665603ull;
            auto mixBytes = [&](const void* data, size_t size) {
                const unsigned char* p =
                    static_cast<const unsigned char*>(data);
                for (size_t i = 0; i < size; ++i) {
                    sigHash ^= p[i];
                    sigHash *= 1099511628211ull;
                }
            };
            auto mixFloat = [&](float value) {
                mixBytes(&value, sizeof(value));
            };
            if (this->sceneRenderer->skyRenderer) {
                const Buffer skyBuffer =
                    this->sceneRenderer->skyRenderer->getSkyUniformBuffer();
                SkyUniform skyData{};
                if (skyBuffer.mappedData) {
                    std::memcpy(&skyData, skyBuffer.mappedData,
                                sizeof(SkyUniform));
                }
                // invScreenSize is not an equirect input; auroraFrame changes
                // every frame by design but is only sampled by the IFS aurora
                // module, which already forces a refresh above.
                skyData.invScreenSize = glm::vec2(0.0f);
                skyData.auroraFrame = 0.0f;
                mixBytes(&skyData, sizeof(skyData));
            }
            mixFloat(uboStatic.viewPosition.x);
            mixFloat(uboStatic.viewPosition.y);
            mixFloat(uboStatic.viewPosition.z);
            mixFloat(uboStatic.lightDirection.x);
            mixFloat(uboStatic.lightDirection.y);
            mixFloat(uboStatic.lightDirection.z);
            mixFloat(uboStatic.lightElevation);
            mixFloat(uboStatic.lightColor.r);
            mixFloat(uboStatic.lightColor.g);
            mixFloat(uboStatic.lightColor.b);
            mixFloat(static_cast<float>(uboStatic.debugMode));
            std::array<float, SKY_SIG_SIZE> skySigNow{};
            // Encode 16-bit chunks as exactly representable floats (no NaN bit
            // patterns) so the existing array compare/hash path stays valid.
            for (size_t i = 0; i < 8; ++i) {
                skySigNow[i] = static_cast<float>(
                    (sigHash >> (16u * i)) & 0xFFFFull);
            }
            bool skySigChanged = false;
            uint32_t skyRuns = 0;
            {
                // Written by the sky worker on successful begin (below).
                std::lock_guard<std::mutex> lock(skySigMutex);
                skySigChanged = !skySigValid;
                if (!skySigChanged) {
                    for (size_t i = 0; i < SKY_SIG_SIZE; ++i) {
                        if (skySigNow[i] != skySig[i]) { skySigChanged = true; break; }
                    }
                }
                skyRuns = skyRenderRuns;
            }
            if (skySigChanged) skySigWarmupLeft = VulkanApp::MAX_FRAMES_IN_FLIGHT;
            // A changed exact-input signature refreshes all ring slots over
            // the next SKY_FRAMES frames so no frame samples a stale equirect
            // target. Live clouds/camera normally change every frame (same
            // result as the old unconditional refresh), while a frozen clock
            // with a static camera now keeps the cached probe.
            const bool skyNeedsRender = !this->sceneRenderer->skyRenderer
                || skyRuns < SKY_CACHE_WARMUP || skySigWarmupLeft > 0 ||
                skySigChanged || auroraActive;
            if (skyNeedsRender) {
                if (skySigWarmupLeft > 0) --skySigWarmupLeft;
                // NOTE: the signature commits only inside the task, after
                // beginAsyncTask succeeds. Committing it here would mark a
                // skipped/failed task as rendered, freezing a stale image
                // (e.g. a cloudy equirect persisting in water reflections
                // after disabling clouds) until the next parameter change.
                // A failed begin leaves the signature invalid, so the next
                // frame retries instead of caching stale contents.
                std::array<float, SKY_SIG_SIZE> sigCopy{};
                for (size_t i = 0; i < SKY_SIG_SIZE; ++i) sigCopy[i] = skySigNow[i];
                const bool auroraWait = auroraWaits;
                asyncSkyFuture = asyncThreadPool.enqueue([this, frameIdx, v, sigCopy, auroraWait]() {
                    MyApp* app = this;
                    VkCommandBuffer skyCmd = app->beginAsyncTask("sky");
                    if (skyCmd == VK_NULL_HANDLE) return;
                    {
                        std::lock_guard<std::mutex> lock(skySigMutex);
                        for (size_t i = 0; i < SKY_SIG_SIZE; ++i) skySig[i] = sigCopy[i];
                        skySigValid = true;
                        ++skyRenderRuns;
                    }
                    CommandBufferState taskState;
                    this->sceneRenderer->setCmdState(&taskState);
                    if (this->sceneRenderer->skyRenderer)
                        this->sceneRenderer->skyRenderer->renderOffscreen(this, skyCmd, frameIdx,
                            getMainDescriptorSet());
                    this->sceneRenderer->setCmdState(&this->sceneRenderer->frameCmdState);
                    // Wait for this frame's aurora compute (tlAurora@v) before
                    // the equirect sky probe samples the aurora texture array.
                    std::vector<VkSemaphore> skyWaits;
                    std::vector<uint64_t> skyWaitValues;
                    if (auroraWait) {
                        skyWaits.push_back(tlAurora);
                        skyWaitValues.push_back(v);
                    }
                    // submitCommandBufferAsyncToQueue ends the command buffer and submits
                    // it (do NOT call vkEndCommandBuffer here). registerSignal=true ->
                    // tlSky is auto-waited by the main composite; tlSky@v is also waited by
                    // the water/back-face pass (a timeline semaphore allows multiple waiters).
                    app->submitCommandBufferAsyncToQueue(skyCmd, app->getSkyQueue(), &tlSky, skyWaits,
                        true, {}, skyWaitValues, v, {}, true);
                });
            } else {
                // Cached frame: no equirect render, but the timeline still needs
                // GPU signal v for the composite/water/back-face waits. A HOST
                // signal is invalid here: VUID-VkSemaphoreSignalInfo-value-03259
                // requires the host value to be less than any pending GPU signal
                // value, and the previous frame's sky submission (v-1) can still
                // be in flight. Submit an empty command buffer whose only job is
                // the signal, carrying the normal registration so the frame
                // graph's wait set is identical to a rendered frame. The cost is
                // the submission itself -- the ~2M pixels of equirect shading and
                // the descriptor/layout churn are what the cache removes.
                VkCommandBuffer skyCmd = allocatePrimaryCommandBuffer();
                VkCommandBufferBeginInfo cbegin{};
                cbegin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
                cbegin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                if (vkBeginCommandBuffer(skyCmd, &cbegin) == VK_SUCCESS) {
                    const bool auroraWait = auroraWaits;
                    asyncSkyFuture = asyncThreadPool.enqueue([this, skyCmd, v, auroraWait]() {
                        std::vector<VkSemaphore> skyWaits;
                        std::vector<uint64_t> skyWaitValues;
                        if (auroraWait) {
                            skyWaits.push_back(tlAurora);
                            skyWaitValues.push_back(v);
                        }
                        this->submitCommandBufferAsyncToQueue(skyCmd, this->getSkyQueue(), &tlSky,
                            skyWaits, true, {}, skyWaitValues, v, {}, true);
                    });
                } else {
                    std::cerr << "[Sky] cached frame: vkBeginCommandBuffer failed" << std::endl;
                    freeCommandBuffer(skyCmd);
                }
            }
        }

        // Tiled scene windows: one command buffer records every visible
        // window's terrain march + sky composite into its own offscreen image.
        // Waits for the shared sky equirect (tlSky) and registers tlViews as a
        // producer of the main command buffer, which samples the final images
        // from ImGui.
        if (!frameSceneViews_.empty() && sceneRenderer &&
            sceneRenderer->skyRenderer && sceneRenderer->brushRenderer) {
            std::vector<SceneViewRenderer*> views = frameSceneViews_;
            VkImageView skyView = sceneRenderer->skyRenderer->getSkyView(frameIdx);
            VkDescriptorSet brushSet =
                sceneRenderer->brushRenderer->getParamsDescriptorSet(frameIdx);
            if (skyView != VK_NULL_HANDLE && brushSet != VK_NULL_HANDLE) {
                asyncViewsFuture = asyncThreadPool.enqueue(
                    [this, views, skyView, brushSet, frameIdx, v]() {
                        MyApp* app = this;
                        VkCommandBuffer viewCmd = app->beginAsyncTask("scene views");
                        if (viewCmd == VK_NULL_HANDLE) return;
                        for (SceneViewRenderer* view : views) {
                            if (view) view->record(viewCmd, app, frameIdx,
                                                   skyView, brushSet);
                        }
                        app->submitCommandBufferAsyncToQueue(
                            viewCmd, app->getGraphicsQueue(), &tlViews, {tlSky},
                            true, {}, {v}, v, {}, true);
                    });
                asyncViewsFuture.get();
            }
        }

        if (sceneRenderer && sceneRenderer->solidRenderer) {
            const bool windowsActive = !sceneWindowLayout_.empty();
            asyncSolidFuture = asyncThreadPool.enqueue([this, viewProj, frameIdx, v, octreeRaymarchActive, windowsActive, auroraWaits]() {
                MyApp* app = this;
                VkCommandBuffer solidCmd = app->beginAsyncTask("solid");
                if (solidCmd == VK_NULL_HANDLE) return;
                // Multi-scene window mode owns the visible output through the
                // per-window renderers. Keep the frame-graph signal valid but
                // skip the single-scene sky/terrain pass (the sky offscreen is
                // still produced by its own task and consumed by the windows).
                if (windowsActive) {
                    std::vector<VkSemaphore> waits = {tlCull};
                    std::vector<uint64_t> values = {v};
                    if (v > 0) {
                        waits.push_back(tlSolid);
                        values.push_back(v - 1);
                    }
                    app->submitCommandBufferAsyncToQueue(
                        solidCmd, app->getSolidQueue(), &tlSolid, waits,
                        false, {}, values, v, {}, false);
                    return;
                }
                // Split the solid frame into two queue submissions: traversal
                // (the heavy primary ray march) and shading/composite. Each
                // submission then stays below amdgpu's 10 s non-compute
                // watchdog on integrated GPUs even at 1920x1080 Maximum.
                VkCommandBuffer shadeCmd = app->beginAsyncTask("solid-shade");
                if (shadeCmd == VK_NULL_HANDLE) return;
                const bool matrixActive = app->activeSceneIsMatrixSphere() &&
                    this->sceneRenderer->matrixSphereRenderer &&
                    this->sceneRenderer->matrixSphereRenderer->ready();

                // Own command-buffer state (see cull task).
                CommandBufferState taskState;
                this->sceneRenderer->setCmdState(&taskState);

                // Reset the query slots owned by this command buffer (octree
                // split, sky, solid draw and the card/impostor attribution
                // pairs) so the GPU profiling timestamps below start from a
                // clean state. Slots 12-13 belong to the vegetation CB, 16-19
                // to the main CB, 20-21 to the video pass, 22-23 to the SDF CB,
                // 24-25 to the cull CB and 26-27 to the brush CB; slots 4-7
                // are split solid/water shading attribution, 14-15 (raster
                // water) stay retired and unwritten.
                profiler_.resetSlot(solidCmd, frameIdx, 0, 8);
                profiler_.resetSlot(solidCmd, frameIdx, 8, 4);
                profiler_.resetSlot(solidCmd, frameIdx, 28, 4);
                profiler_.resetSlot(solidCmd, frameIdx, 32, 8);

                // ── Sky offscreen moved to its own queue (asyncSkyFuture) so the
                //    equirectangular sky image is produced in parallel with the
                //    solid pass. The fullscreen sky (render()) still draws into
                //    this solid color pass below. ──

                VkClearValue colorClear{};
                colorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
                VkClearValue depthClear{};
                depthClear.depthStencil = {1.0f, 0};
                const uint32_t solidW = this->sceneRenderer->solidRenderer->getRenderWidth();
                const uint32_t solidH = this->sceneRenderer->solidRenderer->getRenderHeight();

                // The octree SDF raymarch owns the entire terrain path and
                // writes its own depth (CLEAR + gl_FragDepth). There is no
                // depth prepass and no raster solid draw.

                // Transition solid depth to DEPTH_STENCIL_ATTACHMENT_OPTIMAL.
                {
                    VkImage solidDepthImg = this->sceneRenderer->solidRenderer->getDepthImage(frameIdx);
                    if (solidDepthImg != VK_NULL_HANDLE) {
                        RendererUtils::transitionImageLayout(
                            solidCmd, solidDepthImg,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
                            VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT,
                            VK_IMAGE_ASPECT_DEPTH_BIT);
                        setImageLayoutTracked(solidDepthImg, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 0, 1);
                    }
                }

                // Transition solid color to COLOR_ATTACHMENT_OPTIMAL for the color pass.
                {
                    VkImage solidColorImg = this->sceneRenderer->solidRenderer->getColorImage(frameIdx);
                    if (solidColorImg != VK_NULL_HANDLE) {
                        RendererUtils::transitionImageLayout(
                            solidCmd, solidColorImg,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
                        setImageLayoutTracked(solidColorImg, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, 1);
                    }
                }

                // GPU droplet simulation: recorded into this same command
                // buffer before the color pass so the droplet draw below reads
                // the freshly integrated state (the sim ends with a
                // compute -> vertex/fragment barrier).
                // GPU droplet simulation: recorded into this same command
                // buffer before the color pass so the droplet draw below reads
                // the freshly integrated state (the sim ends with a
                // compute -> vertex/fragment barrier).
                {
                    const bool resetDroplets =
                        physicsWidget && physicsWidget->resetRequested;
                    if (physicsWidget) physicsWidget->resetRequested = false;
                    droplets_.dispatch(this, solidCmd, settings, lastFrameDelta,
                                       dropletForcedDt, resetDroplets,
                                       !animationOfflineRenderActive_);
                }
                // Surface-water / GPU-rain compute passes (Synchronization2
                // barriers + compute->fragment barrier are recorded inside).
                surfaceWater_.record(solidCmd);

                // ── Terrain color pass: SDF raymarch only ──
                {
                    const VkImageView solidColorView =
                        this->sceneRenderer->solidRenderer->getColorView(frameIdx);
                    const VkImageView solidDepthView =
                        this->sceneRenderer->solidRenderer->getDepthView(frameIdx);
                    // Set=1 brush SDF params: solid shading evaluates the
                    // PAINT/REMOVE brush field at each fragment directly. The
                    // trace, water-shade and telemetry passes ignore set 1.
                    VkDescriptorSet brushParamsSet = this->sceneRenderer->brushRenderer
                        ? this->sceneRenderer->brushRenderer->getParamsDescriptorSet(frameIdx)
                        : VK_NULL_HANDLE;
                    // Publish this frame's host-side table upload and run the
                    // node payload derive pass when the slot got a new
                    // revision. Must happen before vkCmdBeginRendering: HOST
                    // is not a framebuffer-space stage and the compute
                    // dispatch is illegal inside a dynamic rendering scope.
                    if (!matrixActive) {
                        this->sceneRenderer->octreeRaymarchRenderer->recordDerive(solidCmd, frameIdx);
                    }

                    // ── R1 pass 1: traversal (march -> hit record + depth) ──
                    // Its own dynamic-rendering scope (three record attachments
                    // + the depth clear) because the record layout transition
                    // needs a pipeline barrier, which is illegal inside a
                    // rendering instance. Interval 0/1 is traversal only;
                    // interval 2/3 is shading only. The sky draw below is
                    // outside both. Solid/Water visibility is controlled by
                    // LayersWidget's per-layer Render gates, not a global kill
                    // switch.
                    profiler_.markTop(solidCmd, frameIdx, 0);
                    OctreeRaymarchRenderer* octreeRenderer =
                        this->sceneRenderer->octreeRaymarchRenderer.get();
                    const bool octreeTelemetry =
                        octreeRenderer &&
                        OctreeRaymarchRenderer::needsMarchTelemetry(settings.debugMode);
                    bool octreeSplit = false;
                    if (octreeRenderer && !octreeTelemetry && !matrixActive) {
                        octreeSplit = octreeRenderer->recordTraversalPass(
                            solidCmd, this, frameIdx, solidW, solidH, solidDepthView,
                            getMainDescriptorSet(), settings.debugMode);
                    }
                    if (octreeSplit)
                        profiler_.markBottom(solidCmd, frameIdx, 1);

                    // Publish the traversal submission before recording the
                    // shading submission so each GPU job is independently
                    // bounded. The traversal already ended its rendering scope
                    // and recorded the hit-record / visibility / depth barriers.
                    {
                        std::vector<VkSemaphore> traversalWaits = {tlCull};
                        std::vector<uint64_t> traversalValues = {v};
                        if (auroraWaits) {
                            traversalWaits.push_back(tlAurora);
                            traversalValues.push_back(v);
                        }
                        if (v > 0) {
                            traversalWaits.push_back(tlSolid);
                            traversalValues.push_back(v - 1);
                        }
                        app->submitCommandBufferAsyncToQueue(
                            solidCmd, app->getSolidQueue(), &tlSolidTraversal,
                            traversalWaits, false, {}, traversalValues, v, {}, false);
                    }

                    if (matrixActive) {
                        this->sceneRenderer->matrixSphereRenderer->recordPrepass(
                            shadeCmd, frameIdx, solidW, solidH);
                    }
                    // CLEAR + STORE colour; pass 1 already cleared and wrote the
                    // depth, so the shading scope LOADs it (telemetry views and
                    // unavailable-split frames clear both here).
                    if (octreeSplit) {
                        RendererUtils::beginColorDepthPassLoadDepth(
                            shadeCmd, solidColorView, solidDepthView, solidW, solidH,
                            colorClear);
                    } else {
                        RendererUtils::beginColorDepthPass(
                            shadeCmd, solidColorView, solidDepthView, solidW, solidH,
                            colorClear, depthClear);
                    }

                    profiler_.markTop(shadeCmd, frameIdx, 8);
                    if (this->sceneRenderer->skyRenderer && !matrixActive) {
                        SkySettings::Mode skyMode = this->sceneRenderer->getSkySettings().mode;
                        this->sceneRenderer->skyRenderer->render(this, shadeCmd, getMainDescriptorSet(), skyMode);
                    }
                    profiler_.markBottom(shadeCmd, frameIdx, 9);

                    profiler_.markTop(shadeCmd, frameIdx, 10);

                    // R1 pass 2 reads the hit record and writes the final
                    // colour. The five march-telemetry views use the small
                    // telemetry-only shader in one draw; if the split pair is
                    // unavailable the renderer logs once and terrain is skipped
                    // (no monolithic full-shading fallback).
                    if (octreeSplit) {
                        profiler_.markTop(shadeCmd, frameIdx, 2);
                        profiler_.markTop(shadeCmd, frameIdx, 4);
                        octreeRenderer->drawSolidShading(
                            shadeCmd, this, frameIdx, solidW, solidH,
                            getMainDescriptorSet(), brushParamsSet);
                        profiler_.markBottom(shadeCmd, frameIdx, 5);
                        profiler_.markTop(shadeCmd, frameIdx, 6);
                        octreeRenderer->drawWaterShading(
                            shadeCmd, this, frameIdx, solidW, solidH,
                            getMainDescriptorSet());
                        profiler_.markBottom(shadeCmd, frameIdx, 7);
                        profiler_.markBottom(shadeCmd, frameIdx, 3);
                    } else {
                        if (octreeTelemetry && octreeRenderer) {
                            octreeRenderer->drawTelemetry(
                                shadeCmd, this, frameIdx, solidW, solidH,
                                getMainDescriptorSet(), settings.debugMode);
                        }
                        // Telemetry/skip frames: interval 0/1 owns the whole
                        // march (or the skipped terrain draw).
                        profiler_.markBottom(shadeCmd, frameIdx, 1);
                    }

                    // Persistent global Earth sphere: drawn after local
                    // solid/water shading with depth test LESS so refined
                    // octree chunks closer than the global fallback stay and
                    // every pixel without local chunks shows complete Earth.
                    if (this->activeSceneIsEarthGlobal() &&
                        this->sceneRenderer->earthGlobeRenderer &&
                        this->sceneRenderer->earthGlobeRenderer->ready()) {
                        this->sceneRenderer->earthGlobeRenderer->draw(
                            shadeCmd, frameIdx, solidW, solidH);
                    }

                    // Tree impostor billboards: opaque cutout quads in the
                    // same color+depth scope. The vertex shader culls
                    // instances inside the per-asset hand-off distance,
                    // where the SDF tree root is unhidden by
                    // updateTreeRealLayer() (same frame, visibility bit
                    // only - no table rebuild). A full-impostor layer
                    // (Render off, Impostor on) is pushed with a near-zero
                    // cull distance, so it covers the near range too.
                    if (this->sceneRenderer->treeImpostorRenderer && !matrixActive) {
                        profiler_.markTop(shadeCmd, frameIdx, 30);
                        this->sceneRenderer->treeImpostorRenderer->draw(
                            this, shadeCmd, frameIdx, getMainDescriptorSet(),
                            effectiveVegetationLodDistance());
                        profiler_.markBottom(shadeCmd, frameIdx, 31);
                    }
                    // Instanced leaf cards for the same trees. Alpha-cutout
                    // opaque cards, same colour+depth scope, drawn after the
                    // billboards so they win the depth tie at the trunk.
                    if (this->sceneRenderer->foliageRenderer && !matrixActive &&
                        !sdfLeavesActive_) {
                        profiler_.markTop(shadeCmd, frameIdx, 28);
                        this->sceneRenderer->foliageRenderer->draw(
                            this, shadeCmd, frameIdx, getMainDescriptorSet());
                        // Alpha-cutout cards write colour + depth. A
                        // timestamp write accepts one stage; colour output
                        // is the last stage of the cutout draw, so the
                        // interval tail is the card fragment output rather
                        // than the next ALL_COMMANDS start mark.
                        profiler_.markBottom(
                            shadeCmd, frameIdx, 29,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
                    }

                    // Droplets: direct SDF ray marching in the same pass
                    // after the opaque geometry (depth test against the
                    // solid depth, no depth write, premultiplied coverage
                    // blend). Reads the state the dispatches above wrote.
                    if (!matrixActive) {
                        VkImageView skyView = this->sceneRenderer->skyRenderer
                            ? this->sceneRenderer->skyRenderer->getSkyView(frameIdx)
                            : VK_NULL_HANDLE;
                        droplets_.draw(this, shadeCmd, frameIdx,
                                       getMainDescriptorSet(), skyView, settings);
                    }

                    profiler_.markBottom(shadeCmd, frameIdx, 11);

                    // Matrix Digital Rain Sphere: background/back shell, glyph
                    // volume and front translucent shell. Recorded after the
                    // generic scene draws so it fully owns the isolated stage.
                    if (matrixActive) {
                        this->sceneRenderer->matrixSphereRenderer->drawScene(
                            shadeCmd, frameIdx, solidW, solidH);
                    }

                    // Debug overlays on top
                    const bool showOctreeDebug = octreeExplorerWidget && octreeExplorerWidget->getShowDebugCubes();
                    if (showOctreeDebug) {
                        std::vector<DebugCubeRenderer::CubeWithColor> widgetCubes;
                        if (octreeExplorerWidget->isVisible()) {
                            const auto& wc = octreeExplorerWidget->getExpandedCubes();
                            widgetCubes.reserve(wc.size());
                            for (const auto& c : wc)
                                widgetCubes.push_back({BoundingBox(c.cube.getMin(), c.cube.getMax()), c.color});
                        }
                        this->sceneRenderer->debugCubeRenderer->renderOverlay(this, shadeCmd, getMainDescriptorSet(), widgetCubes);
                    }

                    vkCmdEndRendering(shadeCmd);
                }

                // Transition solid color+depth to SHADER_READ_ONLY_OPTIMAL so the
                // composite (main CB) and the water pass can sample them after
                // tlSolid is signaled.
                {
                    VkImage solidColorImg = this->sceneRenderer->solidRenderer->getColorImage(frameIdx);
                    VkImage solidDepthImg = this->sceneRenderer->solidRenderer->getDepthImage(frameIdx);
                    uint32_t bc = 0;
                    VkImageMemoryBarrier2 barriers[2]{};

                    if (solidColorImg != VK_NULL_HANDLE) {
                        barriers[bc].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
                        barriers[bc].srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
                        barriers[bc].srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
                        barriers[bc].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_TRANSFER_BIT;
                        barriers[bc].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
                        barriers[bc].oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                        barriers[bc].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                        barriers[bc].image = solidColorImg;
                        barriers[bc].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
                        ++bc;
                    }
                    if (solidDepthImg != VK_NULL_HANDLE) {
                        barriers[bc].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
                        barriers[bc].srcStageMask = VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
                        barriers[bc].srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
                        barriers[bc].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_TRANSFER_BIT;
                        barriers[bc].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
                        barriers[bc].oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
                        barriers[bc].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                        barriers[bc].image = solidDepthImg;
                        barriers[bc].subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
                        ++bc;
                    }
                    if (bc > 0) {
                        VkDependencyInfo dep{};
                        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                        dep.imageMemoryBarrierCount = bc;
                        dep.pImageMemoryBarriers = barriers;
                        vkCmdPipelineBarrier2(shadeCmd, &dep);
                    }
                    if (solidColorImg != VK_NULL_HANDLE)
                        setImageLayoutTracked(solidColorImg, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
                    if (solidDepthImg != VK_NULL_HANDLE)
                        setImageLayoutTracked(solidDepthImg, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
                }

                // Shadow-aware volumetric sunlight pass: runs after the solid
                // depth is in SHADER_READ_ONLY_OPTIMAL and before the solid
                // timeline signal, so the main composite's existing tlSolid
                // wait publishes the volumetric output too.
                if (sceneRenderer->volumetricSunlightRenderer &&
                    sceneRenderer->octreeRaymarchRenderer) {
                    sceneRenderer->volumetricSunlightRenderer->recordPass(
                        shadeCmd, frameIdx, solidW, solidH,
                        getMainDescriptorSet(),
                        *sceneRenderer->octreeRaymarchRenderer);
                }

                // Submit the shading half to the dedicated solid queue. It
                // waits on this frame's traversal timeline (which transitively
                // carries cull/aurora/previous-solid ordering) and signals
                // tlSolid@v for the composite and the next frame's solid read.
                {
                    std::vector<VkSemaphore> shadeWaitSemaphores = {tlSolidTraversal};
                    std::vector<uint64_t> shadeWaitValues = {v};
                    app->submitCommandBufferAsyncToQueue(shadeCmd, app->getSolidQueue(), &tlSolid, shadeWaitSemaphores, false, {}, shadeWaitValues, v, {}, false);
                }
                this->sceneRenderer->setCmdState(&this->sceneRenderer->frameCmdState);
            });
            // Join the solid task before the main (composite) command buffer is recorded
            // and submitted, so semSolid is registered into m_extraWaitSemaphores and the
            // main CB waits on it (mirrors the cull / solid360 sync-join pattern).
            if (asyncSolidFuture.valid())
                asyncSolidFuture.get();
            // Join the sky task so semSky is registered before the solid360 task
            // (which samples the sky image) is submitted.
            if (asyncSkyFuture.valid())
                asyncSkyFuture.get();
        }
        // --- Solid360 360° capture: REMOVED ---
        // The old per-frame 6-face cubemap rasterization (6 culls + 6 raster
        // CBs + join + mip blits) no longer runs; Solid360Renderer and its
        // targets/sync/descriptors were deleted. Water waits tlSolid directly.

        // --- Vegetation pass on its own command buffer (signals semVeg) ---
        // Rendered to its own offscreen color+depth framebuffer (decoupled from
        // the solid pass). Occlusion against solid geometry is resolved at
        // composite time (PostProcessRenderer.frag). Like the other async passes, it
        // uses a dedicated CommandBufferState and signals semVeg (registered so the
        // composite waits on it).
        // H7 + M12 (perf report 27): single veg-pass decision owned by the
        // renderer (VegetationRenderer::beginVegPass over wantDraw +
        // hasDrawContent). hasDrawContent() is main-thread readable, so the
        // outcome is known BEFORE either the veg or the water task is
        // enqueued. Skipped frames enqueue no veg task at all (no CB, no
        // tlVeg signal); both water submits wait tlCull@v instead of tlVeg@v
        // (see the water blocks). tlCull is signaled unconditionally every
        // frame, and skipped frames leave the veg targets stable
        // SHADER_READ_ONLY with the cleared bytes the warmup frames left —
        // exactly what water's reflection lookup expects from an empty
        // meadow. Transitions/warmup always run full; the tlVeg wait is
        // restored automatically on content transitions (vegRun true again).
        // The old main-thread duplicate (vegPrevWantDraw/vegWarmupRuns) is
        // removed; the renderer holds the only transition/warmup state.
        {
            const glm::vec3 vegCamPos = camera.getPosition();
            // vegWantDraw matches the worker's (drawBillboards ||
            // drawImpostors): grassImpostorsEnabled already folds in
            // impostorDistance > 0, and the worker below uses the captured
            // vegImpostorDist snapshot instead of re-reading settings (same
            // capture pattern as the other flags), so the skip condition and
            // the worker's empty branch coincide provably.
            const bool vegWantDraw = vegetationEnabled || grassImpostorsEnabled;
            const float vegImpostorDist = effectiveVegetationLodDistance();
            const bool vegHasContent = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->hasDrawContent() : false;
            const bool vegRun = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->beginVegPass(vegWantDraw, vegHasContent)
                : vegWantDraw;
            if (vegRun) {
            asyncVegFuture = asyncThreadPool.enqueue([this, frameIdx, viewProj, vegetationEnabled, grassImpostorsEnabled, vegCamPos, vegImpostorDist, v]() {
                MyApp* app = this;
                VkCommandBuffer vegCmd = app->beginAsyncTask("vegetation");
                if (vegCmd == VK_NULL_HANDLE) return;
                // Reset the query slots owned by this command buffer (12-13) so
                // the vegetation GPU timestamps start clean. The solid CB owns
                // 8-11, SDF 22-23 and the main CB 16-19; slots 6-7 (depth) and
                // 14-15 (water) are retired.
                profiler_.resetSlot(vegCmd, frameIdx, 12, 2);
                CommandBufferState taskState;
                this->sceneRenderer->setCmdState(&taskState);
                VkImageView vegColorView = sceneRenderer->vegetationRenderer ? sceneRenderer->vegetationRenderer->getVegColorView(frameIdx) : VK_NULL_HANDLE;
                VkImageView vegDepthView = sceneRenderer->vegetationRenderer ? sceneRenderer->vegetationRenderer->getVegDepthView(frameIdx) : VK_NULL_HANDLE;
                if (vegColorView == VK_NULL_HANDLE || vegDepthView == VK_NULL_HANDLE) {
                app->submitCommandBufferAsyncToQueue(vegCmd, app->getVegetationQueue(), &tlVeg,
                    {tlCull}, true, {}, {v}, v, {}, true);
                lastVegSignal = v; // valid consolidation wait target (flicker fix)
                    return;
                }
                // H7 + M12 (perf report 27): no worker-side skip here. The
                // main thread already ran the unified arbiter (vegRun, see
                // above); this task is only enqueued on run frames, so it
                // always records + submits + signals tlVeg@v below. Skipped
                // frames never reach this lambda.
                // Render area must match the vegetation offscreen targets' backing size
                // (which are resized to the swapchain extent in SceneRenderer::onSwapchainResized).
                // Using getWidth()/getHeight() here caused VUID-VkRenderingInfo-pNext-06079 when the
                // window size advanced past the (stale) vegetation offscreen extent.
                const uint32_t w = sceneRenderer->vegetationRenderer ? sceneRenderer->vegetationRenderer->getVegWidth() : getSwapchainExtent().width;
                const uint32_t h = sceneRenderer->vegetationRenderer ? sceneRenderer->vegetationRenderer->getVegHeight() : getSwapchainExtent().height;
                VkImage vegColorImg = sceneRenderer->vegetationRenderer->getVegColorImage(frameIdx);
                VkImage vegDepthImg = sceneRenderer->vegetationRenderer->getVegDepthImage(frameIdx);
                VkImageLayout vegColorOld = sceneRenderer->vegetationRenderer->getVegColorLayout(frameIdx);
                VkImageLayout vegDepthOld = sceneRenderer->vegetationRenderer->getVegDepthLayout(frameIdx);
                app->recordTransitionImageLayoutLayer(vegCmd, vegColorImg, app->getSwapchainImageFormat(), vegColorOld, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 1, 0, 1);
                app->recordTransitionImageLayoutLayer(vegCmd, vegDepthImg, VK_FORMAT_D32_SFLOAT, vegDepthOld, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 1, 0, 1);
                sceneRenderer->vegetationRenderer->setVegColorLayout(frameIdx, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
                sceneRenderer->vegetationRenderer->setVegDepthLayout(frameIdx, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);

                // Blade tufts and/or the captured impostors. The blades own
                // [0, impostorDistance) and the impostors take over beyond.
                const bool drawBillboards = vegetationEnabled;
                const bool drawImpostors = vegImpostorDist > 0.0f &&
                                           (vegetationEnabled || grassImpostorsEnabled);
                profiler_.markTop(vegCmd, frameIdx, 12);
                if ((drawBillboards || drawImpostors) && sceneRenderer->vegetationRenderer) {
                    sceneRenderer->vegetationRenderer->recordReadBarriers(vegCmd);
                    if (drawBillboards) {
                        // Instance 1: depth prepass (no color attachment)
                        RendererUtils::beginDepthOnlyPass(vegCmd, vegDepthView, w, h, 1.0f);
                        sceneRenderer->vegetationRenderer->drawDepth(this, vegCmd, vegCamPos);
                        RendererUtils::endDepthOnlyPass(vegCmd);
                        // Instance 2: color + depth (depth loaded from prepass)
                        VkClearValue vegColorClear{};
                        vegColorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
                        RendererUtils::beginColorDepthPassLoadDepth(vegCmd, vegColorView, vegDepthView,
                                                                    w, h, vegColorClear);
                        sceneRenderer->vegetationRenderer->drawColor(this, vegCmd, vegCamPos,
                                                                     /*drawBillboards=*/true,
                                                                     /*drawImpostors=*/drawImpostors);
                        vkCmdEndRendering(vegCmd);
                    } else {
                        // Grass Raycast impostor-only: one color+depth CLEAR
                        // instance. No billboard depth prepass is needed — the
                        // impostor pipeline writes the captured depth itself
                        // (gl_FragDepth from the captured view depth).
                        VkClearValue vegColorClear{};
                        vegColorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
                        VkClearValue vegDepthClear{};
                        vegDepthClear.depthStencil = {1.0f, 0};
                        RendererUtils::beginColorDepthPass(vegCmd, vegColorView, vegDepthView, w, h,
                                                           vegColorClear, vegDepthClear);
                        sceneRenderer->vegetationRenderer->drawColor(this, vegCmd, vegCamPos,
                                                                     /*drawBillboards=*/false,
                                                                     /*drawImpostors=*/true);
                        vkCmdEndRendering(vegCmd);
                    }
                } else {
                    // Clear the offscreen so the composite sees empty vegetation.
                    VkClearValue vegColorClear{};
                    vegColorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
                    VkClearValue vegDepthClear{};
                    vegDepthClear.depthStencil = {1.0f, 0};
                    RendererUtils::beginColorDepthPass(vegCmd, vegColorView, vegDepthView, w, h,
                                                       vegColorClear, vegDepthClear);
                    vkCmdEndRendering(vegCmd);
                }

                // Transition back to SHADER_READ_ONLY for the composite.
                app->recordTransitionImageLayoutLayer(vegCmd, vegColorImg, app->getSwapchainImageFormat(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
                app->recordTransitionImageLayoutLayer(vegCmd, vegDepthImg, VK_FORMAT_D32_SFLOAT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
                sceneRenderer->vegetationRenderer->setVegColorLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                sceneRenderer->vegetationRenderer->setVegDepthLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

                profiler_.markBottom(vegCmd, frameIdx, 13);

                // Run on the dedicated vegetation queue (separate from graphicsQueue) so it
                // parallelizes with the solid pass. Wait on the cull task's GPU-written
                // vegetation instance/indirect buffers (tlCull@v) so they are visible
                // before the veg pass reads them. The wait provides the cross-queue
                // (graphics→vegetation) memory dependency, and being the same queue
                // family no ownership transfer is required.
                app->submitCommandBufferAsyncToQueue(vegCmd, app->getVegetationQueue(), &tlVeg,
                    {tlCull}, true, {}, {v}, v, {}, true);
                // Publish the value the consolidation copy must wait on
                // (flicker fix). Worker-thread write; the frame thread reads
                // it only after joining this future.
                lastVegSignal = v;
            });
            } // if (vegRun): skipped frames enqueue nothing (H7, report 27)
        }

        // --- Mesh bounding boxes on its own command buffer (signals semBbox) ---
        // Renders to its own offscreen color+depth framebuffer (decoupled from the
        // solid pass) so it runs in parallel with the solid/vegetation shading on the
        // dedicated bboxQueue. Depends on the cull task's bbox compact/count buffers
        // (written by the terrain IR's IndirectRenderer.comp), so it waits on its own
        // cull-result semaphore (semCullBbox). When the overlay is disabled it only
        // clears the offscreen so the composite shows no bounding boxes.
        {
            const bool bboxEnabled = settings.showBoundingBoxes;
            asyncBboxFuture = asyncThreadPool.enqueue([this, frameIdx, bboxEnabled, v]() {
                // C3: same steady-state elision as the SDF task above.
                const bool bboxTransition = (bboxEnabled != bboxPrevEnabled_);
                bboxPrevEnabled_ = bboxEnabled;
                if (!bboxEnabled && !bboxTransition && bboxWarmupRuns_ >= 3) return;
                ++bboxWarmupRuns_;
                MyApp* app = this;
                VkCommandBuffer bboxCmd = app->beginAsyncTask("bbox");
                if (bboxCmd == VK_NULL_HANDLE) return;
                CommandBufferState taskState;
                this->sceneRenderer->setCmdState(&taskState);
                if (this->sceneRenderer->boundingBoxRenderer) {
                    this->sceneRenderer->boundingBoxRenderer->renderToOffscreen(this, bboxCmd, app->getMainDescriptorSet(), frameIdx, bboxEnabled);
                }
                // Wait on semCullBbox (own binary semaphore, distinct from the main
                // CB's semMainCull) so the cull task's GPU-written bbox buffers are
                // visible before the bbox pass reads them; signal semBbox for the composite.
                app->submitCommandBufferAsyncToQueue(bboxCmd, app->getBoundingBoxQueue(), &tlBbox, {tlCull}, true, {}, {v}, v, {}, true);
            });
        }

        // --- SDF debug cubes + generic SDF volumes (fire/grass) on one CB
        // (signals tlSdf) ---
        // Both passes render to their own offscreens on the dedicated
        // sdfQueue. Debug cubes depend on the cull task's SDF buffers
        // (tlCull); the generic SdfRenderer is self-contained (own grid
        // upload) and shares the same submit so only one tlSdf signal is
        // needed.
        {
            const bool sdfEnabled = settings.showSDFDebug;
            // M11 (report 25): content-gated SDF submit, mirroring the
            // report-22 SDF-task/bbox elision. An idle SDF frame (debug cubes
            // off, no generic containers, ray-march gate off) records only
            // clears, so past warmup and toggle transitions the task is not
            // even enqueued: no draw, no depth-preload copy, no
            // submit/signal. Skipped frames register no tlSdf value and the
            // composite only waits on registered timelines, so the DAG is
            // unchanged. Target layouts stay stable: the last recorded frame
            // left them cleared + SHADER_READ_ONLY.
            // NOTE: getContainerCount() is read lock-free (one frame stale at
            // most); a stale zero only delays newly-appeared content by one
            // frame, never a validation error.
            const bool sdfHasContent = this->sceneRenderer && this->sceneRenderer->sdfRenderer &&
                this->sceneRenderer->sdfRenderer->getContainerCount() > 0;
            const bool sdfIdle = !sdfEnabled && !sdfHasContent && !settings.rayMarchingEnabled;
            const bool sdfTransition = (sdfIdle != sdfPrevIdle_);
            sdfPrevIdle_ = sdfIdle;
            const bool sdfSkipSubmit = sdfIdle && !sdfTransition && sdfWarmupRuns_ >= 3;
            if (!sdfSkipSubmit) {
            if (sdfWarmupRuns_ < 3) ++sdfWarmupRuns_;
            const float sdfFrameTime =
                this->mainTime * (this->raymarchWidget
                                      ? this->raymarchWidget->timeScale : 1.0f);
            asyncSdfFuture = asyncThreadPool.enqueue([this, frameIdx, sdfEnabled,
                                                      sdfFrameTime, v]() {
                // SDF fire is always on, so the task runs every frame it is
                // enqueued (no steady-state elision inside the task: the same
                // CB carries the fire render when content exists).
                // The debug-cubes pass is gated by sdfEnabled internally.
                MyApp* app = this;
                auto tSdf = std::chrono::high_resolution_clock::now();
                VkCommandBuffer sdfCmd = app->beginAsyncTask("sdf");
                if (sdfCmd == VK_NULL_HANDLE) return;
                // Reset the query slots owned by this command buffer (22-23) so
                // the SDF engine GPU timestamps start clean. The solid CB owns
                // 8-11, vegetation 12-13 and the main CB 16-19; slots 6-7
                // (depth) and 14-15 (water) are retired.
                profiler_.resetSlot(sdfCmd, frameIdx, 22, 2);
                CommandBufferState taskState;
                this->sceneRenderer->setCmdState(&taskState);
                if (this->sceneRenderer->debugSDFRenderer) {
                    this->sceneRenderer->debugSDFRenderer->render(this, sdfCmd, app->getMainDescriptorSet(), frameIdx, sdfEnabled);
                }
                // Generic SDF volume (fire/grass): GPU-procedural animation
                // needs no CPU scene edits; just stream the time uniform per
                // frame. The scene slot + depth bindings were already
                // prepared on the main thread; prepareCull here only records
                // the HOST->shader barriers for this CB.
                if (this->sceneRenderer->sdfRenderer) {
                    this->sceneRenderer->sdfRenderer->setFrame(frameIdx);
                    this->sceneRenderer->sdfRenderer->updateParams(
                        sdfFrameTime, frameIdx);
                    // SDF engine GPU interval (slots 22-23): the host->shader
                    // barriers + the ray-march pass.
                    profiler_.markTop(sdfCmd, frameIdx, 22);
                    this->sceneRenderer->sdfRenderer->prepareCull(sdfCmd);
                    this->sceneRenderer->sdfRenderer->render(this, sdfCmd, app->getMainDescriptorSet(), frameIdx, true);
                    profiler_.markBottom(sdfCmd, frameIdx, 23);
                }
                // Wait on tlCull (cull buffers) and tlSolid (solid depth);
                // signal tlSdf for the composite. There is no raster water
                // pass, so tlWater is never signaled or waited on.
                std::vector<VkSemaphore> sdfWaitSemaphores = {tlCull, tlSolid};
                std::vector<uint64_t> sdfWaitValues = {v, v};
                app->submitCommandBufferAsyncToQueue(sdfCmd, app->getSdfQueue(), &tlSdf,
                    sdfWaitSemaphores, true, {}, sdfWaitValues, v, {}, true);
                this->profiler_.times().sdfCpu = std::chrono::duration<float, std::milli>(
                    std::chrono::high_resolution_clock::now() - tSdf).count();
            });
            } // !sdfSkipSubmit (M11 elision: no CB, no tlSdf signal)
        }
        // Wait for the vegetation async task (same rationale as above: keeps its
        // signal semaphore valid and avoids concurrent descriptor-set binds on
        // the shared renderers).
        if (asyncVegFuture.valid()) {
            try {
                asyncVegFuture.get();
            } catch (const std::exception &e) {
                std::cerr << "[Async] vegetation task failed, skipping vegetation pass this frame: " << e.what() << std::endl;
            } catch (...) {
                std::cerr << "[Async] vegetation task failed with unknown error, skipping vegetation pass this frame" << std::endl;
            }
        }
        if (asyncSdfFuture.valid()) {
            try {
                asyncSdfFuture.get();
            } catch (const std::exception &e) {
                std::cerr << "[Async] sdf task failed, skipping SDF pass this frame: " << e.what() << std::endl;
            } catch (...) {
                std::cerr << "[Async] sdf task failed with unknown error, skipping SDF pass this frame" << std::endl;
            }
        }
        if (asyncBboxFuture.valid()) {
            try {
                asyncBboxFuture.get();
            } catch (const std::exception &e) {
                std::cerr << "[Async] bbox task failed, skipping bounding-box pass this frame: " << e.what() << std::endl;
            } catch (...) {
                std::cerr << "[Async] bbox task failed with unknown error, skipping bounding-box pass this frame" << std::endl;
            }
        }
        // Restore the per-frame state for the main CB's continued recording.
        this->sceneRenderer->setCmdState(&this->sceneRenderer->frameCmdState);

        // ── Video layer pass (Solid -> Video) ──
        // Recorded on the main command buffer: the submit already waits on all
        // async passes and on the video-array uploads (extra wait semaphores),
        // so the composite sees current frames and no upload writes the array
        // while this pass samples it.
        if (sceneRenderer && sceneRenderer->videoRenderer) {
            // Every video shape is an analytic-SDF true-displacement surface.
            // Forward the active Test-scene shape, material/slot and its
            // centre/extent so VideoRenderer can intersect it in this pass.
            VideoRenderer::VideoTestShapeKind videoTestKind =
                VideoRenderer::VideoTestShapeKind::None;
            int videoTestSlot = -1;      // logical slot (material index selection)
            int videoTestLayer = -1;     // physical upload-ring layer the shape samples
            int videoTestMaterial = -1;
            glm::vec3 videoTestCenter(0.0f);
            float videoTestExtent = 40.0f;
            if (sceneManager_ && videoTextureService) {
                const scene::SceneType* activeType = sceneManager_->activeType();
                if (activeType && activeType->id == scene::kTestType) {
                    const TestShape shape = sceneManager_->activeTab().testShape();
                    if (shape >= TestShape::VideoSphere1 &&
                        shape <= TestShape::VideoSphere3) {
                        videoTestSlot = static_cast<int>(shape) -
                                        static_cast<int>(TestShape::VideoSphere1);
                        videoTestKind = VideoRenderer::VideoTestShapeKind::Sphere;
                        videoTestMaterial = videoTestMaterialIndex + videoTestSlot;
                    } else if (shape >= TestShape::VideoCube1 &&
                               shape <= TestShape::VideoCube3) {
                        videoTestSlot = static_cast<int>(shape) -
                                        static_cast<int>(TestShape::VideoCube1);
                        videoTestKind = VideoRenderer::VideoTestShapeKind::Cube;
                        videoTestMaterial = videoTestMaterialIndex + videoTestSlot;
                    } else if (shape == TestShape::VideoCube &&
                               videoCubeMaterialIndex >= 0) {
                        // The original demo cube keeps its Screen-blended
                        // material, video slot 0 and 128 m catalogue box; it is
                        // now intersected as a displaced box SDF instead of the
                        // retired raster path.
                        videoTestKind = VideoRenderer::VideoTestShapeKind::Cube;
                        videoTestSlot = 0;
                        videoTestMaterial = videoCubeMaterialIndex;
                        videoTestExtent = 64.0f;
                    }
                }
            }
            // R7: the service only decodes/uploads while a video shape is on
            // screen. Main/Lisbon (no video shape) therefore stop all video
            // work; a Test video shape starts a fresh request for the current
            // clock. Pausing is handled inside the service and is orthogonal.
            if (videoTextureService) {
                videoTextureService->setVisible(
                    videoTestKind != VideoRenderer::VideoTestShapeKind::None);
            }
            // R8: the material stays on the logical slot, but the shape samples
            // the physical upload-ring layer published by the most recently
            // completed upload (the base layer before the first upload). The
            // SDF shaders take it as push-constant params.x, so the shader and
            // material ABI are unchanged.
            if (videoTextureService && videoTestSlot >= 0) {
                videoTestLayer = static_cast<int>(videoTextureService->sampleLayer(
                    static_cast<uint32_t>(videoTestSlot)));
            }
            sceneRenderer->videoRenderer->setTestShape(
                videoTestKind, videoTestMaterial, videoTestLayer,
                videoTestCenter, videoTestExtent);

            // Video pass interval (20/21): owned by the main command buffer and
            // reset here exactly once per frame. R2: with no active shape the
            // full-resolution clear, the target transitions and the draw are
            // skipped entirely (nothing would be written and the composite
            // binds VideoRenderer::dummyColorView()), so the interval only
            // resets its queries and writes no timestamp; readback then reports
            // video=0 instead of the last frame that had a shape.
            profiler_.resetSlot(commandBuffer, frameIdx, 20, 2);
            if (sceneRenderer->videoRenderer->hasActiveShape()) {
                profiler_.markTop(commandBuffer, frameIdx, 20);
                sceneRenderer->videoRenderer->draw(commandBuffer, this, frameIdx,
                                                   getMainDescriptorSet());
                profiler_.markBottom(commandBuffer, frameIdx, 21);
            }
        }

        profiler_.times().cpuRecordBarrier = cpuRecordMsSince(cpuRecordBarrierT0);
        profiler_.times().cpuRecord = std::chrono::duration<float, std::milli>(
            std::chrono::high_resolution_clock::now() - cpuRecordT0).count();
    }

    blender_export::Extras collectBlenderExportExtras() {
        blender_export::Extras extras;
        if (!sceneRenderer || !sceneRenderer->sdfRenderer) return extras;
        const sdf_gpu::SdfScene& scene = sceneRenderer->sdfRenderer->exportScene();
        extras.sdfDefinitions.reserve(scene.definitions().size());
        for (const SdfDefinition& d : scene.definitions()) {
            extras.sdfDefinitions.push_back(
                {static_cast<uint32_t>(d.prim), d.params0, d.params1});
        }
        extras.sdfMaterials.reserve(scene.materials().size());
        for (const SdfMaterial& m : scene.materials()) {
            extras.sdfMaterials.push_back({m.baseColor, m.emission, m.emissionIntensity,
                                           m.roughness, m.metallic, m.opacity,
                                           m.textureLayer, m.textureTiling});
        }
        extras.sdfInstances.reserve(scene.instances().size());
        for (const SdfInstance& i : scene.instances()) {
            extras.sdfInstances.push_back({i.position, i.rotation, i.scale, i.heightScale,
                                           i.radiusScale, i.intensity, i.seed,
                                           i.defIdx, i.matIdx});
        }
        return extras;
    }

    void startBlenderExport(const std::string& path) {
        // S2: the export walks the octree without a long-held tree lock; do not
        // start it while the content worker is mutating the tree or while the
        // chunk dispatch is still reading it.
        if (sceneContentLoading() ||
            contentStreaming_.load(std::memory_order_acquire)) {
            std::cout << "[MyApp] Blender export ignored while content is loading\n";
            return;
        }
        if (!world || useRemote) {
            // Same guard as Save Scene: exporting the empty local scene while
            // rendering a remote one would write the wrong data.
            std::cerr << "[MyApp] Blender export ignored in remote mode\n";
            return;
        }
        blender_export::Options options;
        options.outputPath = path;
        if (sceneRenderer && sceneRenderer->vegetationRenderer) {
            options.billboardCount = sceneRenderer->vegetationRenderer->billboardCount;
            options.billboardScale = sceneRenderer->vegetationRenderer->billboardScale;
        }
        if (lighting::DirectionalLight* sun = activeDirectionalLight()) {
            options.lightDirection = sun->getDirection();
        }
        // Carry the live engine view into the Blender scene: the generated
        // camera starts exactly where the app camera is looking.
        options.haveCamera = true;
        options.cameraPosition = camera.getPosition();
        options.cameraTarget = camera.getPosition() + camera.getForward() * 2048.0f;
        options.cameraFovYDegrees = camera.getFovYDegrees();
        const blender_export::Extras extras = collectBlenderExportExtras();
        blenderExport_.start(world->scene(), std::move(options), extras);
    }

    void pollBlenderExport() {
        blenderExport_.poll();
    }

    void renderImGui() override {
        static char sceneFolderBuf[512] = {};
        static const bool sceneFolderInitialized = [] {
            const std::string path = SettingsDocument::loadActive()
                .defaultDocumentPath(SettingsDocumentKind::Scene);
            std::snprintf(sceneFolderBuf, sizeof(sceneFolderBuf), "%s",
                          path.c_str());
            return true;
        }();
        (void)sceneFolderInitialized;

        // VULKAN_HIDE_UI=1: skip the widget/menu UI entirely (headless captures
        // for diagnostics: the ImGui windows otherwise cover the 3D view).
        static const bool hideUi = std::getenv("VULKAN_HIDE_UI") != nullptr;
        if (hideUi) return;
        // VULKAN_HIDE_WIDGETS=1 keeps the menu/tab bar and tiled scene windows
        // but hides the floating editor panels (including the Profiling/Stats
        // widgets) for window-workspace captures.
        static const bool hideWidgets =
            std::getenv("VULKAN_HIDE_WIDGETS") != nullptr;

        // Profiling is a normal Panels-menu widget now; keep the GPU
        // profiler master aligned with its visibility. Headless
        // HIDE_UI/HIDE_WIDGETS runs skip this so benchmarks keep timing.
        if (!hideWidgets && profilingWidget)
            profilingEnabled = profilingWidget->isVisible();

        // S2: while the content worker owns the octree, structural scene
        // commands are disabled and the explorer is suppressed. While chunks
        // are still streaming, structural commands stay disabled too (a new
        // build would have to join the dispatch threads on the main thread).
        // The rest of the UI (camera, settings, textures) stays interactive.
        const bool contentTreeLocked = sceneContentLoading();
        const bool contentBusy = sceneContentBusy();

        // Keep the tree editor in sync with the active tab every frame. The
        // editor only fires a build after the user stops editing, and
        // SceneManager coalesces requests that arrive while one is running.
        if (treeWidget && sceneManager_) {
            const bool testScene = sceneManager_ &&
                                   sceneTestShapePicker(sceneManager_->activeTab());
            const bool treeActive = testScene &&
                isTreeShape(sceneManager_->activeTab().testShape());
            treeWidget->setSceneActive(testScene);
            treeWidget->setTreeActive(treeActive);
            treeWidget->setBusy(sceneContentLoading());
            if (testScene) {
                treeWidget->setPreset(treePresetForShape(
                    sceneManager_->activeTab().testShape()));
            }
        }

        // Keep the Open World terrain panel synchronized with the active tab
        // and available only while the actual active scene type is Open World.
        if (openWorldTerrainWidget) syncOpenWorldTerrainWidget(false);

        // VULKAN_HIDE_UI also hides the menu bar for clean scene captures.
        static const bool hideUiMenu = std::getenv("VULKAN_HIDE_UI") != nullptr;
        if (!hideUiMenu && ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::BeginMenu("New Scene Tab",
                                     !contentBusy && !useRemote)) {
                    if (ImGui::MenuItem("Empty Tab"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kEmptyType, scene::LoadOptions{}, false));
                    if (ImGui::BeginMenu("Procedural Worlds")) {
                        if (ImGui::MenuItem("Main Scene"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kMainType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("Open World"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kOpenWorldType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("Dynamic Materials"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kDynamicMaterialsType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("Lisbon"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kLisbonType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("Madeira"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kMadeiraType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("Desert"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kDesertType, scene::LoadOptions{}, true));
                        ImGui::EndMenu();
                    }
                    if (ImGui::BeginMenu("Civilization Labs")) {
                        if (ImGui::MenuItem("Architecture Lab"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kArchitectureLabType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("Religious Architecture Lab"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kReligiousArchitectureLabType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("Historical Gardens Lab"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kGardenLabType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("Historical Agriculture Lab"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kAgricultureLabType, scene::LoadOptions{}, true));
                        ImGui::EndMenu();
                    }
                    if (ImGui::BeginMenu("Test & Tools")) {
                        if (ImGui::MenuItem("Test Shape")) {
                            scene::LoadOptions options;
                            options.testShape = selectedTestShape_;
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kTestType, options, true));
                        }
                        if (ImGui::MenuItem("Music Scene"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kMusicType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("Lighting Test"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kLightingTestType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("SDF Materials"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kSdfMaterialTestType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("Procedural Texture Lab")) {
                            scene::LoadOptions options;
                            options.labViewer = labState_.viewer;
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kProceduralTextureLabType, options, true));
                        }
                        if (ImGui::MenuItem("Surface Effects Lab"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kSurfaceEffectsLabType, scene::LoadOptions{}, true));
                        if (ImGui::MenuItem("Vehicle Lab"))
                            commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kVehicleLabType, scene::LoadOptions{}, true));
                        ImGui::EndMenu();
                    }
                    ImGui::Separator();
                    if (ImGui::MenuItem("Close Current Tab", nullptr, false,
                                        sceneManager_ && sceneManager_->tabCount() > 1))
                        commandManager.queue(std::make_shared<CloseSceneTabCommand>(
                            sceneManager_->activeIndex()));
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("Generate Scene",
                                     !contentBusy && !useRemote)) {
                    if (ImGui::BeginMenu("Procedural Worlds")) {
                        if (ImGui::MenuItem("Main Scene"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kMainType, scene::LoadOptions{}));
                        if (ImGui::MenuItem("Open World"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kOpenWorldType, scene::LoadOptions{}));
                        if (ImGui::MenuItem("Dynamic Materials"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kDynamicMaterialsType, scene::LoadOptions{}));
                        if (ImGui::MenuItem("Lisbon"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kLisbonType, scene::LoadOptions{}));
                        if (ImGui::MenuItem("Madeira"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kMadeiraType, scene::LoadOptions{}));
                        if (ImGui::MenuItem("Desert"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kDesertType, scene::LoadOptions{}));
                        ImGui::EndMenu();
                    }
                    if (ImGui::BeginMenu("Civilization Labs")) {
                        if (ImGui::MenuItem("Architecture Lab"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kArchitectureLabType, scene::LoadOptions{}));
                        if (ImGui::MenuItem("Religious Architecture Lab"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kReligiousArchitectureLabType, scene::LoadOptions{}));
                        if (ImGui::MenuItem("Historical Gardens Lab"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kGardenLabType, scene::LoadOptions{}));
                        if (ImGui::MenuItem("Historical Agriculture Lab"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kAgricultureLabType, scene::LoadOptions{}));
                        ImGui::EndMenu();
                    }
                    if (ImGui::BeginMenu("Test & Tools")) {
                        if (ImGui::MenuItem("Test Shape")) {
                            scene::LoadOptions options;
                            options.testShape = selectedTestShape_;
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kTestType, options));
                        }
                        if (ImGui::MenuItem("Music Scene"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kMusicType, scene::LoadOptions{}));
                        if (ImGui::MenuItem("Lighting Test"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kLightingTestType, scene::LoadOptions{}));
                        if (ImGui::MenuItem("SDF Materials"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kSdfMaterialTestType, scene::LoadOptions{}));
                        if (ImGui::MenuItem("Procedural Texture Lab")) {
                            scene::LoadOptions options;
                            options.labViewer = labState_.viewer;
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kProceduralTextureLabType, options));
                        }
                        if (ImGui::MenuItem("Surface Effects Lab"))
                            commandManager.queue(std::make_shared<GenerateSceneCommand>(scene::kSurfaceEffectsLabType, scene::LoadOptions{}));
                        ImGui::EndMenu();
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("Scene File", !contentBusy)) {
                    if (ImGui::MenuItem("Save Scene..."))
                        scenePicker_.open(sceneFolderBuf, true, "Mode: Save");
                    if (ImGui::MenuItem("Load Scene..."))
                        scenePicker_.open(sceneFolderBuf, false, "Mode: Load");
                    if (ImGui::MenuItem("Run Scene Action"))
                        action();
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("Export", !contentBusy)) {
                    if (ImGui::MenuItem("Export to Blender (.blend)..."))
                        blenderPicker_.open(blenderExportBuf_, true, "Mode: Export");
                    ImGui::EndMenu();
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Exit"))
                    commandManager.queue(std::make_shared<CloseWindowCommand>());
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Environment")) {
                if (ImGui::BeginMenu("Weather", weatherWidget != nullptr)) {
                    for (int i = 0; i < static_cast<int>(WeatherPage::Count); ++i) {
                        const WeatherPage page = static_cast<WeatherPage>(i);
                        this->beginWeatherPageMenuItem(page);
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("Lighting", weatherWidget != nullptr)) {
                    if (ImGui::MenuItem("Scene Lights"))
                        this->openWeatherPage(WeatherPage::Lights);
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("Atmosphere", weatherWidget != nullptr)) {
                    if (ImGui::MenuItem("Sky & Atmosphere"))
                        this->openWeatherPage(WeatherPage::Sky);
                    if (ImGui::MenuItem("Atmosphere & Fog"))
                        this->openWeatherPage(WeatherPage::Atmosphere);
                    if (ImGui::MenuItem("Atmospheric SDF"))
                        this->openWeatherPage(WeatherPage::AtmosphericSdf);
                    if (ImGui::MenuItem("Volumetric Lighting",
                                        nullptr,
                                        volumetricLightingWidget &&
                                            volumetricLightingWidget->isVisible())) {
                        if (volumetricLightingWidget)
                            volumetricLightingWidget->show();
                    }
                    if (ImGui::MenuItem("Aurora"))
                        this->openWeatherPage(WeatherPage::Aurora);
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("Water & Wind", weatherWidget != nullptr)) {
                    if (ImGui::MenuItem("Water"))
                        this->openWeatherPage(WeatherPage::Water);
                    if (ImGui::MenuItem("Wind"))
                        this->openWeatherPage(WeatherPage::Wind);
                    if (ImGui::MenuItem("Wind Trails"))
                        this->openWeatherPage(WeatherPage::WindTrails);
                    ImGui::EndMenu();
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("View")) {
                if (ImGui::BeginMenu("Scene Windows")) {
                    if (ImGui::MenuItem("Open Active Scene in Window")) {
                        openSceneWindow(activeSceneTab());
                    }
                    if (ImGui::MenuItem("Tile All Scenes")) {
                        tileAllSceneWindows();
                    }
                    const bool windowsOpen = !sceneWindowLayout_.empty();
                    const bool hasMaximized = sceneWindowLayout_.maximized() != nullptr;
                    if (ImGui::MenuItem("Maximize Focused Scene", nullptr, false, windowsOpen)) {
                        sceneWindowLayout_.maximize(sceneWindowLayout_.focused());
                    }
                    if (ImGui::MenuItem("Restore Window Layout", nullptr, false, hasMaximized)) {
                        sceneWindowLayout_.maximize(nullptr);
                    }
                    if (ImGui::MenuItem("Minimize Focused Scene", nullptr, false, windowsOpen)) {
                        minimizeSceneWindow(sceneWindowLayout_.focused());
                    }
                    if (ImGui::MenuItem("Close All Scene Windows", nullptr, false, windowsOpen)) {
                        closeAllSceneWindows();
                    }
                    ImGui::Separator();
                    if (ImGui::BeginMenu("Switch Scene", sceneManager_ != nullptr)) {
                        for (size_t i = 0; i < sceneManager_->tabCount(); ++i) {
                            const scene::SceneTab* tab = sceneManager_->tabAt(i);
                            if (!tab) continue;
                            char label[160];
                            std::snprintf(label, sizeof(label), "%s##sceneMenu%zu",
                                          tab->name().c_str(), i);
                            const bool open = sceneWindowLayout_.contains(tab);
                            if (ImGui::MenuItem(label, nullptr, open)) {
                                if (open) {
                                    sceneWindowLayout_.focus(tab);
                                    if (i != sceneManager_->activeIndex())
                                        commandManager.queue(std::make_shared<SwitchSceneTabCommand>(i));
                                } else {
                                    openSceneWindow(tab);
                                }
                            }
                        }
                        ImGui::EndMenu();
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("Interface")) {
                    if (ImGui::BeginMenu("Editor Theme")) {
                        const bool futuristic =
                            settings.uiTheme == Settings::UiTheme::Futuristic;
                        if (ImGui::MenuItem("Futuristic", nullptr, futuristic)) {
                            commandManager.queue(std::make_shared<SetUiThemeCommand>(
                                Settings::UiTheme::Futuristic));
                        }
                        if (ImGui::MenuItem("Classic", nullptr, !futuristic)) {
                            commandManager.queue(std::make_shared<SetUiThemeCommand>(
                                Settings::UiTheme::Classic));
                        }
                        ImGui::EndMenu();
                    }
                    if (ImGui::MenuItem("Fullscreen", "F11", isFullscreen)) {
                        commandManager.queue(std::make_shared<ToggleFullscreenCommand>());
                    }
                    if (ImGui::MenuItem("Show ImGui Demo", nullptr, imguiShowDemo)) {
                        imguiShowDemo = !imguiShowDemo;
                    }
                    ImGui::EndMenu();
                }
                ImGui::EndMenu();
            }
            widgetManager.renderMenu();

            // Controller status in a single right-aligned top-bar line:
            // keyboard always, gamepad and Wiimote when connected.
            {
                std::string status;
                status.reserve(224);
                // Framerate (ms) sits at the left of the right-aligned
                // controller status block, immediately before the CAM/BRU
                // context readouts.
                const float topBarFps = profiler_.times().fps;
                char fpsText[64];
                if (std::isfinite(topBarFps) && topBarFps > 0.0f) {
                    std::snprintf(fpsText, sizeof(fpsText), "%.1f FPS  |  %.2f ms",
                                  static_cast<double>(topBarFps),
                                  static_cast<double>(1000.0f / topBarFps));
                } else {
                    std::snprintf(fpsText, sizeof(fpsText), "-- FPS  |  -- ms");
                }
                status = fpsText;
                auto appendController = [&status](const char* name,
                                                  const ControllerContext& ctx) {
                    if (!status.empty()) status += "  |  ";
                    status += name;
                    status += ' ';
                    status += ctx.activeCategory() == PageCategory::CAMERA ? "CAM" : "BRU";
                    status += ": ";
                    status += ctx.activeSubpageName();
                };
                appendController("Keyboard", controllerManager.keyboardContext);
                bool gamepadConnected = false;
                for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid) {
                    if (glfwJoystickIsGamepad(jid)) { gamepadConnected = true; break; }
                }
                if (gamepadConnected)
                    appendController("Gamepad", controllerManager.gamepadContext);
                if (nunchukPublisher.isConnected())
                    appendController("Wiimote", controllerManager.wiimoteContext);

                ImGui::SameLine();
                const float statusWidth = ImGui::CalcTextSize(status.c_str()).x;
                const float targetX = ImGui::GetWindowWidth() - statusWidth -
                                      ImGui::GetStyle().WindowPadding.x - 4.0f;
                if (targetX > ImGui::GetCursorPosX() + ImGui::GetStyle().ItemSpacing.x)
                    ImGui::SetCursorPosX(targetX);
                ImGui::TextUnformatted(status.c_str());
            }
            ImGui::EndMainMenuBar();

            // Scene tab bar: a compact strip directly under the main menu.
            // Selecting a tab only records a request; SceneManager performs
            // the actual switch after present. In tiled window mode the scene
            // titles already live in the pane headers, so the strip is hidden
            // and the tiles take the space under the menu bar.
            static float sceneTabBarHeight = 0.0f;
            if (sceneWindowLayout_.empty()) {
                const ImGuiWindowFlags tabFlags =
                    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground |
                    ImGuiWindowFlags_NoFocusOnAppearing;
                ImGui::SetNextWindowPos(ImVec2(0.0f, ImGui::GetFrameHeight()));
                ImGui::SetNextWindowSize(ImVec2(ImGui::GetIO().DisplaySize.x, 0.0f));
                ImGui::Begin("##SceneTabBar", nullptr, tabFlags);
                const size_t tabCount = sceneManager_ ? sceneManager_->tabCount() : 0;
                const size_t activeTab =
                    sceneManager_ ? sceneManager_->activeIndex() : 0;
                if (ImGui::BeginTabBar("##SceneTabs",
                                       ImGuiTabBarFlags_Reorderable |
                                       ImGuiTabBarFlags_AutoSelectNewTabs)) {
                    for (size_t i = 0; i < tabCount; ++i) {
                        const scene::SceneTab* tab = sceneManager_->tabAt(i);
                        if (!tab) continue;
                        char label[128];
                        std::snprintf(label, sizeof(label), "%s###sceneTab%zu",
                                      tab->name().c_str(), i);
                        const bool forceSelect = (i == activeTab &&
                                                  i != uiActiveTab_);
                        bool open = true;
                        const ImGuiTabItemFlags itemFlags =
                            forceSelect ? ImGuiTabItemFlags_SetSelected : 0;
                        const bool selected =
                            ImGui::BeginTabItem(label, &open, itemFlags);
                        const bool clicked = ImGui::IsItemClicked();
                        if (selected) {
                            uiActiveTab_ = i;
                            ImGui::EndTabItem();
                        }
                        // Only a real mouse press may request a scene switch.
                        // ImGui's selected tab lags SceneManager::activeIndex_
                        // during programmatic switches (new tab, menu/agent
                        // switch); echoing BeginTabItem's selection back as a
                        // SwitchSceneTabCommand makes two tabs ping-pong every
                        // frame and discards the active scene's raymarch table.
                        if (clicked && open && i != activeTab) {
                            // In window mode the tab bar is the scene switcher:
                            // selecting a minimized scene reopens its tiled pane.
                            // Selecting an already-open pane only focuses the
                            // layout; the active scene follows clicks inside the
                            // pane, so the tab bar cannot fight the workspace.
                            if (!sceneWindowLayout_.empty()) {
                                if (sceneWindowLayout_.contains(tab)) {
                                    sceneWindowLayout_.focus(tab);
                                    commandManager.queue(std::make_shared<SwitchSceneTabCommand>(i));
                                } else {
                                    openSceneWindow(tab);
                                }
                            } else {
                                commandManager.queue(std::make_shared<SwitchSceneTabCommand>(i));
                            }
                        } else if (selected && !sceneWindowLayout_.empty() &&
                                   sceneWindowLayout_.contains(tab)) {
                            sceneWindowLayout_.focus(tab);
                        }
                        if (!open) {
                            if (sceneWindowLayout_.contains(tab))
                                minimizeSceneWindow(tab);
                            commandManager.queue(std::make_shared<CloseSceneTabCommand>(i));
                        }
                    }
                    if (ImGui::TabItemButton("+", ImGuiTabItemFlags_Trailing))
                        ImGui::OpenPopup("NewSceneTabPopup");
                    ImGui::EndTabBar();
                }
                if (ImGui::BeginPopup("NewSceneTabPopup")) {
                    if (ImGui::MenuItem("Empty Tab"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kEmptyType, scene::LoadOptions{}, false));
                    if (ImGui::MenuItem("Main Scene"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kMainType, scene::LoadOptions{}, true));
                    if (ImGui::MenuItem("Open World"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kOpenWorldType, scene::LoadOptions{}, true));
                    if (ImGui::MenuItem("Dynamic Materials"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kDynamicMaterialsType, scene::LoadOptions{}, true));
                    if (ImGui::MenuItem("Lisbon"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kLisbonType, scene::LoadOptions{}, true));
                    if (ImGui::MenuItem("Madeira"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kMadeiraType, scene::LoadOptions{}, true));
                    if (ImGui::MenuItem("Desert"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kDesertType, scene::LoadOptions{}, true));
                    if (ImGui::MenuItem("Test Shape")) {
                        scene::LoadOptions options;
                        options.testShape = selectedTestShape_;
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kTestType, options, true));
                    }
                    if (ImGui::MenuItem("Music Scene"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kMusicType, scene::LoadOptions{}, true));
                    if (ImGui::MenuItem("Lighting Test"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kLightingTestType, scene::LoadOptions{}, true));
                    if (ImGui::MenuItem("SDF Materials"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kSdfMaterialTestType, scene::LoadOptions{}, true));
                    if (ImGui::MenuItem("Procedural Texture Lab")) {
                        scene::LoadOptions options;
                        options.labViewer = labState_.viewer;
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kProceduralTextureLabType, options, true));
                    }
                    if (ImGui::MenuItem("Surface Effects Lab"))
                        commandManager.queue(std::make_shared<OpenSceneTabCommand>(scene::kSurfaceEffectsLabType, scene::LoadOptions{}, true));
                    ImGui::EndPopup();
                }
                sceneTabBarHeight = ImGui::GetWindowSize().y;
                ImGui::End();
            } else {
                // No tab strip while tiling: the pane headers are the titles.
                sceneTabBarHeight = 0.0f;
            }

            // Tiled scene windows: lay out leaves first (the desired target
            // sizes drive this frame's offscreen renders), then draw the pane
            // chrome and its last completed image.
            sceneWorkspaceTop_ = ImGui::GetFrameHeight() + sceneTabBarHeight;
            layoutSceneWindows();
            updateSceneViewRenderers();
            renderSceneWindowsUi();

            std::filesystem::path chosenScene;
            if (scenePicker_.render(chosenScene) && !contentBusy) {
                std::string s = chosenScene.string();
                if (s.size() < sizeof(sceneFolderBuf)) {
                    std::memcpy(sceneFolderBuf, s.c_str(), s.size());
                    sceneFolderBuf[s.size()] = '\0';
                }
                if (scenePicker_.isSaveMode()) {
                    // Saving the (empty) local scene over a file while
                    // rendering remotely would destroy data: refuse.
                    if (world && !useRemote) {
                        if (std::filesystem::path(sceneFolderBuf).extension() ==
                            settingsDocumentKindExtension(SettingsDocumentKind::Scene)) {
                            saveActiveSceneDocument(sceneFolderBuf);
                        } else {
                            if (auto* localScene =
                                    dynamic_cast<LocalScene*>(&world->scene())) {
                                localScene->setSurfaceEffectDocument(
                                    surfaceEffectStore.toJsonString());
                            }
                            world->scene().save(sceneFolderBuf, &settings);
                        }
                    } else {
                        std::cout << "[MyApp] save ignored in remote mode\n";
                    }
                } else {
                    commandManager.queue(std::make_shared<LoadSceneFileCommand>(sceneFolderBuf));
                }
            }

            std::filesystem::path chosenGlb;
            if (blenderPicker_.render(chosenGlb) && !contentBusy) {
                const std::string s = chosenGlb.string();
                if (s.size() < sizeof(blenderExportBuf_)) {
                    std::memcpy(blenderExportBuf_, s.c_str(), s.size());
                    blenderExportBuf_[s.size()] = '\0';
                }
                commandManager.queue(std::make_shared<StartBlenderExportCommand>(s));
            }

            // Plain snapshot read by ProfilingWidget and StatsWidget (both
            // WidgetManager panels); no MyApp pointer crosses the boundary.
            {
                statsData_.renderer = sceneRenderer;
                statsData_.loadedTextureLayers = loadedTextureLayers;
                statsData_.sceneTabBarHeight = sceneTabBarHeight;
                statsData_.sdfProfiling = &sdfProfilingEnabled_;
                const app::GpuProfiler::Times& times = profiler_.times();
                // depthPrepass/water are retained for the profiling panel only;
                // the profiler no longer reads the retired depth/water queries.
                statsData_.depthPrepass = times.depthPrepass;
                statsData_.sky = times.sky;
                statsData_.solidDraw = times.solidDraw;
                statsData_.vegetation = times.vegetation;
                statsData_.water = times.water;
                statsData_.postProcess = times.postProcess;
                statsData_.imgui = times.imgui;
                statsData_.sdf = times.sdf;
                statsData_.sdfCpu = times.sdfCpu;
                statsData_.octreeMarch = times.octreeMarch;
                statsData_.fps = times.fps;
                statsData_.cpuUpdate = times.cpuUpdate;
                statsData_.cpuRecord = times.cpuRecord;
                statsData_.cpuRecordCull = times.cpuRecordCull;
                statsData_.cpuRecordUbo = times.cpuRecordUbo;
                statsData_.cpuRecordDesc = times.cpuRecordDesc;
                statsData_.cpuRecordBarrier = times.cpuRecordBarrier;
                statsData_.totalSubmitted = getTotalSubmitted();
                statsData_.memoryBudgets.clear();
                for (const MemoryHeapBudget& b : getMemoryBudgets()) {
                    statsData_.memoryBudgets.push_back(
                        {static_cast<uint64_t>(b.flags), b.usage, b.budget, b.size});
                }
                syncGpuMemoryAccounting();
                statsData_.memorySnapshot = memoryBudgetController_.snapshot();
                statsData_.gpuMemorySnapshot = gpuMemoryAccounting().snapshot();
                statsData_.memorySnapshotValid = true;
                statsData_.octreeMemory.clear();
                if (world) {
                    Scene& activeScene = world->activeScene();
                    for (std::size_t i = 0; i < activeScene.layerCount(); ++i) {
                        Layer* layer = activeScene.layerAt(i);
                        if (!layer || !layer->hasOctree()) continue;
                        std::shared_ptr<Octree> tree = layer->octreeRef();
                        if (!tree) continue;
                        const OctreeMemoryStats stats = tree->memoryStats();
                        StatsOctreeMemory row;
                        row.layerName = layer->name();
                        row.nodeLive = stats.nodeLive;
                        row.nodeCapacity = stats.nodeCapacity;
                        row.payloadUnique = stats.payloadUnique;
                        row.payloadLiveReferences = stats.payloadLiveReferences;
                        row.payloadSharedBytesSaved =
                            stats.payloadSharedBytesSaved;
                        row.reservedBytes = stats.reservedBytes;
                        row.usedBytes = stats.usedBytes;
                        row.budgetDeniedCount = stats.budgetDeniedCount;
                        row.emptySlabs = stats.emptySlabs;
                        row.reclaimedSlabs = stats.reclaimedSlabs;
                        statsData_.octreeMemory.push_back(std::move(row));
                    }
                }
            }
        }

        if (imguiShowDemo) ImGui::ShowDemoWindow(&imguiShowDemo);

        // Update per-frame widget state (avoid storing VulkanApp* inside widgets)
        if (renderTargetsWidget) renderTargetsWidget->setFrameInfo(getCurrentFrame(), getWidth(), getHeight());
        if (vulkanResourcesManagerWidget) vulkanResourcesManagerWidget->updateWithApp(this);
        if (queueTimelineWidget) queueTimelineWidget->updateWithApp(this);

        // Render radial menu (behind all widgets)
        if (radialMenu) {
            radialMenu->Update();
            radialMenu->Draw();
        }

        // Blender export: progress while running, result modal when finished.
        if (blenderExport_.running()) {
            const std::string phase = blenderExport_.phase();
            if (ImGui::Begin("Blender Export", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextUnformatted("Tessellating the octree and writing the .glb...");
                ImGui::ProgressBar(blenderExport_.progress(), ImVec2(360.0f, 0.0f));
                ImGui::TextDisabled("%s", phase.c_str());
                if (ImGui::Button("Cancel")) commandManager.queue(std::make_shared<CancelBlenderExportCommand>());
            }
            ImGui::End();
        }
        if (blenderExport_.statusPending()) {
            blenderExport_.takeStatus(blenderExportStatsCopy_);
            ImGui::OpenPopup("Blender Export Result");
        }
        if (ImGui::BeginPopupModal("Blender Export Result", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            const blender_export::Stats& stats = blenderExportStatsCopy_;
            if (stats.ok) {
                ImGui::TextColored(ImVec4(0.2f, 0.9f, 0.2f, 1.0f),
                                   stats.blendWritten ? "Blender scene exported"
                                                      : "Export complete");
                ImGui::Text("%zu chunks, %zu solid tris, %zu water tris",
                            stats.chunks, stats.solidTriangles, stats.waterTriangles);
                ImGui::Text("%zu grass tufts, %zu SDF instances, %zu materials",
                            stats.grassInstances, stats.sdfInstances, stats.usedMaterials);
                ImGui::Separator();
                if (stats.blendWritten) {
                    ImGui::TextDisabled("%s", stats.blendPath.c_str());
                }
                if (!stats.outputPath.empty()) {
                    ImGui::TextDisabled("%s", stats.outputPath.c_str());
                }
                ImGui::TextDisabled("%s", stats.scriptPath.c_str());
                ImGui::TextDisabled("%s", stats.configPath.c_str());
                ImGui::TextDisabled("%s", stats.readmePath.c_str());
                if (!stats.blenderLogPath.empty()) {
                    ImGui::TextDisabled("%s", stats.blenderLogPath.c_str());
                }
                if (!stats.warning.empty()) {
                    ImGui::Spacing();
                    ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.1f, 1.0f), "%s",
                                       stats.warning.c_str());
                }
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Export failed");
                ImGui::TextWrapped("%s", stats.error.c_str());
            }
            ImGui::Separator();
            if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        // Render all widgets. S2: the octree explorer walks raw nodes without
        // the tree lock; skip it while the content worker is building.
        // VULKAN_HIDE_UI=1 keeps the 3D scene only (headless capture/A-B).
        static const bool hideUiForCapture = std::getenv("VULKAN_HIDE_UI") != nullptr;
        if (!hideUiForCapture && !hideWidgets) {
            if (proceduralTextureLabWidget) refreshLabWidgetProfile();
            if (contentTreeLocked) {
                std::vector<Widget*> skip;
                if (octreeExplorerWidget) skip.push_back(octreeExplorerWidget.get());
                widgetManager.renderAllExcept(skip);
            } else {
                widgetManager.renderAll();
            }
        }

        // Music analysis runs even when the widget window is hidden, then
        // the compact features are forwarded into the water GPU params
        // (SSBO musicAudio vecs) for MUSIC_REACTIVE_WATER. The analyser owns
        // the FFT; the shader only reads these uploaded values.
        if (mp3Widget) {
            if (sceneRenderer && sceneRenderer->waterRenderer) {
                const AudioFeatures& af = mp3Widget->audioFeatures();
                const bool active = mp3Widget->musicReactiveActive() && af.valid;
                sceneRenderer->waterRenderer->updateMusicAudio(
                    af.amplitude, af.bassEnergy, af.midEnergy, af.highEnergy,
                    af.beatIntensity, active);
            }
        }

        // S1: while the last boot stages run, keep a compact progress readout
        // on top of the full UI. It disappears when setup completes.
        if (isLoading) drawBootPanel(true);
        // S2: content build / chunk-streaming readout, independent of the boot
        // stage. It is the visible sign that the world is being built while
        // the camera and the rest of the UI stay live.
        if (sceneContentLoading() ||
            contentStreaming_.load(std::memory_order_acquire)) {
            drawContentPanel();
        }
    }

    // Set the video texture service visibility from the active Test scene
    // shape before deterministic offline video uploads run in update().
    void syncVideoTextureVisibility() {
        if (!videoTextureService) return;
        VideoRenderer::VideoTestShapeKind kind = VideoRenderer::VideoTestShapeKind::None;
        if (sceneManager_) {
            const scene::SceneType* activeType = sceneManager_->activeType();
            if (activeType && activeType->id == scene::kTestType) {
                const TestShape shape = sceneManager_->activeTab().testShape();
                if ((shape >= TestShape::VideoSphere1 &&
                     shape <= TestShape::VideoSphere3) ||
                    (shape >= TestShape::VideoCube1 &&
                     shape <= TestShape::VideoCube3) ||
                    (shape == TestShape::VideoCube && videoCubeMaterialIndex >= 0)) {
                    kind = VideoRenderer::VideoTestShapeKind::Sphere;
                }
            }
        }
        videoTextureService->setVisible(kind != VideoRenderer::VideoTestShapeKind::None);
    }

    // Synchronizes the Matrix Digital Rain Sphere logical settings and exact
    // animation time. The runtime is a pure function of these values; no
    // per-glyph CPU state or wall-clock dependence exists.
    void syncMatrixSphereRuntime(const MatrixSphereSettings& matrixSettings,
                                 double localTimeSeconds) {
        if (!activeSceneIsMatrixSphere()) return;
        matrixSphereRuntime_.applySettings(matrixSettings, localTimeSeconds);
    }

    // Deterministic offline particle reset/step helpers. The simulation state
    // is persistent GPU memory, so offline renders reset it before pre-roll and
    // advance it exactly once per output frame (pre-roll, skipped manifest
    // frames and rendered frames alike); preRenderPass then only draws the
    // frame's base state for every temporal sub-sample.
    // Synchronizes the wall-destruction simulation to the active sequence's
    // serialized settings and exact local sequence time. Configuration changes
    // reset the deterministic world; time changes seek via fixed 120 Hz steps
    // and checkpoints (no wall-clock or dropped-step dependence).
    void syncWallDestruction(const SdfWallDestructionSettings& destructionSettings,
                             double localTimeSeconds) {
        SdfWallDestructionSettings clamped = destructionSettings;
        clamped.clamp();
        const uint64_t hash = clamped.contentHash();
        if (clamped.enabled) {
            if (!wallDestructionRenderActive_ ||
                wallDestructionActiveSettings_.contentHash() != hash) {
                wallDestructionSimulation_.reset(clamped);
                wallDestructionActiveSettings_ = clamped;
                wallDestructionRenderActive_ = true;
                std::cout << "[WallDestruction] configured seeds="
                          << clamped.fracture.seedCount << " freq="
                          << clamped.physics.simulationFrequency
                          << " substeps=" << clamped.physics.substeps
                          << " hash=" << hash << std::endl;
            } else {
                wallDestructionActiveSettings_ = clamped;
            }
            wallDestructionSimulation_.advanceToTime(localTimeSeconds);
        } else {
            if (wallDestructionRenderActive_) {
                wallDestructionSimulation_.reset(clamped);
                wallDestructionActiveSettings_ = clamped;
            }
            wallDestructionRenderActive_ = false;
            wallDestructionActiveSettings_.enabled = false;
        }
    }
    bool wallDestructionRenderActive() const { return wallDestructionRenderActive_; }
    const SdfWallDestructionSimulation& wallDestructionSimulation() const {
        return wallDestructionSimulation_;
    }
    // Synchronizes the individual-brick masonry destruction simulation to the
    // active sequence's realBrickDestruction settings.
    void syncRealBrickDestruction(
            const SdfMasonryWallDestructionSettings& destructionSettings,
            double localTimeSeconds) {
        if (!destructionSettings.enabled) {
            if (realBrickSimulationActive_) {
                realBrickSimulation_.reset(destructionSettings);
                realBrickActiveSettings_ = destructionSettings;
                realBrickActiveSettings_.enabled = false;
            }
            realBrickSimulationActive_ = false;
            return;
        }
        SdfMasonryWallDestructionSettings clamped = destructionSettings;
        clamped.clamp();
        const uint64_t hash = clamped.contentHash();
        if (!realBrickSimulationActive_ ||
            realBrickActiveSettings_.contentHash() != hash) {
            realBrickSimulation_.reset(clamped);
            realBrickActiveSettings_ = clamped;
            realBrickSimulationActive_ = true;
            std::cout << "[MasonryDestruction] configured bricks="
                      << realBrickSimulation_.brickCount()
                      << " rows=" << realBrickSimulation_.stats().rows
                      << " cols=" << realBrickSimulation_.stats().columns
                      << " freq=" << clamped.physics.simulationFrequency
                      << " substeps=" << clamped.physics.substeps
                      << " hash=" << hash << std::endl;
        } else {
            realBrickActiveSettings_ = clamped;
        }
        realBrickSimulation_.advanceToTime(localTimeSeconds);
    }
    bool realBrickSimulationActive() const { return realBrickSimulationActive_; }
    const SdfMasonryWallSimulation& realBrickSimulation() const {
        return realBrickSimulation_;
    }

    void resetOfflineParticleState() {
        if (sceneRenderer && sceneRenderer->windRenderer)
            sceneRenderer->windRenderer->resetState(this);
        droplets_.resetForDeterministicRender(this, settings);
        surfaceWater_.resetForDeterministicRender();
    }

    void advanceOfflineParticleSimulation(double sceneTime, float frameDelta) {
        if (!world || !sceneRenderer) return;
        const uint32_t w = static_cast<uint32_t>(std::max(getWidth(), 1));
        const uint32_t h = static_cast<uint32_t>(std::max(getHeight(), 1));
        const float aspect = static_cast<float>(w) / static_cast<float>(h);
        const float requestedFov = animationFovOverride_ > 0.0f
            ? animationFovOverride_
            : (agent_ ? agent_->fovDegrees() : 60.0f);
        const float fov = std::clamp(requestedFov, 5.0f, 170.0f);
        glm::mat4 proj = glm::perspective(glm::radians(fov), aspect,
                                          settings.nearPlane, settings.farPlane);
        proj[1][1] *= -1.0f;
        camera.setProjection(proj);
        const glm::mat4 viewProj = camera.getViewProjectionMatrix();
        const glm::mat4 invViewProj = glm::inverse(viewProj);
        const glm::vec3 camPos = camera.getPosition();
        const VkBuffer windFieldBuffer = sceneRenderer->vegetationRenderer
            ? sceneRenderer->vegetationRenderer->getWindFieldBuffer().buffer
            : VK_NULL_HANDLE;
        const bool windEnabled = sceneRenderer->vegetationRenderer
            ? sceneRenderer->vegetationRenderer->getWindSettings().enabled
            : true;
        const bool surfaceWaterStep = activeWeather_ && world &&
            activeWeather_->surfaceWaterSettings().enabled &&
            activeWeather_->precipitationSettings().enabled;
        // No particle state to advance: skip the synchronous compute submit
        // entirely. Submitting an empty command buffer here still waits on the
        // queue behind the previous offline frame, serializing the capture and
        // exposing amdgpu's 10 s non-compute watchdog to an otherwise valid
        // frame. render() is already gated by windParticlesEnabled.
        if (!settings.dropletsEnabled && !settings.windParticlesEnabled &&
            !surfaceWaterStep) {
            return;
        }
        // Particle buffers are persistent single state shared by every frame
        // slot. Wait for earlier in-flight offline captures to finish reading
        // them before advancing the simulation for the next output frame; this
        // serializes only GPU work when particle effects are actually enabled.
        if (settings.dropletsEnabled || settings.windParticlesEnabled ||
            surfaceWaterStep) {
            (void)deviceWaitIdle();
        }
        if (surfaceWaterStep) {
            surfaceWater_.prepare(
                this, world, sceneRenderer->octreeRaymarchRenderer.get(),
                camPos, static_cast<float>(frameDelta),
                static_cast<double>(sceneTime),
                activeWeather_->surfaceWaterSettings(),
                activeWeather_->precipitationSettings(), windFieldBuffer, true,
                nullptr, 0, &sceneRenderer->getCloudSettings().dynamics);
            if (sceneRenderer->skyRenderer) {
                sceneRenderer->skyRenderer->setSurfaceWaterParams(
                    surfaceWater_.gridUniform(), surfaceWater_.layoutUniform(),
                    surfaceWater_.visualUniform(), surfaceWater_.weatherUniform());
            }
        }
        const uint32_t frameSlot = getCurrentFrame() % VulkanApp::MAX_FRAMES_IN_FLIGHT;
        runSingleTimeCommands([&](VkCommandBuffer cmd) {
            droplets_.dispatch(this, cmd, settings, frameDelta, 0.0f, false, true);
            if (surfaceWaterStep) surfaceWater_.record(cmd);
            if (sceneRenderer->windRenderer) {
                sceneRenderer->windRenderer->dispatch(
                    this, cmd, frameSlot, settings.windParticlesEnabled, settings.windParticles,
                    viewProj, invViewProj, camPos, settings.farPlane,
                    glm::vec2(static_cast<float>(w), static_cast<float>(h)),
                    static_cast<float>(sceneTime), frameDelta,
                    windFieldBuffer, windEnabled, true);
            }
        });
    }

    // Deterministic offline render prerequisites: flush lazy procedural
    // material cache slots and wait for any in-flight surface-mapping build so
    // frame 0 sees the same generated tables/published buffers on every run,
    // then reset host wind drift and the per-frame ring slot so boot timing
    // cannot leak into the captured timeline.
    void prepareAnimationRenderSession() {
        // Animation Studio effect tracks may have enabled particle physics in
        // settings just before this session starts; build the simulation
        // before resetting it to its deterministic seed.
        if (settings.dropletsEnabled) ensureDroplets();
        if (proceduralMaterials_)
            proceduralMaterials_->flushAssignedNow(this);
        if (surfaceMappingManager_) {
            uint32_t mappingModes = 0u;
            for (const MaterialProperties& m : materials) {
                if (m.surfaceMappingMode != SurfaceMappingMode::Triplanar)
                    mappingModes |= surfaceMappingModeBit(m.surfaceMappingMode);
            }
            surfaceMappingManager_->setRequestedModes(mappingModes);
            for (int i = 0; i < 120000 && !surfaceMappingManager_->readyForCapture(); ++i) {
                surfaceMappingManager_->update(this, camera.getPosition());
                if (surfaceMappingManager_->buffersDirty() && sceneRenderer) {
                    sceneRenderer->setSurfaceMappingBuffers(
                        surfaceMappingManager_->dataBuffer(),
                        surfaceMappingManager_->dataBufferSize(),
                        surfaceMappingManager_->gridBuffer(),
                        surfaceMappingManager_->gridBufferSize(),
                        surfaceMappingManager_->statsBuffer(),
                        surfaceMappingManager_->statsBufferSize());
                    sceneRenderer->updateTextureDescriptorSet(this, &textureArrayManager);
                    surfaceMappingManager_->clearBuffersDirty();
                }
                if (!surfaceMappingManager_->readyForCapture())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            surfaceMappingManager_->update(this, camera.getPosition());
            if (surfaceMappingManager_->buffersDirty() && sceneRenderer) {
                sceneRenderer->setSurfaceMappingBuffers(
                    surfaceMappingManager_->dataBuffer(),
                    surfaceMappingManager_->dataBufferSize(),
                    surfaceMappingManager_->gridBuffer(),
                    surfaceMappingManager_->gridBufferSize(),
                    surfaceMappingManager_->statsBuffer(),
                    surfaceMappingManager_->statsBufferSize());
                sceneRenderer->updateTextureDescriptorSet(this, &textureArrayManager);
                surfaceMappingManager_->clearBuffersDirty();
            }
        }
        cloudWindDrift_ = glm::vec2(0.0f);
        dustWindDrift_ = glm::vec2(0.0f);
        if (sceneRenderer && sceneRenderer->skyRenderer) {
            sceneRenderer->skyRenderer->setCloudWindDrift(cloudWindDrift_);
            sceneRenderer->skyRenderer->setDustWindDrift(dustWindDrift_);
        }
        resetOfflineParticleState();
        if (wallDestructionRenderActive_)
            wallDestructionSimulation_.reset(wallDestructionActiveSettings_);
        if (realBrickSimulationActive_)
            realBrickSimulation_.reset(realBrickActiveSettings_);
        if (sceneRenderer && sceneRenderer->skyRenderer) {
            std::lock_guard<std::mutex> lock(skySigMutex);
            skyRenderRuns = 0;
            skySigValid = false;
            skySigWarmupLeft = VulkanApp::MAX_FRAMES_IN_FLIGHT;
        }
        bboxWarmupRuns_ = 0;
        bboxPrevEnabled_ = false;
        sdfWarmupRuns_ = 0;
        sdfPrevIdle_ = false;
        resetOfflineFrameSlot();
    }

    bool renderOfflineFrame() override;
    void publishAnimationEditorRenderStatus();
    void checkAnimationAutoTest();
    void startPendingAnimationAutoTest();

    // Records the complete scene composite (PostProcessRenderer + optional
    // wind raymarch/trail overlays) into the currently open dynamic-rendering
    // scope. Shared by interactive draw() and deterministic offline capture;
    // ImGui is never part of this method.
    void drawSceneComposite(VkCommandBuffer &commandBuffer) {
        if (commandBuffer == VK_NULL_HANDLE) {
            std::cerr << "[MyApp::drawSceneComposite] commandBuffer is VK_NULL_HANDLE\n";
            return;
        }
        if (!sceneRenderer || !world) return;
        uint32_t frameIdx = getCurrentFrame();
        glm::mat4 viewProj = camera.getViewProjectionMatrix();
        glm::mat4 invViewProj = glm::inverse(viewProj);

        // Composite offscreen scene + water + brush into the swapchain
        if (sceneRenderer && sceneRenderer->postProcessRenderer) {
            bool cinematicTone = false;
            float cinematicExposure = 1.0f;
            if (sceneManager_ && sceneManager_->tabCount() > 0) {
                const auto& document = sceneManager_->activeTab().document();
                if (document && document->initialEnvironment.isObject()) {
                    if (const geojson::Value* tm = documentJsonMember(
                            document->initialEnvironment, "cinematicToneMapping");
                        tm && tm->isObject()) {
                        bool enabled = true;
                        documentJsonReadBool(*tm, "enabled", enabled);
                        double exposure = 1.0;
                        documentJsonReadNumber(*tm, "exposure", exposure);
                        cinematicTone = enabled && std::isfinite(exposure);
                        cinematicExposure = static_cast<float>(
                            std::clamp(exposure, 0.1, 4.0));
                    }
                }
            }
            sceneRenderer->postProcessRenderer->setCinematicToneMapping(
                cinematicTone, cinematicExposure);
            VkImageView skyViewPP = sceneRenderer->skyRenderer ? sceneRenderer->skyRenderer->getSkyView(frameIdx) : VK_NULL_HANDLE;
            VkImageView brushColorView = sceneRenderer->brushRenderer ? sceneRenderer->brushRenderer->getColorView(frameIdx) : VK_NULL_HANDLE;
            VkImageView brushDepthView = sceneRenderer->brushRenderer ? sceneRenderer->brushRenderer->getDepthView(frameIdx) : VK_NULL_HANDLE;
            VkImageView vegColorView = VK_NULL_HANDLE;
            VkImageView vegDepthView = VK_NULL_HANDLE;
            if (sceneRenderer->vegetationRenderer) {
                vegColorView = sceneRenderer->vegetationRenderer->getVegColorView(frameIdx);
                vegDepthView = sceneRenderer->vegetationRenderer->getVegDepthView(frameIdx);
            }
            VkImageView sdfColorView = VK_NULL_HANDLE;
            VkImageView sdfDepthView = VK_NULL_HANDLE;
            if (sceneRenderer->debugSDFRenderer) {
                sdfColorView = sceneRenderer->debugSDFRenderer->getSdfColorView(frameIdx);
                sdfDepthView = sceneRenderer->debugSDFRenderer->getSdfDepthView(frameIdx);
            }
            VkImageView bboxColorView = VK_NULL_HANDLE;
            VkImageView bboxDepthView = VK_NULL_HANDLE;
            if (sceneRenderer->boundingBoxRenderer) {
                bboxColorView = sceneRenderer->boundingBoxRenderer->getBboxColorView(frameIdx);
                bboxDepthView = sceneRenderer->boundingBoxRenderer->getBboxDepthView(frameIdx);
            }
            VkImageView fireColorView = VK_NULL_HANDLE;
            VkImageView fireDepthView = VK_NULL_HANDLE;
            if (sceneRenderer->sdfRenderer) {
                fireColorView = sceneRenderer->sdfRenderer->getSdfColorView(frameIdx);
                fireDepthView = sceneRenderer->sdfRenderer->getSdfDepthView(frameIdx);
            }
            // R2: the video pass is only recorded while a shape is active.
            // With no active shape bind the 1x1 alpha-0 dummy for both inputs
            // so the composite's "no video" branch always wins, including
            // right after switching away from a scene whose real target still
            // holds the last active frame (and whose depth target is not in a
            // sampleable layout).
            VkImageView videoColorView = VK_NULL_HANDLE;
            VkImageView videoDepthView = VK_NULL_HANDLE;
            if (sceneRenderer->videoRenderer) {
                if (sceneRenderer->videoRenderer->hasActiveShape()) {
                    videoColorView = sceneRenderer->videoRenderer->colorView(frameIdx);
                    videoDepthView = sceneRenderer->videoRenderer->depthView(frameIdx);
                } else {
                    videoColorView = sceneRenderer->videoRenderer->dummyColorView();
                    videoDepthView = videoColorView;
                }
            }
            float brushAlpha = 0.5f;
            float brushMode = 0.0f;
            const BrushEntry* brushEntry = brushManager.getSelectedEntry();
            if (brushEntry) {
                brushAlpha = brushEntry->opacity;
                brushMode = static_cast<float>(brushEntry->brushMode);
            }
            profiler_.markTop(commandBuffer, frameIdx, 16);
            const TreeLightEmitter treeEmitter = activeTreeLightEmitter();
            MatrixLensFlareUniform matrixFlare{};
            VkImageView matrixSourceMask = VK_NULL_HANDLE;
            const bool matrixRenderActive = activeSceneIsMatrixSphere() &&
                sceneRenderer->matrixSphereRenderer &&
                sceneRenderer->matrixSphereRenderer->ready();
            if (matrixRenderActive) {
                const MatrixSphereSettings& ms = matrixSphereRuntime_.settings();
                matrixFlare.sphereCenterRadius =
                    glm::vec4(0.0f, 0.0f, 0.0f, ms.sphereRadius);
                matrixFlare.emissionColorIntensity = glm::vec4(
                    ms.sphereEmissionColor, ms.lensFlareIntensity);
                matrixFlare.flareShape0 = glm::vec4(
                    ms.lensFlareThreshold, ms.lensFlareHaloRadius,
                    ms.lensFlareStreakIntensity, ms.lensFlareStreakLength);
                matrixFlare.flareShape1 = glm::vec4(
                    ms.lensFlareGhostIntensity,
                    static_cast<float>(ms.lensFlareGhostCount),
                    ms.lensFlareChromaticStrength,
                    ms.lensFlareStarburstIntensity);
                matrixFlare.flareFlags = glm::vec4(
                    ms.lensFlareEnabled ? 1.0f : 0.0f,
                    ms.lensFlareOcclusionStrength, 1.0f, 0.0f);
                matrixSourceMask =
                    sceneRenderer->matrixSphereRenderer->sourceMaskView(frameIdx);
            }
            float weatherRain = 0.0f, weatherSnow = 0.0f, weatherFlash = 0.0f;
            float weatherBoltWidth = 1.0f;
            if (activeWeather_) {
                const weather::PrecipitationSettings& precip =
                    activeWeather_->precipitationSettings();
                if (precip.enabled)
                    weatherRain = precip.rainIntensity;
                weatherFlash = activeWeather_->lightningRuntime().strike.flash;
                weatherBoltWidth = precip.boltWidth;
                if (activeWeather_->hasWeatherProfile()) {
                    const WeatherClimateSnapshot& climate =
                        activeWeather_->climateSnapshot();
                    if (precip.enabled)
                        weatherRain = std::max(weatherRain, climate.rainIntensity);
                    weatherSnow = climate.snowIntensity;
                }
                // Legacy Snow preset (no .vkweather profile) also drives the
                // GPU snowfall overlay; cold snow-ground scenes use the snow
                // amount as a bounded fallback intensity.
                if (weatherSnow <= 0.001f) {
                    const weather::SnowSettings& snow = activeWeather_->snowSettings();
                    if (activeWeather_->preset() == weather::Preset::Snow) {
                        weatherSnow = std::min(1.6f,
                            std::max(0.85f, snow.amount * 0.85f));
                    } else if (snow.enabled && snow.amount > 0.05f &&
                               snow.temperatureC <= 0.0f) {
                        weatherSnow = std::min(1.6f,
                            std::max(0.35f, snow.amount * 0.85f));
                    }
                }
            }
            sceneRenderer->postProcessRenderer->render(
                this,
                commandBuffer,
                sceneRenderer->solidRenderer->getColorView(frameIdx),
                sceneRenderer->solidRenderer->getDepthView(frameIdx),
                // Water is already in the solid color/depth (octree raymarch).
                // Bind the zero-alpha dummy so the composite's water branch
                // collapses to the base color.
                sceneRenderer->waterRenderer->getDummyWaterColorView(),
                sceneRenderer->waterRenderer->getDummyWaterColorView(),
                sceneRenderer->waterRenderer->getDummyWaterColorView(),
                brushColorView,
                brushDepthView,
                sceneRenderer->waterRenderer->getDummyWaterColorView(),
                vegColorView,
                vegDepthView,
                sdfColorView,
                sdfDepthView,
                bboxColorView,
                bboxDepthView,
                fireColorView,
                fireDepthView,
                videoColorView,
                videoDepthView,
                brushAlpha,
                brushMode,
                viewProj,
                invViewProj,
                uboStatic.viewPosition,
                frameIdx,
                skyViewPP,
                false, // no raster water pass: its blur inputs are dummies
                // M12 (perf report 22): the vegetation offscreen targets are
                // downscaled -> composite takes the closest of the 2x2
                // veg-depth taps instead of one bilinear sample.
                settings.vegetationRenderScale < 0.999f,
                // Shared wind field (binding 27) + clock for the wind debug
                // raymarch overlay. Buffer owned/streamed by
                // VegetationRenderer; mainTime matches the vegetation clock.
                sceneRenderer->vegetationRenderer->getWindFieldBuffer().buffer,
                mainTime,
                // Atmosphere partner inputs: the SAME SkyUniform buffer the
                // scene set binds at 6 (no second upload) + the sun data the
                // WaterUBO does not carry. sunDirection points TOWARD the sun
                // (lightDirection points from the light into the scene).
                sceneRenderer->skyRenderer->getSkyUniformBuffer().buffer,
                // Atmospheric SDF solid/water surface resources (scene UBO +
                // material/brush/water tables + texture arrays). Copied into
                // the post-process descriptor set at bindings 34-41.
                sceneRenderer->postProcessSurfaceResources(frameIdx),
                -glm::normalize(uboStatic.lightDirection),
                // Day factor: identical smoothstep the sky shader uses, so the
                // fog and the sky agree about when night falls.
                glm::smoothstep(-0.2f, 0.2f, -uboStatic.lightDirection.y),
                // Generated-tree point emitter for the post-process halo:
                // position, unpremultiplied colour, glow strength, glow radius.
                treeEmitter.enabled ? treeEmitter.position : glm::vec3(0.0f),
                treeEmitter.enabled ? treeEmitter.color : glm::vec3(0.0f),
                treeEmitter.enabled ? treeEmitter.glow : 0.0f,
                treeEmitter.enabled ? treeEmitter.glowRadius : 0.0f,
                weatherRain, weatherSnow, weatherFlash,
                sceneRenderer->volumetricSunlightRenderer
                    ? sceneRenderer->volumetricSunlightRenderer->outputView(frameIdx)
                    : VK_NULL_HANDLE,
                sceneRenderer->volumetricSunlightRenderer &&
                    sceneRenderer->volumetricSunlightRenderer->isActive(),
                settings.volumetricSunlight.enabled &&
                    settings.volumetricSunlight.debugView != VolumetricDebugView::Off,
                matrixFlare,
                matrixSourceMask,
                weatherBoltWidth,
                // Phase 9 terrain-aware fog map view (post binding 44).
                (sceneRenderer->skyRenderer
                    ? sceneRenderer->skyRenderer->getAtmosphereFogMapView()
                    : VK_NULL_HANDLE));
            profiler_.markBottom(commandBuffer, frameIdx, 17);
        }

        // Brush overlay is composited inside the PostProcess pass using the
        // brush_color and brush_depth targets from the early brush pass, with
        // depth testing against both scene_depth (solids) and water_depth.

        // ── Wind raymarch mode (WindRaymarchRenderer) ────────────────────────
        // Renders |wind| == target speed of the shared field as a raymarched
        // isosurface over the composed frame. Its parameters UBO and host->
        // fragment barrier were recorded in preRenderPass (the barrier is not
        // legal inside dynamic rendering); the march is clipped by the solid
        // scene depth. Drawn before the trails so the particle overlay stays on
        // top.
        if (sceneRenderer && sceneRenderer->windRaymarchRenderer) {
            sceneRenderer->windRaymarchRenderer->render(
                this, commandBuffer, frameIdx, settings.windRaymarchEnabled);
        }

        // ── Wind-trail particles (WindRenderer) ──────────────────────────────
        // Translucent world-space streaks over the composed frame. The
        // simulation was dispatched in preRenderPass (compute cannot be
        // recorded inside this rendering scope) and its compute->vertex barrier
        // is already recorded, so the state read here is this frame's.
        if (sceneRenderer && sceneRenderer->windRenderer) {
            sceneRenderer->windRenderer->render(
                this, commandBuffer, frameIdx, settings.windParticlesEnabled,
                settings.windParticles);
        }

    }

    void draw(VkCommandBuffer &commandBuffer) override {
        // Only record draw commands; command buffer and render pass are already active
        if (commandBuffer == VK_NULL_HANDLE) {
            std::cerr << "[MyApp::draw] Error: commandBuffer is VK_NULL_HANDLE, skipping draw." << std::endl;
            return;
        }
        if (!sceneRenderer) {
            std::cerr << "[MyApp::draw] Error: sceneRenderer is nullptr, skipping draw." << std::endl;
            return;
        }
        if (!world) {
            std::cerr << "[MyApp::draw] Error: world is nullptr, skipping draw." << std::endl;
            return;
        }

    

        // Multi-scene window mode: the scene images were rendered into their
        // own targets before this command buffer. The tiled ImGui windows sample
        // those images; the single-scene composite chain is bypassed.
        if (!sceneWindowLayout_.empty()) {
            ImDrawData* drawData = ImGui::GetDrawData();
            if (drawData) {
                std::lock_guard<std::mutex> qlock(
                    getQueueSubmitMutex(getGraphicsQueue()));
                ImGui_ImplVulkan_RenderDrawData(drawData, commandBuffer);
            }
            return;
        }

        // Final scene composition (post-process + optional wind overlays),
        // shared with deterministic offline rendering.
        drawSceneComposite(commandBuffer);

        // ImGui rendering
        // Agent captures are scene-only by default (the UI is still built; it
        // is just not recorded into the capture frame).
        const bool captureHidesUi = frameCaptureActive() && !frameCaptureIncludesUi();
        ImDrawData* draw_data = ImGui::GetDrawData();
        if (captureHidesUi) {
            // nothing to record
        } else if (!draw_data) {
            std::cerr << "[MyApp::draw] Warning: ImGui::GetDrawData() returned nullptr, skipping ImGui rendering." << std::endl;
        } else if (commandBuffer == VK_NULL_HANDLE) {
            std::cerr << "[MyApp::draw] Error: commandBuffer is VK_NULL_HANDLE before ImGui rendering, skipping ImGui." << std::endl;
        } else {
            profiler_.markTop(commandBuffer, getCurrentFrame(), 18);
            {
                // ImGui's dynamic texture uploads (font atlas created on the
                // first frame, widget textures) issue their own vkQueueSubmit /
                // vkQueueWaitIdle on this queue. Serialize with the engine's
                // frame and async upload submissions.
                std::lock_guard<std::mutex> qlock(getQueueSubmitMutex(getGraphicsQueue()));
                ImGui_ImplVulkan_RenderDrawData(draw_data, commandBuffer);
            }
            profiler_.markBottom(commandBuffer, getCurrentFrame(), 19);
        }
    }

    void clean() override {
    // Phase 5: cancel provider tickets/unbind before renderer or scene teardown.
    unbindChunkResidency();
    // Stop animation preview/render workers and restore live state before the
    // renderer/scene resources are torn down.
    if (animationStudio_) animationStudio_->shutdown(false);
    // Stop the raymarch table/vegetation worker before any scene/resource
    // teardown: it holds Scene& and reads the octrees.
    waitForRaymarchBuild();
    // Stop the Blender export worker before any scene/resource teardown: it
    // holds the scene alive through world->scene().
    blenderExport_.cancelAndJoin();
    // The scene manager joins its content builder in stopPools() before the
    // octrees/GPU resources are destroyed (CPU-only work).
    // Exit viewpoint, logged next to the saved exit screenshot so a report
    // of "X is not visible" can be reproduced pixel-exact in the CPU probe
    // (same format as the startup [Camera Setup] line).
    printf("[Camera Exit] Position: (%.1f, %.1f, %.1f)\n", camera.getPosition().x, camera.getPosition().y, camera.getPosition().z);
    printf("[Camera Exit] Forward: (%.3f, %.3f, %.3f)\n", camera.getForward().x, camera.getForward().y, camera.getForward().z);
    if (benchFrames_ > 0) {
        const double n = static_cast<double>(benchFrames_);
        // T9: mean keys stay in place for the existing parsers; median/p95 for
        // gpu/update/record follow them, then the T6 cpu_record sub-timer
        // means. Percentiles use linear interpolation over the same
        // ready-frame samples that feed the means (percentile() sorts a copy).
        printf("[Bench] frames=%llu gpu=%.3f post=%.3f sky=%.3f cpu_update=%.3f cpu_record=%.3f cull=%.3f brush=%.3f video=%.3f cards=%.3f impostors=%.3f traversal=%.3f solid=%.3f veg=%.3f gpu_median=%.3f gpu_p95=%.3f cpu_update_median=%.3f cpu_update_p95=%.3f cpu_record_median=%.3f cpu_record_p95=%.3f cpu_record_cull=%.3f cpu_record_ubo=%.3f cpu_record_desc=%.3f cpu_record_barrier=%.3f shade_solid=%.3f shade_water=%.3f water_ground=%.3f water_rain=%.3f water_accumulate=%.3f water_redistribute=%.3f\n",
               static_cast<unsigned long long>(benchFrames_),
               benchSumGpu_ / n, benchSumPost_ / n, benchSumSky_ / n,
               benchSumCpuUpdate_ / n, benchSumCpuRecord_ / n,
               benchSumCull_ / n, benchSumBrush_ / n, benchSumVideo_ / n,
               benchSumCards_ / n, benchSumImpostors_ / n,
               benchSumTraversal_ / n, benchSumSolid_ / n, benchSumVeg_ / n,
               percentile(benchGpuSamples_, 50.0), percentile(benchGpuSamples_, 95.0),
               percentile(benchCpuUpdateSamples_, 50.0),
               percentile(benchCpuUpdateSamples_, 95.0),
               percentile(benchCpuRecordSamples_, 50.0),
               percentile(benchCpuRecordSamples_, 95.0),
               benchSumCpuRecordCull_ / n, benchSumCpuRecordUbo_ / n,
               benchSumCpuRecordDesc_ / n, benchSumCpuRecordBarrier_ / n,
               benchSumShadeSolid_ / n, benchSumShadeWater_ / n,
               benchSumWaterGround_ / n, benchSumWaterRain_ / n,
               benchSumWaterAccum_ / n, benchSumWaterRedist_ / n);
    }
    if (m7TileLocalBench_ && !m7GpuSamples_.empty()) {
        auto sampleStats = [](const std::vector<double>& values) {
            std::array<double, 7> out{};
            if (values.empty()) return out;
            double sum = 0.0;
            for (double v : values) sum += v;
            const double mean = sum / static_cast<double>(values.size());
            double squared = 0.0;
            for (double v : values) {
                const double d = v - mean;
                squared += d * d;
            }
            const double stddev = values.size() > 1u
                ? std::sqrt(squared / static_cast<double>(values.size() - 1u))
                : 0.0;
            const auto [minIt, maxIt] =
                std::minmax_element(values.begin(), values.end());
            out = {mean,
                   percentile(values, 50.0),
                   percentile(values, 95.0),
                   *minIt,
                   *maxIt,
                   stddev,
                   percentile(values, 75.0) - percentile(values, 25.0)};
            return out;
        };
        const auto traversal = sampleStats(m7TraversalSamples_);
        const auto gpu = sampleStats(m7GpuSamples_);
        const auto solidShade = sampleStats(m7SolidShadeSamples_);
        const auto waterShade = sampleStats(m7WaterShadeSamples_);
        const char* tileEnv = std::getenv("VULKAN_TILE_LOCAL_PRIMARY");
        const char* statsEnv = std::getenv("VULKAN_TILE_LOCAL_PRIMARY_STATS");
        const bool tileLocal =
            tileEnv != nullptr && std::string(tileEnv) == "1";
        const bool stats =
            statsEnv != nullptr && std::string(statsEnv) == "1";
        std::printf(
            "[M7 Bench] frames=%llu tile_local=%d stats=%d "
            "traversal_mean=%.6f traversal_median=%.6f traversal_p95=%.6f "
            "traversal_min=%.6f traversal_max=%.6f traversal_stddev=%.6f "
            "traversal_iqr=%.6f gpu_mean=%.6f gpu_median=%.6f gpu_p95=%.6f "
            "gpu_min=%.6f gpu_max=%.6f gpu_stddev=%.6f gpu_iqr=%.6f "
            "solid_shade_mean=%.6f solid_shade_median=%.6f "
            "solid_shade_stddev=%.6f water_shade_mean=%.6f "
            "water_shade_median=%.6f water_shade_stddev=%.6f\n",
            static_cast<unsigned long long>(m7GpuSamples_.size()),
            tileLocal ? 1 : 0, stats ? 1 : 0,
            traversal[0], traversal[1], traversal[2], traversal[3],
            traversal[4], traversal[5], traversal[6],
            gpu[0], gpu[1], gpu[2], gpu[3], gpu[4], gpu[5], gpu[6],
            solidShade[0], solidShade[1], solidShade[5],
            waterShade[0], waterShade[1], waterShade[5]);
    }
    // Ensure all GPU work is finished before tearing down any Vulkan resources.
    // Belt-and-suspenders: VulkanApp::cleanup() already calls deviceWaitIdle()
    // before clean(), but draining the upload queues and stopping thread pools
    // may have left work in flight.
    deviceWaitIdle();

    // Surface mapping manager owns the seed/chart SSBOs; log final counters
    // and release them while the device is still valid.
    if (surfaceMappingManager_) {
        surfaceMappingManager_->logStats("shutdown");
        surfaceMappingManager_->shutdown(this);
        surfaceMappingManager_.reset();
    }
    // Procedural generator owns intermediates, per-slot storage views and a
    // timestamp query pool; persist edited profiles/quality first, then release
    // them while the device is still valid.
    if (biomeTreeCache_) biomeTreeCache_->setMaterialActivationCallback({});
    if (proceduralMaterials_) {
        proceduralMaterials_->saveProfiles("procedural_materials.bin");
        proceduralMaterials_->endActivationGeneration(
            treeMaterialGeneration_);
        proceduralMaterials_->shutdown(this);
    }
    if (surfaceEffectStore.hasAnyEffects()) {
        std::string saveError;
        if (!surfaceEffectStore.saveToFile("surface_effects.json", &saveError))
            std::cerr << "[SurfaceEffects] save failed: " << saveError << std::endl;
    }
    if (labGpu_) {
        labGpu_->shutdown(this);
        labGpu_.reset();
    }

    // Scene windows own independent offscreen targets/descriptors and ImGui
    // texture handles. Remove them while ImGui and the device are still alive.
    destroyAllSceneViews();

    // Video decoding workers must stop before the device (and the array layers
    // they upload into) go away. Deferred upload callbacks hold a weak reference
    // to the service internals, so they become no-ops after shutdown().
    if (videoTextureService) {
        videoTextureService->shutdown();
        videoTextureService.reset();
    }

    // Remote streaming stops first: disconnect wakes mesh fetchers blocked on
    // the socket (they run on the gen pools stopped below), then joins the
    // receiver and dispatch threads.
    stopRemoteStreaming();

    // Join tessellation thread before tearing down Vulkan resources.
    if (sceneProcessThread.joinable()) sceneProcessThread.join();

        // Free all ImGui descriptor sets owned by the widget while ImGui is still
        // alive. clean() is called before cleanupImGui(), so this is safe.
        // Without this, ~RenderTargetsWidget() (called from ~MyApp() after Vulkan
        // teardown) would try to free descriptors from a destroyed pool.
        if (renderTargetsWidget) {
            renderTargetsWidget->invalidateImGuiDescriptors();
        }
        if (videoTextureService) {
            videoTextureService->invalidatePreviews();
        }

        if (impostorService) {
            impostorService->invalidateImGuiDescriptors();
            impostorService->cleanup();
        }

        // Stop serving before the scene is torn down (the providers reference
        // it, so the transport must be closed first).
        if (sceneServer) {
            sceneServer->stop();
            sceneServer.reset();
        }

        // Droplet sim/renderer own device-local buffers created through the
        // app; destroy them before the scene renderer drains its own resources.
        droplets_.shutdown(this);
        surfaceWater_.shutdown(this);

        // Stop ALL thread pools BEFORE sceneRenderer->cleanup() drains the
        // upload queues. Workers may push new upload jobs via tessellation
        // callbacks; if pools are still running when streamer.destroy()
        // drains the MPSCQueues, new jobs pushed after the drain will be
        // left as orphans and crash during ~MPSCQueue().
        asyncThreadPool.stop();
        // Loader-owned listeners must be unsubscribed before their SceneTab
        // (and loader) is destroyed.
        detachTerrainListener();
        if (sceneManager_) sceneManager_->stopPools();
        if (world) world->stopPools();
        // Shared tree octrees are not tab-owned: stop their pools here too, so
        // no CPU worker survives into the GPU teardown path.
        if (globalTrees_) globalTrees_->stop();
        if (sceneRenderer) sceneRenderer->stopGenPools();

        // Cleanup scene renderer and all sub-renderers (must happen while
        // the Vulkan device is still alive). streamer.destroy() drains the
        // upload queues — safe now because all pools are stopped.
        if (sceneRenderer) {
            sceneRenderer->cleanup(this);
        }

        profiler_.destroy(this);
        // NOTE: Vulkan-owned objects for global managers are now cleaned up by
        // `VulkanResourceManager::cleanup(device)`. Avoid calling manager-level
        // destroy/cleanup routines here that perform Vulkan destroys to prevent
        // double-destruction ordering issues. If a manager needs CPU-only
        // cleanup, add a dedicated method and call it here.

        // Delete scene objects while the Vulkan device is still alive. Their
        // destructors (TerrainStreamer → UploadManager → MPSCQueue) must not
        // run after vkDestroyDevice().
        delete sceneRenderer; sceneRenderer = nullptr;
        sceneManager_.reset();
        world = nullptr;
    }

    void stopBackgroundThreads() override {
        unbindChunkResidency();
        if (animationStudio_) animationStudio_->shutdown(true);
        // Device-lost teardown path: join/stop CPU threads only, never touch
        // Vulkan (any vkDestroy* on objects still tracked in use would trip a
        // validation error). Mirrors the thread-stopping half of clean().
        // Remote streaming stops first so blocked mesh fetchers wake up.
        stopRemoteStreaming();
        // Cancel the Blender export and join the content builder before the
        // scene/allocators are torn down.
        blenderExport_.cancelAndJoin();
        if (sceneProcessThread.joinable()) sceneProcessThread.join();
        asyncThreadPool.stop();
        detachTerrainListener();
        if (sceneManager_) sceneManager_->stopPools();
        if (world) world->stopPools();
        if (globalTrees_) globalTrees_->stop();
        if (sceneRenderer) sceneRenderer->stopGenPools();
        // Device lost: skip Vulkan cleanup (handles are gone with the device);
        // just drop the CPU-side view objects.
        sceneViewStates_.clear();
        frameSceneViews_.clear();
    }

    void onSwapchainResized(uint32_t width, uint32_t height) override {
        if (sceneRenderer) {
            sceneRenderer->onSwapchainResized(this, width, height);
        }
        // Per-window targets are independent of the swapchain size, but their
        // colour format may have changed. Force a recreate on the next update.
        for (auto& state : sceneViewStates_) {
            if (state) {
                state->targetW = 0;
                state->targetH = 0;
            }
        }
        // H8: the sky offscreen targets were recreated with undefined contents
        // (and possibly new handles); force re-rendering until the cache is
        // repopulated. A few warmup frames cover all in-flight consumers.
        {
            std::lock_guard<std::mutex> lock(skySigMutex);
            skyRenderRuns = 0;
            skySigValid = false;
            skySigWarmupLeft = VulkanApp::MAX_FRAMES_IN_FLIGHT;
        }
        bboxWarmupRuns_ = 0;
        bboxPrevEnabled_ = false;
        sdfWarmupRuns_ = 0;
        sdfPrevIdle_ = false;
    }

    void preImGuiShutdown() override {
        // Free all ImGui descriptor sets BEFORE Shutdown while the old backend data
        // is still alive. This avoids freeing DS allocated with the old descriptor
        // set layout through the new backend data after a Shutdown/Init cycle.
        if (renderTargetsWidget) {
            renderTargetsWidget->invalidateImGuiDescriptors();
        }
        textureArrayManager.invalidateImGuiDescriptors();
        if (proceduralMaterials_) proceduralMaterials_->invalidateImGuiDescriptors();
        if (videoTextureService) {
            videoTextureService->invalidatePreviews();
        }
        if (impostorService) {
            impostorService->invalidateImGuiDescriptors();
        }
    }

    void onImGuiRecreated() override {
        // Widget handles were nulled by preImGuiShutdown(); this is a no-op.
        if (renderTargetsWidget) {
            renderTargetsWidget->invalidateImGuiDescriptors();
        }
        if (videoTextureService) {
            videoTextureService->invalidatePreviews();
        }
        if (impostorService) {
            impostorService->recreateImGuiDescriptors();
        }
    }

    void openWeatherPage(WeatherPage page) {
        if (!weatherWidget) return;
        weatherWidget->setPage(page);
        weatherWidget->show();
    }
    void beginWeatherPageMenuItem(WeatherPage page) {
        const bool active = weatherWidget->page() == page;
        if (ImGui::MenuItem(WeatherWidget::pageName(page), nullptr, active, true))
            openWeatherPage(page);
    }

    void recordAnimationEventCommand(const char* type, const std::string& target,
                                     geojson::Value parameters);
    void onEvent(const EventPtr &event) override {
        if (auto e = std::dynamic_pointer_cast<AnimationCommandSubmittedEvent>(event)) {
            if (animationStudio_) {
                std::string error;
                if (!animationStudio_->submitAnimationCommand(e->command, &error)) {
                    std::cerr << "[AnimationCommand] submit failed: " << error << std::endl;
                }
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<UiThemeChangedEvent>(event)) {
            settings.uiTheme = e->theme;
            ImGuiTheme::apply(settings.uiTheme);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<CameraPoseChangedEvent>(event)) {
            camera.setPose(e->position, e->orientation);
            if (sceneManager_ && sceneManager_->tabCount() > 0)
                sceneManager_->activeTab().camera() = camera;
            geojson::Value p = geojson::Value{};
            p.type = geojson::Value::Type::Object;
            geojson::Value pos; pos.type = geojson::Value::Type::Array;
            for (int i = 0; i < 3; ++i) { geojson::Value n; n.type = geojson::Value::Type::Number; n.number = e->position[i]; pos.array.push_back(n); }
            geojson::Value ori; ori.type = geojson::Value::Type::Array;
            for (int i = 0; i < 4; ++i) { geojson::Value n; n.type = geojson::Value::Type::Number;
                const float vals[4] = {e->orientation.w, e->orientation.x, e->orientation.y, e->orientation.z};
                n.number = vals[i]; ori.array.push_back(n); }
            animationJsonSetMember(p, "position", std::move(pos));
            animationJsonSetMember(p, "orientation", std::move(ori));
            recordAnimationEventCommand("SetCameraPose", "camera", std::move(p));
            return;
        }
        if (auto e = std::dynamic_pointer_cast<CameraMotionChangedEvent>(event)) {
            camera.speed = e->moveSpeed;
            camera.angularSpeedRad = e->angularSpeedRad;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<CameraOrbitEvent>(event)) {
            orbitLabCamera(e->yawDeltaDeg, e->pitchDeltaDeg);
            {
                geojson::Value p = geojson::Value{}; p.type = geojson::Value::Type::Object;
                const glm::vec3 pos = camera.getPosition();
                const glm::quat q = camera.getOrientation();
                geojson::Value pv; pv.type = geojson::Value::Type::Array;
                for (int i = 0; i < 3; ++i) { geojson::Value n; n.type = geojson::Value::Type::Number; n.number = pos[i]; pv.array.push_back(n); }
                geojson::Value qv; qv.type = geojson::Value::Type::Array;
                for (float v : {q.w, q.x, q.y, q.z}) { geojson::Value n; n.type = geojson::Value::Type::Number; n.number = v; qv.array.push_back(n); }
                animationJsonSetMember(p, "position", std::move(pv));
                animationJsonSetMember(p, "orientation", std::move(qv));
                recordAnimationEventCommand("SetCameraPose", "camera", std::move(p));
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<CameraZoomEvent>(event)) {
            zoomLabCamera(e->factor);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LabCameraResetEvent>(event)) {
            resetLabCamera();
            {
                geojson::Value p = geojson::Value{}; p.type = geojson::Value::Type::Object;
                const glm::vec3 pos = camera.getPosition();
                const glm::quat q = camera.getOrientation();
                geojson::Value pv; pv.type = geojson::Value::Type::Array;
                for (int i = 0; i < 3; ++i) { geojson::Value n; n.type = geojson::Value::Type::Number; n.number = pos[i]; pv.array.push_back(n); }
                geojson::Value qv; qv.type = geojson::Value::Type::Array;
                for (float v : {q.w, q.x, q.y, q.z}) { geojson::Value n; n.type = geojson::Value::Type::Number; n.number = v; qv.array.push_back(n); }
                animationJsonSetMember(p, "position", std::move(pv));
                animationJsonSetMember(p, "orientation", std::move(qv));
                recordAnimationEventCommand("SetCameraPose", "camera", std::move(p));
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<GenerateSceneEvent>(event)) {
            if (sceneManager_)
                sceneManager_->requestGenerate(e->typeId, e->options);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LoadSceneFileEvent>(event)) {
            if (sceneManager_) sceneManager_->requestLoadFile(e->path);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<OpenSceneTabEvent>(event)) {
            if (sceneManager_)
                sceneManager_->requestNewTab(e->typeId, e->options,
                                             e->generate);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<SwitchSceneTabEvent>(event)) {
            if (sceneManager_ && e->index < sceneManager_->tabCount())
                sceneManager_->requestSwitch(e->index);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<CloseSceneTabEvent>(event)) {
            if (sceneManager_ && e->index < sceneManager_->tabCount())
                sceneManager_->requestClose(e->index);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<SelectTestShapeEvent>(event)) {
            selectTestShape(e->shape);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<RequestTestShapeEvent>(event)) {
            if (sceneManager_)
                sceneManager_->requestTestShape(e->shape, e->treeParams, e->testText, e->materialBrushes);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<ActiveTreeParamsChangedEvent>(event)) {
            const tree::TreeParameters previous = treeParams_;
            treeParams_ = e->params;
            if (!sceneManager_) return;
            sceneManager_->setActiveTreeParams(e->params);
            if (!isTreeShape(selectedTestShape_)) return;
            if (!previous.sameGeometry(e->params)) {
                sceneManager_->requestTestShape(selectedTestShape_, e->params);
                return;
            }
            if (!previous.sameMaterial(e->params)) {
                // Temporary TestShape-only fallback until the cache/material
                // refresh task adds a no-generator restamp path. Material or
                // semantic-binding edits must never be silently dropped; this
                // reload remains intentionally isolated to the active TestShape
                // here rather than changing BiomeTreeCache/forest stamping.
                sceneManager_->requestTestShape(selectedTestShape_, e->params);
                return;
            }
            if (!previous.sameLight(e->params)) {
                // Light-only edits already updated the active tab snapshot
                // above; TreeLightEmitter is evaluated from it on the next
                // frame, with no skeleton/octree rebuild or TestShape reload.
                return;
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<ActiveTestTextConfigChangedEvent>(event)) {
            onTestTextConfigChanged(e->config);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<TestMaterialBrushesChangedEvent>(event)) {
            onTestMaterialBrushesChanged(e->brushes);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<ResetActiveCameraEvent>(event)) {
            if (sceneManager_) sceneManager_->resetActiveCameraToInitial();
            return;
        }
        if (auto e = std::dynamic_pointer_cast<SelectBrushEvent>(event)) {
            brushManager.selectedIndex = e->index;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<UndoBrushEvent>(event)) {
            undoBrushLayer(e->layer, e->group);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<TessellationChangedEvent>(event)) {
            settings.tessellationEnabled = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<DisplacementChangedEvent>(event)) {
            settings.displacementEnabled = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<ShadowsChangedEvent>(event)) {
            settings.enableShadows = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<ReflectionsChangedEvent>(event)) {
            settings.enableReflections = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<RefractionsChangedEvent>(event)) {
            settings.enableRefractions = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<DiffuseGIChangedEvent>(event)) {
            settings.diffuseGIEnabled = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<CloudsChangedEvent>(event)) {
            settings.cloudsEnabled = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<RayMarchingChangedEvent>(event)) {
            settings.rayMarchingEnabled = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<WindRaymarchChangedEvent>(event)) {
            settings.windRaymarchEnabled = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<WindParticlesChangedEvent>(event)) {
            settings.windParticlesEnabled = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<DropletsChangedEvent>(event)) {
            settings.dropletsEnabled = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<GrassModeChangedEvent>(event)) {
            settings.grassMode = e->mode;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<VegetationRenderScaleChangedEvent>(event)) {
            settings.vegetationRenderScale = std::clamp(e->scale, 0.25f, 1.0f);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<TextureArraySizeChangedEvent>(event)) {
            settings.textureArraySize = e->size;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<DebugModeChangedEvent>(event)) {
            settings.debugMode = e->mode;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<NormalMappingChangedEvent>(event)) {
            settings.normalMappingEnabled = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<RoughnessChangedEvent>(event)) {
            settings.roughnessEnabled = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<AmbientOcclusionChangedEvent>(event)) {
            settings.aoEnabled = e->enabled;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<SettingsResetEvent>(event)) {
            settings.resetToDefaults();
            ImGuiTheme::apply(settings.uiTheme);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<SeasonChangedEvent>(event)) {
            if (activeWeather_) activeWeather_->setSeason(e->season);
            {
                static const char* names[] = {"Spring", "Summer", "Autumn", "Winter"};
                geojson::Value p = geojson::Value{}; p.type = geojson::Value::Type::Object;
                geojson::Value v; v.type = geojson::Value::Type::String;
                v.string = names[std::clamp(static_cast<int>(e->season), 0, 3)];
                animationJsonSetMember(p, "season", std::move(v));
                recordAnimationEventCommand("SetSeason", "season", std::move(p));
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<TimeOfDayChangedEvent>(event)) {
            if (activeWeather_) activeWeather_->setTimeOfDay(e->timeOfDay);
            {
                static const char* names[] = {"Dawn", "Morning", "Noon", "Afternoon", "Sunset", "Night"};
                geojson::Value p = geojson::Value{}; p.type = geojson::Value::Type::Object;
                geojson::Value v; v.type = geojson::Value::Type::String;
                v.string = names[std::clamp(static_cast<int>(e->timeOfDay), 0, 5)];
                animationJsonSetMember(p, "timeOfDay", std::move(v));
                recordAnimationEventCommand("SetTimeOfDay", "weather", std::move(p));
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<WeatherPresetChangedEvent>(event)) {
            if (activeWeather_) activeWeather_->setPreset(e->preset);
            {
                static const char* names[] = {"Clear", "PartlyCloudy", "Overcast", "Rain", "Storm", "Fog", "Snow"};
                geojson::Value p = geojson::Value{}; p.type = geojson::Value::Type::Object;
                geojson::Value v; v.type = geojson::Value::Type::String;
                v.string = names[std::clamp(static_cast<int>(e->preset), 0, 6)];
                animationJsonSetMember(p, "preset", std::move(v));
                recordAnimationEventCommand("SetWeatherPreset", "weather", std::move(p));
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<WeatherEnabledChangedEvent>(event)) {
            if (activeWeather_) activeWeather_->setEnabled(e->enabled);
            {
                geojson::Value p = geojson::Value{}; p.type = geojson::Value::Type::Object;
                geojson::Value v; v.type = geojson::Value::Type::Bool; v.boolean = e->enabled;
                animationJsonSetMember(p, "enabled", std::move(v));
                recordAnimationEventCommand("SetWeatherEnabled", "weather", std::move(p));
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LayerVisibilityChangedEvent>(event)) {
            if (!world) return;
            Layer* layer = world->activeScene().findLayer(static_cast<Layer::Id>(e->layerId));
            if (!layer) return;
            const bool wasEnabled = layer->enabled();
            layer->setEnabled(e->renderEnabled);
            layer->setImpostorEnabled(e->impostorEnabled);
            if (wasEnabled != e->renderEnabled) repopulateLayer(layer->id());
            {
                geojson::Value p = geojson::Value{}; p.type = geojson::Value::Type::Object;
                auto setS = [&](const char* k, const std::string& v) { geojson::Value n; n.type = geojson::Value::Type::String; n.string = v; animationJsonSetMember(p, k, std::move(n)); };
                geojson::Value b; b.type = geojson::Value::Type::Bool; b.boolean = e->renderEnabled;
                setS("layerId", std::to_string(e->layerId));
                animationJsonSetMember(p, "enabled", std::move(b));
                recordAnimationEventCommand("ConfigureLayer", std::to_string(e->layerId), std::move(p));
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LayerRendererChangedEvent>(event)) {
            if (!world) return;
            Layer* layer = world->activeScene().findLayer(static_cast<Layer::Id>(e->layerId));
            if (!layer || layer->isGlobal()) return;
            layer->setRenderer(e->renderer);
            repopulateLayer(layer->id());
            {
                geojson::Value p = geojson::Value{}; p.type = geojson::Value::Type::Object;
                auto setS = [&](const char* k, const std::string& v) { geojson::Value n; n.type = geojson::Value::Type::String; n.string = v; animationJsonSetMember(p, k, std::move(n)); };
                setS("layerId", std::to_string(e->layerId));
                setS("renderer", e->renderer == LayerRendererType::Water ? "Water" :
                                 e->renderer == LayerRendererType::Video ? "Video" : "Solid");
                recordAnimationEventCommand("ConfigureLayer", std::to_string(e->layerId), std::move(p));
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LayerAddedEvent>(event)) {
            if (!world) return;
            Layer* added = world->activeScene().addLayer(e->layerName, e->renderer);
            if (sceneRenderer && added)
                sceneRenderer->ensureLayerStates(static_cast<size_t>(added->id()) + 1);
            syncLayers();
            if (added) {
                geojson::Value p = geojson::Value{}; p.type = geojson::Value::Type::Object;
                auto setS = [&](const char* k, const std::string& v) { geojson::Value n; n.type = geojson::Value::Type::String; n.string = v; animationJsonSetMember(p, k, std::move(n)); };
                setS("layerId", std::to_string(added->id()));
                setS("name", e->layerName);
                setS("renderer", e->renderer == LayerRendererType::Water ? "Water" :
                                 e->renderer == LayerRendererType::Video ? "Video" : "Solid");
                recordAnimationEventCommand("AddLayer", std::to_string(added->id()), std::move(p));
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LayerRemovedEvent>(event)) {
            if (!world) return;
            Layer* layer = world->activeScene().findLayer(static_cast<Layer::Id>(e->layerId));
            if (!layer || layer->isGlobal()) return;
            if (sceneRenderer) sceneRenderer->removeAllLayerMeshes(layer->id());
            world->activeScene().removeLayer(*layer);
            syncLayers();
            {
                geojson::Value p = geojson::Value{}; p.type = geojson::Value::Type::Object;
                geojson::Value n; n.type = geojson::Value::Type::String; n.string = std::to_string(e->layerId);
                animationJsonSetMember(p, "layerId", std::move(n));
                recordAnimationEventCommand("RemoveLayer", std::to_string(e->layerId), std::move(p));
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LayerRenamedEvent>(event)) {
            if (!world) return;
            Layer* layer = world->activeScene().findLayer(static_cast<Layer::Id>(e->layerId));
            if (layer) layer->setName(e->layerName);
            {
                geojson::Value p = geojson::Value{}; p.type = geojson::Value::Type::Object;
                auto setS = [&](const char* k, const std::string& v) { geojson::Value n; n.type = geojson::Value::Type::String; n.string = v; animationJsonSetMember(p, k, std::move(n)); };
                setS("layerId", std::to_string(e->layerId)); setS("name", e->layerName);
                recordAnimationEventCommand("ConfigureLayer", std::to_string(e->layerId), std::move(p));
            }
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LayerSelectedEvent>(event)) {
            (void)e;
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LayerRepopulationRequestedEvent>(event)) {
            repopulateLayer(static_cast<Layer::Id>(e->layerId));
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LabEntryAddedEvent>(event)) {
            if (labState_.addMaterial(e->baseMaterial)) syncLabCompositionTable();
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LabEntryRemovedEvent>(event)) {
            if (labState_.removeEntry(e->index)) syncLabCompositionTable();
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LabEntrySelectedEvent>(event)) {
            labState_.select(e->index);
            syncLabCompositionTable();
            return;
        }
        if (auto e = std::dynamic_pointer_cast<LabPreviewModeChangedEvent>(event)) {
            labState_.previewMode = static_cast<LabPreviewMode>(e->mode);
            labState_.touch();
            syncLabCompositionTable();
            return;
        }
        if (auto e = std::dynamic_pointer_cast<BlenderExportRequestedEvent>(event)) {
            startBlenderExport(e->path);
            return;
        }
        if (auto e = std::dynamic_pointer_cast<BlenderExportCancelRequestedEvent>(event)) {
            commandManager.queue(std::make_shared<CancelBlenderExportCommand>());
            return;
        }
        if (auto closeEvent = std::dynamic_pointer_cast<CloseWindowEvent>(event)) {
            requestClose();
            return;
        }
        if (auto fullscreenEvent = std::dynamic_pointer_cast<ToggleFullscreenEvent>(event)) {
            toggleFullscreen();
            return;
        }
        if (auto qualityEvent = std::dynamic_pointer_cast<SetGraphicsQualityEvent>(event)) {
            // Runs on the queued-event drain (main thread, before frame
            // recording). The authored per-layer WaterSettings are left
            // untouched, so nothing has to be re-uploaded to the water GPU
            // params; the renderer-owned ray/wind masters are set on the next
            // frame's sky/vegetation uploads.
            applyGraphicsPreset(qualityEvent->quality);
            return;
        }
        if (auto applyEvent = std::dynamic_pointer_cast<ApplyBrushToSceneEvent>(event)) {
            brushApplyToScenePending = true;
            return;
        }
        if (auto texEvent = std::dynamic_pointer_cast<SetBrushTextureEvent>(event)) {
            BrushEntry* be = brushManager.getSelectedEntry();
            if (be && be->materialIndex != texEvent->index) {
                be->materialIndex = texEvent->index;
            }
            return;
        }
        if (auto sdfEvent = std::dynamic_pointer_cast<SetBrushSdfTypeEvent>(event)) {
            BrushEntry* be = brushManager.getSelectedEntry();
            if (be && be->sdfType != sdfEvent->sdfType) {
                be->sdfType = sdfEvent->sdfType;
            }
            return;
        }
        if (auto ctrlEvent = std::dynamic_pointer_cast<SetBrushControlEvent>(event)) {
            brushManager.controlMode = ctrlEvent->mode;

            // Map BrushControlMode to PageControl
            PageControl pc = PageControl::TRANSLATE;
            switch (ctrlEvent->mode) {
                case BrushControlMode::TRANSLATE:  pc = PageControl::TRANSLATE;  break;
                case BrushControlMode::AIM:        pc = PageControl::AIM;        break;
                case BrushControlMode::SCALE:      pc = PageControl::SCALE;      break;
                case BrushControlMode::TEXTURE:    pc = PageControl::TEXTURE;    break;
                case BrushControlMode::ATTRIBUTE:  pc = PageControl::ATTRIBUTE;  break;
                case BrushControlMode::COLOR:      pc = PageControl::COLOR;      break;
                default: break;
            }

            // Switch all controller contexts to Brush page + selected subpage
            controllerManager.switchAllToBrush(pc);
            return;
        }
        if (auto pageEvent = std::dynamic_pointer_cast<SetPageEvent>(event)) {
            brushManager.controlMode = pageEvent->brushMode;

            controllerManager.switchAllContexts(pageEvent->category, pageEvent->control);
            return;
        }
        if (auto paintEvent = std::dynamic_pointer_cast<SetBrushPaintModeEvent>(event)) {
            brushManager.paintMode = paintEvent->mode;

            // Update brushMode on the selected entry so the renderer sees it
            BrushEntry* be = brushManager.getSelectedEntry();
            if (be) {
                switch (paintEvent->mode) {
                    case BrushPaintMode::ADD:    be->brushMode = 0; break;
                    case BrushPaintMode::REMOVE: be->brushMode = 1; break;
                    case BrushPaintMode::PAINT:  be->brushMode = 2; break;
                    default: break;
                }
            }

            controllerManager.switchAllToBrush(PageControl::ATTRIBUTE);
            return;
        }
        if (auto dragEvent = std::dynamic_pointer_cast<SetBrushDragModeEvent>(event)) {
            brushManager.dragMode = dragEvent->mode;

            controllerManager.switchAllToBrush(PageControl::ATTRIBUTE);
            return;
        }
        if (auto hsvEvent = std::dynamic_pointer_cast<SetBrushHSVEvent>(event)) {
            BrushEntry* be = brushManager.getSelectedEntry();
            if (be) {
                if (hsvEvent->component == "Hue") {
                    be->hsv.x = hsvEvent->value;
                } else if (hsvEvent->component == "Saturation") {
                    be->hsv.y = hsvEvent->value / 100.0f;
                } else if (hsvEvent->component == "Value") {
                    be->hsv.z = hsvEvent->value / 100.0f;
                }
            }
            return;
        }
        if (auto lightEvent = std::dynamic_pointer_cast<SetLightEvent>(event)) {
            lighting::DirectionalLight* sun = activeDirectionalLight();
            if (!sun) return;
            float azi, ele;
            sun->getSpherical(azi, ele);
            if (lightEvent->component == "Azimuth") {
                sun->setFromSpherical(lightEvent->value - 180.0f, ele);
            } else if (lightEvent->component == "Elevation") {
                sun->setFromSpherical(azi, lightEvent->value - 90.0f);
            }
            return;
        }
    }

    // Called by VulkanApp after a frame has been submitted
    void postSubmit() override;
};
