#pragma once

#include <array>
#include <unordered_map>

#include "../Widget.hpp"
#include "../../math/NoiseFieldCpu.hpp"
#include "Context.hpp"
#include "components/MaskHeightCache.hpp"
#include "../../utils/Brush3dManager.hpp"

class MaterialMixLibrary;
class TextureArrayManager;

// Single-panel Texture Mixer editor: navigator table, material/group sides,
// all mixer fields and a CPU mask preview.
class MixerWidget : public Widget {
public:
    MixerWidget(Brush3dManager& manager, MaterialMixLibrary& library,
                TextureArrayManager& textures);
    void render() override;

private:
    std::unordered_map<uint32_t, GroupMixerSettings> maskSettings_;
    std::array<int, 2> pickerPages_{};
    int navigatorPage_ = 0;
    NoiseFieldCpu noise_{NoiseFieldCpu::kDefaultResolution,
                         NoiseFieldCpu::kDefaultSliceCount};
    MaskHeightCache heights_;
    mixer_ui::Context context_;
};
