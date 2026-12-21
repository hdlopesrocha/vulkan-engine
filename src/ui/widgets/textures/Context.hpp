#pragma once

#include <array>
#include <functional>
#include <string>
#include <vector>

#include <imgui.h>

#include "src/core/types/MaterialProperties.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"

class MaterialMixLibrary;
class VideoTextureService;
struct SurfaceEffectStore;

namespace textures_ui {

// Borrowed state for one Textures window frame. The window owns only the
// selection indices; data and services stay owned by MyApp.
struct Context {
    TextureArrayManager& textures;
    std::vector<MaterialProperties>& materials;
    MaterialMixLibrary* library = nullptr;
    VideoTextureService* video = nullptr;
    SurfaceEffectStore* surfaceEffects = nullptr;

    size_t materialIndex = 0;
    uint32_t imageCount = 0;
    std::array<int, 5>& pickerPages;
    int groupIndex = -1;
    int previewMap = 0;
    int videoMaterialIndex = -1;

    std::function<void(size_t)> onMaterialChanged;
    std::function<void(size_t)> onSurfaceEffectsChanged;
    std::function<std::vector<std::string>()> videoSlotNamesProvider;
    std::function<ImTextureID(uint32_t, int)> videoPreviewProvider;
    std::function<void()> onFocusVideoCube;
};

} // namespace textures_ui
