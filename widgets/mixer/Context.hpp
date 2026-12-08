#pragma once

#include "../../utils/Brush3dManager.hpp"

class MaterialMixLibrary;
class TextureArrayManager;
struct BrushEntry;
struct GroupMixerSettings;

namespace mixer_ui {

// Borrowed state for one mixer window frame. The window owns the selection
// indices; the library, brush manager and texture array are owned by MyApp.
struct Context {
    Brush3dManager& manager;
    MaterialMixLibrary& library;
    TextureArrayManager* textures = nullptr;  // borrowed albedo layers for previews
    BrushEntry* entry = nullptr;
    int targetKind = 0;  // 0 = Material Group, 1 = Terrain Mixer
    int targetIndex = 0;

    GroupMixerSettings* selectedSettings() const;
};

} // namespace mixer_ui
