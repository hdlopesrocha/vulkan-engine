#include "MixerWidget.hpp"

#include <imgui.h>

#include "MixerPanel.hpp"
#include "../components/WindowGuard.hpp"
#include "../../materials/MaterialMixLibrary.hpp"
#include "../../vulkan/resources/TextureArrayManager.hpp"

MixerWidget::MixerWidget(Brush3dManager& manager, MaterialMixLibrary& library,
                         TextureArrayManager& textures)
    : Widget("Texture Mixer", u8"\uf0c3"),
      context_{manager, library, &textures, nullptr, maskSettings_, noise_, heights_, pickerPages_, navigatorPage_, 0, 0, -1} {
    isOpen = false;
}

void MixerWidget::render() {
    if (!isOpen) return;
    ImGui::SetNextWindowSize(ImVec2(820, 760), ImGuiCond_FirstUseEver);
    ImGuiHelpers::WindowGuard window(displayTitle().c_str(), &isOpen);
    if (!window.visible()) return;
    context_.entry = context_.manager.getSelectedEntry();
    if (mixer_ui::drawMixerPanel(context_)) context_.library.touch();
}
