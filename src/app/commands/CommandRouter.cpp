#include "src/app/commands/CommandRouter.hpp"

#include "src/core/events/EventManager.hpp"

#include "src/commands/app/CloseWindowCommand.hpp"
#include "src/commands/app/SetUiThemeCommand.hpp"
#include "src/commands/app/ToggleFullscreenCommand.hpp"
#include "src/commands/animation/SubmitAnimationCommand.hpp"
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
#include "src/commands/camera/ResetLabCameraCommand.hpp"
#include "src/events/camera/LabCameraResetEvent.hpp"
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
#include "src/core/events/ApplyBrushToSceneEvent.hpp"
#include "src/events/animation/AnimationCommandSubmittedEvent.hpp"
#include "src/core/events/CloseWindowEvent.hpp"
#include "src/core/events/RotateCameraEvent.hpp"
#include "src/core/events/SetGraphicsQualityEvent.hpp"
#include "src/core/events/SetLightEvent.hpp"
#include "src/core/events/ToggleFullscreenEvent.hpp"
#include "src/core/events/TranslateCameraEvent.hpp"
#include "src/events/app/UiThemeChangedEvent.hpp"
#include "src/events/brush/SelectBrushEvent.hpp"
#include "src/events/brush/UndoBrushEvent.hpp"
#include "src/events/camera/CameraMotionChangedEvent.hpp"
#include "src/events/camera/CameraOrbitEvent.hpp"
#include "src/events/camera/CameraPoseChangedEvent.hpp"
#include "src/events/camera/CameraZoomEvent.hpp"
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
#include "src/ui/input/SetBrushControlEvent.hpp"
#include "src/ui/input/SetBrushDragModeEvent.hpp"
#include "src/ui/input/SetBrushHSVEvent.hpp"
#include "src/ui/input/SetBrushPaintModeEvent.hpp"
#include "src/ui/input/SetBrushSdfTypeEvent.hpp"
#include "src/ui/input/SetBrushTextureEvent.hpp"
#include "src/ui/input/SetPageEvent.hpp"


