#pragma once

#include "../../utils/Brush3dManager.hpp"

class MaterialMixLibrary;
struct BrushEntry;
struct GroupMixerSettings;

namespace mixer_ui {

// Borrowed state for one mixer window frame. The window owns the selection
// indices; the library and brush manager are owned by MyApp.
struct Context {
    Brush3dManager& manager;
    MaterialMixLibrary& library;
    BrushEntry* entry = nullptr;
    int targetKind = 0;  // 0 = Material Group, 1 = Terrain Mixer
    int targetIndex = 0;

    GroupMixerSettings* selectedSettings() const;
};

} // namespace mixer_ui
