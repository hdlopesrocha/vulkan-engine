#pragma once

#include <array>
#include <functional>
#include <string>
#include <unordered_map>

#include "src/core/math/NoiseFieldCpu.hpp"
#include "src/geometry/materials/GroupMixerSettings.hpp"
#include "src/ui/input/Brush3dManager.hpp"
#include "src/ui/widgets/mixer/components/MaskHeightCache.hpp"

class MaterialMixLibrary;
class TextureArrayManager;
struct BrushEntry;

namespace mixer_ui {

// Borrowed state for the single-panel Mixer window. The window owns only
// selection and preview caches; authored records stay in MaterialMixLibrary.
struct Context {
    Brush3dManager& manager;
    MaterialMixLibrary& library;
    TextureArrayManager* textures = nullptr;
    BrushEntry* entry = nullptr;
    std::unordered_map<uint32_t, GroupMixerSettings>& maskSettings;
    NoiseFieldCpu& noise;
    MaskHeightCache& heights;
    std::array<int, 2>& pickerPages;
    int& navigatorPage;
    size_t materialIndex = 0;
    int selectedKind = 0;  // 0 group, 1 terrain mixer, 2 texture mixer
    int selectedMixer = -1;
};

} // namespace mixer_ui