void CommandRouter::onCommand(const CommandPtr& command) {
    if (!command || !eventManager_) return;

    if (auto c = std::dynamic_pointer_cast<CloseWindowCommand>(command)) {
        eventManager_->queue(std::make_shared<CloseWindowEvent>());
        return;
    }
    if (auto c = std::dynamic_pointer_cast<ToggleFullscreenCommand>(command)) {
        eventManager_->queue(std::make_shared<ToggleFullscreenEvent>());
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetUiThemeCommand>(command)) {
        eventManager_->queue(std::make_shared<UiThemeChangedEvent>(c->theme));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<TranslateCameraCommand>(command)) {
        eventManager_->queue(std::make_shared<TranslateCameraEvent>(c->delta));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<RotateCameraCommand>(command)) {
        eventManager_->queue(std::make_shared<RotateCameraEvent>(c->yaw, c->pitch, c->roll));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetCameraPoseCommand>(command)) {
        eventManager_->queue(std::make_shared<CameraPoseChangedEvent>(c->position, c->orientation));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetCameraMotionCommand>(command)) {
        eventManager_->queue(std::make_shared<CameraMotionChangedEvent>(c->moveSpeed, c->angularSpeedRad));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<OrbitCameraCommand>(command)) {
        eventManager_->queue(std::make_shared<CameraOrbitEvent>(c->yawDeltaDeg, c->pitchDeltaDeg));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<ZoomCameraCommand>(command)) {
        eventManager_->queue(std::make_shared<CameraZoomEvent>(c->factor));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<ResetLabCameraCommand>(command)) {
        eventManager_->queue(std::make_shared<LabCameraResetEvent>());
        return;
    }
    if (auto c = std::dynamic_pointer_cast<GenerateSceneCommand>(command)) {
        eventManager_->queue(std::make_shared<GenerateSceneEvent>(c->typeId, c->options));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<LoadSceneFileCommand>(command)) {
        eventManager_->queue(std::make_shared<LoadSceneFileEvent>(c->path));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<OpenSceneTabCommand>(command)) {
        eventManager_->queue(std::make_shared<OpenSceneTabEvent>(c->typeId, c->options, c->generate));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SwitchSceneTabCommand>(command)) {
        eventManager_->queue(std::make_shared<SwitchSceneTabEvent>(c->index));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<CloseSceneTabCommand>(command)) {
        eventManager_->queue(std::make_shared<CloseSceneTabEvent>(c->index));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SelectTestShapeCommand>(command)) {
        eventManager_->queue(std::make_shared<SelectTestShapeEvent>(c->shape));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<RequestTestShapeCommand>(command)) {
        eventManager_->queue(std::make_shared<RequestTestShapeEvent>(c->shape, c->treeParams, c->testText, c->materialBrushes));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetActiveTreeParamsCommand>(command)) {
        eventManager_->queue(std::make_shared<ActiveTreeParamsChangedEvent>(c->params));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetActiveTestTextConfigCommand>(command)) {
        eventManager_->queue(std::make_shared<ActiveTestTextConfigChangedEvent>(c->config));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetTestMaterialBrushesCommand>(command)) {
        eventManager_->queue(std::make_shared<TestMaterialBrushesChangedEvent>(c->brushes));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<ResetActiveCameraCommand>(command)) {
        eventManager_->queue(std::make_shared<ResetActiveCameraEvent>());
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SubmitAnimationCommand>(command)) {
        eventManager_->queue(std::make_shared<AnimationCommandSubmittedEvent>(c->command));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<ApplyBrushCommand>(command)) {
        eventManager_->queue(std::make_shared<ApplyBrushToSceneEvent>());
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetBrushTextureCommand>(command)) {
        eventManager_->queue(std::make_shared<SetBrushTextureEvent>(c->index));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetBrushSdfTypeCommand>(command)) {
        eventManager_->queue(std::make_shared<SetBrushSdfTypeEvent>(c->sdfType));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetBrushControlModeCommand>(command)) {
        eventManager_->queue(std::make_shared<SetBrushControlEvent>(c->mode));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetBrushPaintModeCommand>(command)) {
        eventManager_->queue(std::make_shared<SetBrushPaintModeEvent>(c->mode));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetBrushDragModeCommand>(command)) {
        eventManager_->queue(std::make_shared<SetBrushDragModeEvent>(c->mode));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetBrushHSVCommand>(command)) {
        eventManager_->queue(std::make_shared<SetBrushHSVEvent>(c->component, c->value));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SelectBrushCommand>(command)) {
        eventManager_->queue(std::make_shared<SelectBrushEvent>(c->index));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<UndoBrushCommand>(command)) {
        eventManager_->queue(std::make_shared<UndoBrushEvent>(c->layer, c->group));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetPageCommand>(command)) {
        eventManager_->queue(std::make_shared<SetPageEvent>(c->category, c->control, c->brushMode));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<ApplyGraphicsQualityCommand>(command)) {
        eventManager_->queue(std::make_shared<SetGraphicsQualityEvent>(c->quality));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetTessellationCommand>(command)) {
        eventManager_->queue(std::make_shared<TessellationChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetDisplacementCommand>(command)) {
        eventManager_->queue(std::make_shared<DisplacementChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetShadowsCommand>(command)) {
        eventManager_->queue(std::make_shared<ShadowsChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetReflectionsCommand>(command)) {
        eventManager_->queue(std::make_shared<ReflectionsChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetRefractionsCommand>(command)) {
        eventManager_->queue(std::make_shared<RefractionsChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetDiffuseGICommand>(command)) {
        eventManager_->queue(std::make_shared<DiffuseGIChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetCloudsCommand>(command)) {
        eventManager_->queue(std::make_shared<CloudsChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetRayMarchingCommand>(command)) {
        eventManager_->queue(std::make_shared<RayMarchingChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetWindRaymarchCommand>(command)) {
        eventManager_->queue(std::make_shared<WindRaymarchChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetWindParticlesCommand>(command)) {
        eventManager_->queue(std::make_shared<WindParticlesChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetDropletsCommand>(command)) {
        eventManager_->queue(std::make_shared<DropletsChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetGrassModeCommand>(command)) {
        eventManager_->queue(std::make_shared<GrassModeChangedEvent>(c->mode));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetVegetationRenderScaleCommand>(command)) {
        eventManager_->queue(std::make_shared<VegetationRenderScaleChangedEvent>(c->scale));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetTextureArraySizeCommand>(command)) {
        eventManager_->queue(std::make_shared<TextureArraySizeChangedEvent>(c->size));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetDebugModeCommand>(command)) {
        eventManager_->queue(std::make_shared<DebugModeChangedEvent>(c->mode));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetNormalMappingCommand>(command)) {
        eventManager_->queue(std::make_shared<NormalMappingChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetRoughnessCommand>(command)) {
        eventManager_->queue(std::make_shared<RoughnessChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetAmbientOcclusionCommand>(command)) {
        eventManager_->queue(std::make_shared<AmbientOcclusionChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<ResetSettingsCommand>(command)) {
        eventManager_->queue(std::make_shared<SettingsResetEvent>());
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetLightAngleCommand>(command)) {
        eventManager_->queue(std::make_shared<SetLightEvent>(c->component, c->value));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetSeasonCommand>(command)) {
        eventManager_->queue(std::make_shared<SeasonChangedEvent>(c->season));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetTimeOfDayCommand>(command)) {
        eventManager_->queue(std::make_shared<TimeOfDayChangedEvent>(c->timeOfDay));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetWeatherPresetCommand>(command)) {
        eventManager_->queue(std::make_shared<WeatherPresetChangedEvent>(c->preset));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetWeatherEnabledCommand>(command)) {
        eventManager_->queue(std::make_shared<WeatherEnabledChangedEvent>(c->enabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetLayerVisibilityCommand>(command)) {
        eventManager_->queue(std::make_shared<LayerVisibilityChangedEvent>(c->layerId, c->renderEnabled, c->impostorEnabled));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetLayerRendererCommand>(command)) {
        eventManager_->queue(std::make_shared<LayerRendererChangedEvent>(c->layerId, c->renderer));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<AddLayerCommand>(command)) {
        eventManager_->queue(std::make_shared<LayerAddedEvent>(c->layerName, c->renderer));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<RemoveLayerCommand>(command)) {
        eventManager_->queue(std::make_shared<LayerRemovedEvent>(c->layerId));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<RenameLayerCommand>(command)) {
        eventManager_->queue(std::make_shared<LayerRenamedEvent>(c->layerId, c->layerName));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SelectLayerCommand>(command)) {
        eventManager_->queue(std::make_shared<LayerSelectedEvent>(c->layerId));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<RepopulateLayerCommand>(command)) {
        eventManager_->queue(std::make_shared<LayerRepopulationRequestedEvent>(c->layerId));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<AddLabEntryCommand>(command)) {
        eventManager_->queue(std::make_shared<LabEntryAddedEvent>(c->baseMaterial));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<RemoveLabEntryCommand>(command)) {
        eventManager_->queue(std::make_shared<LabEntryRemovedEvent>(c->index));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SelectLabEntryCommand>(command)) {
        eventManager_->queue(std::make_shared<LabEntrySelectedEvent>(c->index));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<SetLabPreviewModeCommand>(command)) {
        eventManager_->queue(std::make_shared<LabPreviewModeChangedEvent>(c->mode));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<StartBlenderExportCommand>(command)) {
        eventManager_->queue(std::make_shared<BlenderExportRequestedEvent>(c->path));
        return;
    }
    if (auto c = std::dynamic_pointer_cast<CancelBlenderExportCommand>(command)) {
        eventManager_->queue(std::make_shared<BlenderExportCancelRequestedEvent>());
        return;
    }
}

