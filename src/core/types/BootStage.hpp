#pragma once

#include <cstdint>

// Staged application bring-up. One stage is advanced per frame; long steps
// start asynchronous work and return so the window keeps presenting.
enum class BootStage : uint32_t {
    Env = 0,
    SceneInfrastructure,
    WorldAndBrushes,
    VegetationRenderer,
    VegetationTextures,
    TexturesBegin,
    TexturesPoll,
    TexturesFinish,
    RenderersBegin,
    RenderersPoll,
    RenderersFinish,
    TextureViewer,
    UiWidgets,
    RegisterWidgets,
    InputAndCamera,
    BrushAndLayerWidgets,
    ProfilingResources,
    ScheduleLoad,
    Done
};
