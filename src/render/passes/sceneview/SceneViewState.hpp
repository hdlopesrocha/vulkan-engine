#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include <imgui.h>

#include "src/render/passes/sceneview/SceneViewRenderer.hpp"

namespace scene { class SceneTab; }

// One pane of the multi-scene workspace: its renderer, offscreen targets and
// the raymarch revision those targets were last rebuilt from.
struct SceneViewState {
    const scene::SceneTab* tab = nullptr;
    std::unique_ptr<SceneViewRenderer> renderer;
    std::array<ImTextureID, SceneViewRenderer::FRAMES> textures{};
    uint32_t targetW = 0;
    uint32_t targetH = 0;
    uint32_t desiredW = 0;
    uint32_t desiredH = 0;
    double desiredSince = 0.0;
    bool tableReady = false;
    uint64_t sourceTableVersion = 0;
};
