#pragma once

#include "../Widget.hpp"
#include "Context.hpp"
#include "../../utils/Brush3dManager.hpp"

class MaterialMixLibrary;

// Single Texture Mixer editor window. The tab bar owns only the selection
// state; every control borrows a MaterialMixLibrary or BrushEntry reference.
class MixerWidget : public Widget {
public:
    MixerWidget(Brush3dManager& manager, MaterialMixLibrary& library);
    void render() override;

private:
    mixer_ui::Context context_;
};
